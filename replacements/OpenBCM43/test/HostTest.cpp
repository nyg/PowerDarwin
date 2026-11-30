// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <stdlib.h>

static int sFailures, sChecks;

static void expect(const char *name, bool condition)
{
   sChecks++;
   if (!condition) {
      sFailures++;
      printf("FAIL %s\n", name);
   }
}

static const UInt8 sAP[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const UInt8 sSelf[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };

struct AccessPoint {
   UInt8 pmk[32], aNonce[32], ptk[48], gtk[16];
   UInt64 replay, pn;
   UInt8 gtkIndex, version;
   CryptoAES tk;

   AccessPoint(void) : replay(0), pn(0), gtkIndex(1), version(1) {
      for (int i = 0; i < 32; i++) {
         pmk[i] = i * 3 + 1;
         aNonce[i] = i * 5 + 2;
      }
      for (int i = 0; i < 16; i++)
         gtk[i] = 0xC0 + i;
   }
};

static UInt32 aesWrap(const UInt8 *kek, const UInt8 *plain, UInt32 bytes, UInt8 *out)
{
   CryptoAES aes;
   UInt8 a[8], block[16], text[16];
   UInt32 n = bytes / 8;

   cryptoAESKey(&aes, kek);
   memset(a, 0xA6, 8);
   memcpy(out + 8, plain, bytes);
   for (int j = 0; j < 6; j++) {
      for (UInt32 i = 1; i <= n; i++) {
         memcpy(block, a, 8);
         memcpy(block + 8, out + i * 8, 8);
         cryptoAESEncrypt(&aes, block, text);
         UInt32 t = n * j + i;
         memcpy(a, text, 8);
         for (int k = 0; k < 4; k++)
            a[7 - k] ^= t >> (8 * k);
         memcpy(out + i * 8, text + 8, 8);
      }
   }
   memcpy(out, a, 8);
   return bytes + 8;
}

static UInt32 keyFrame(AccessPoint &ap, UInt8 *out, UInt16 info, const UInt8 *nonce, const UInt8 *data, UInt32 dataBytes, UInt64 rsc = 0, bool mic = true)
{
   UInt32 total = kEAPOLHeaderBytes + kEAPOLKeyBytes + dataBytes;
   memset(out, 0, total);
   out[0] = ap.version;
   out[1] = kEAPOLTypeKey;
   OSWriteBigInt16(out, 2, kEAPOLKeyBytes + dataBytes);
   UInt8 *key = out + 4;
   key[0] = kEAPOLDescriptor;
   OSWriteBigInt16(key, kKeyInfoOffset, info);
   OSWriteBigInt16(key, kKeyLengthOffset, 16);
   OSWriteBigInt64(key, kKeyReplayOffset, ap.replay);
   if (nonce)
      memcpy(key + kKeyNonceOffset, nonce, 32);
   for (int i = 0; i < 6; i++)
      key[kKeyRSCOffset + i] = rsc >> (8 * i);
   OSWriteBigInt16(key, kKeyDataLengthOffset, dataBytes);
   memcpy(key + kKeyDataOffset, data, dataBytes);
   if (mic) {
      UInt8 digest[16];
      cryptoEAPOLMIC(ap.ptk, out, total, digest);
      memcpy(key + kKeyMICOffset, digest, 16);
   }
   return total;
}

static UInt32 keyData(AccessPoint &ap, UInt8 *wrapped, const UInt8 *rsn, UInt32 rsnBytes, bool gtk)
{
   UInt8 plain[256];
   UInt32 used = 0;
   memset(plain, 0, sizeof(plain));
   if (rsn) {
      plain[used++] = 48;
      plain[used++] = rsnBytes;
      memcpy(plain + used, rsn, rsnBytes);
      used += rsnBytes;
   }
   if (gtk) {
      plain[used++] = 0xDD;
      plain[used++] = 6 + 16;
      plain[used++] = 0x00;
      plain[used++] = 0x0F;
      plain[used++] = 0xAC;
      plain[used++] = 1;
      plain[used++] = ap.gtkIndex;
      plain[used++] = 0;
      memcpy(plain + used, ap.gtk, 16);
      used += 16;
   }
   plain[used++] = 0xDD;
   while (used % 8)
      plain[used++] = 0;
   return aesWrap(ap.ptk + 16, plain, used, wrapped);
}

static UInt8 *lastFrame(OpenBCM43 &driver)
{
   return driver.sent[(driver.sentCount - 1) % 16];
}

static UInt32 ccmpFrame(UInt8 *frame, const UInt8 *key, UInt64 pn, UInt8 index, const UInt8 *bssid, const UInt8 *to, const UInt8 *from, const UInt8 *payload, UInt32 bytes, bool group)
{
   CryptoAES aes;
   UInt8 aad[32], nonce[13], *cipher = frame + 24;
   cryptoAESKey(&aes, key);
   memset(frame, 0, 24);
   frame[0] = 0x08;
   frame[1] = 0x42;
   memcpy(frame + 4, to, 6);
   memcpy(frame + 10, bssid, 6);
   memcpy(frame + 16, from, 6);
   cipher[0] = pn;
   cipher[1] = pn >> 8;
   cipher[3] = 0x20 | (index << 6);
   cipher[4] = pn >> 16;
   cipher[5] = pn >> 24;
   cipher[6] = pn >> 32;
   cipher[7] = pn >> 40;
   memcpy(cipher + 8, payload, bytes);
   UInt32 aadBytes = cryptoCCMPAAD(frame, 24, aad, nonce, pn);
   cryptoCCMEncrypt(&aes, nonce, aad, aadBytes, cipher + 8, bytes, cipher + 8 + bytes);
   (void)group;
   return 24 + 8 + bytes + 8;
}

static void setup(OpenBCM43 &driver, AccessPoint &ap)
{
   memcpy(driver.fSPROM.address, sSelf, 6);
   memcpy(driver.fTarget.bssid, sAP, 6);
   static const UInt8 rsn[20] = { 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 2, 0, 0 };
   memcpy(driver.fTarget.rsn, rsn, 20);
   driver.fTarget.rsnBytes = 20;
   driver.fStationTimer = &driver.stubTimer;
   driver.fInterface = &driver.stubInterface;
   driver.fHasPMK = true;
   memcpy(driver.fPMK, ap.pmk, 32);
   driver.fStation = kStationHandshake;
   driver.fTransmitNext = 0;
   cryptoPTK(ap.pmk, sAP, sSelf, ap.aNonce, driver.fSNonce, ap.ptk);
}

static bool handshake(OpenBCM43 &driver, AccessPoint &ap)
{
   UInt8 eapol[1024], wrapped[512];
   // When
   ap.replay = 1;
   UInt32 n = keyFrame(ap, eapol, 0x008A, ap.aNonce, 0, 0, 0, false);
   driver.takeEAPOL(eapol, n, false);
   cryptoPTK(ap.pmk, sAP, sSelf, ap.aNonce, driver.fSNonce, ap.ptk);
   const UInt8 *frame = lastFrame(driver);
   const UInt8 *m2 = frame + 24 + 8;
   // Then
   expect("message 2 has the plain header", frame[0] == 0x08 && frame[1] == 0x01);
   expect("message 2 goes to the access point", !memcmp(frame + 4, sAP, 6) && !memcmp(frame + 10, sSelf, 6));
   expect("message 2 information", OSReadBigInt16(m2 + 4, kKeyInfoOffset) == (kKeyInfoVersion | kKeyInfoPairwise | kKeyInfoMIC));
   UInt8 copy[512], digest[16];
   UInt32 m2Bytes = OSReadBigInt16(m2, 2) + 4;
   memcpy(copy, m2, m2Bytes);
   memset(copy + 4 + kKeyMICOffset, 0, 16);
   cryptoEAPOLMIC(ap.ptk, copy, m2Bytes, digest);
   expect("message 2 MIC", !memcmp(digest, m2 + 4 + kKeyMICOffset, 16));
   expect("message 2 RSN element", OSReadBigInt16(m2 + 4, kKeyDataLengthOffset) == 22 && !memcmp(m2 + 4 + kKeyDataOffset, sRSNElement, 22));
   expect("message 2 replay", OSReadBigInt64(m2 + 4, kKeyReplayOffset) == 1);
   expect("message 2 nonce", !memcmp(m2 + 4 + kKeyNonceOffset, driver.fSNonce, 32));
   // Given
   ap.replay = 2;
   UInt32 bytes = keyData(ap, wrapped, driver.fTarget.rsn, 20, true);
   n = keyFrame(ap, eapol, 0x13CA, ap.aNonce, wrapped, bytes);
   // When
   driver.takeEAPOL(eapol, n, false);
   frame = lastFrame(driver);
   const UInt8 *m4 = frame + 24 + 8;
   UInt32 m4Bytes = OSReadBigInt16(m4, 2) + 4;
   memcpy(copy, m4, m4Bytes);
   memset(copy + 4 + kKeyMICOffset, 0, 16);
   cryptoEAPOLMIC(ap.ptk, copy, m4Bytes, digest);
   // Then
   expect("message 4 information", OSReadBigInt16(m4 + 4, kKeyInfoOffset) == 0x030A);
   expect("message 4 MIC", !memcmp(digest, m4 + 4 + kKeyMICOffset, 16));
   expect("message 4 replay", OSReadBigInt64(m4 + 4, kKeyReplayOffset) == 2);
   expect("joined", driver.fStation == kStationJoined && driver.linkActive && driver.fPairwiseInstalled);
   expect("group key", driver.fGroupValid[1] && !memcmp(driver.fGroupBytes[1], ap.gtk, 16));
   return driver.fStation == kStationJoined;
}

int main(void)
{
   cryptoInit();
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   setup(driver, ap);
   UInt8 eapol[1024], wrapped[512], frame[2400];
   handshake(driver, ap);

   // When the access point resends message 3 with a new replay counter
   UInt32 links = driver.linkChanges, sent = driver.sentCount;
   driver.fTransmitPN = 77;
   driver.fReceivePN = 55;
   ap.replay = 3;
   UInt32 bytes = keyData(ap, wrapped, driver.fTarget.rsn, 20, true);
   UInt32 n = keyFrame(ap, eapol, 0x13CA, ap.aNonce, wrapped, bytes);
   driver.takeEAPOL(eapol, n, false);
   // Then
   expect("resent message 3 is answered", driver.sentCount == sent + 1);
   expect("packet numbers are not reset", driver.fTransmitPN == 77 && driver.fReceivePN == 55);
   expect("the link does not flap", driver.linkChanges == links);

   // When a replayed message 3 comes back
   sent = driver.sentCount;
   driver.takeEAPOL(eapol, n, false);
   // Then
   expect("replayed message 3 is not answered", driver.sentCount == sent && driver.fTransmitPN == 77);

   // When a plain message 1 comes after the keys
   ap.replay = 9;
   n = keyFrame(ap, eapol, 0x008A, ap.aNonce, 0, 0, 0, false);
   driver.takeEAPOL(eapol, n, false);
   // Then
   expect("plain message 1 cannot restart it", driver.fPairwiseInstalled && driver.fStation == kStationJoined && driver.leaves == 0);

   // When a group rekey comes encrypted
   for (int i = 0; i < 16; i++)
      ap.gtk[i] = 0x30 + i;
   ap.gtkIndex = 2;
   ap.replay = 10;
   bytes = keyData(ap, wrapped, 0, 0, true);
   n = keyFrame(ap, eapol, 0x1382, 0, wrapped, bytes, 0x123456);
   driver.takeEAPOL(eapol, n, true);
   // Then
   expect("group rekey", driver.fRekeys == 1 && driver.fGroupValid[2] && !memcmp(driver.fGroupBytes[2], ap.gtk, 16) && driver.fGroupPN[2] == 0x123456);
   expect("group reply is encrypted", (lastFrame(driver)[1] & 0x40) != 0);
   // When it comes in the clear
   ap.replay = 11;
   n = keyFrame(ap, eapol, 0x1382, 0, wrapped, bytes);
   sent = driver.sentCount;
   driver.takeEAPOL(eapol, n, false);
   // Then
   expect("plain group rekey is refused", driver.fRekeys == 1 && driver.sentCount == sent);
   // When the GTK is the same again
   ap.replay = 12;
   n = keyFrame(ap, eapol, 0x1382, 0, wrapped, bytes, 0);
   driver.fGroupPN[2] = 999;
   driver.takeEAPOL(eapol, n, true);
   // Then
   expect("the same group key keeps its packet number", driver.fGroupPN[2] == 999);

   // Given a wrong MIC
   {
      OpenBCM43 d;
      AccessPoint a;
      setup(d, a);
      a.replay = 1;
      n = keyFrame(a, eapol, 0x008A, a.aNonce, 0, 0, 0, false);
      d.takeEAPOL(eapol, n, false);
      a.replay = 2;
      cryptoPTK(a.pmk, sAP, sSelf, a.aNonce, d.fSNonce, a.ptk);
      bytes = keyData(a, wrapped, d.fTarget.rsn, 20, true);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      eapol[4 + kKeyMICOffset] ^= 1;
      sent = d.sentCount;
      // When
      d.takeEAPOL(eapol, n, false);
      // Then
      expect("wrong MIC is refused", d.sentCount == sent && !d.fPairwiseInstalled);
      eapol[4 + kKeyMICOffset] ^= 1;
      UInt8 other[20];
      memcpy(other, d.fTarget.rsn, 20);
      other[14] ^= 1;
      bytes = keyData(a, wrapped, other, 20, true);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      d.takeEAPOL(eapol, n, false);
      expect("a different RSN element is refused", !d.fPairwiseInstalled && d.leaves == 1);
      bytes = keyData(a, wrapped, d.fTarget.rsn, 20, false);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      d.takeEAPOL(eapol, n, false);
      expect("no group key is refused", !d.fPairwiseInstalled);
      UInt8 bad[32];
      memcpy(bad, a.aNonce, 32);
      bad[0] ^= 1;
      bytes = keyData(a, wrapped, d.fTarget.rsn, 20, true);
      n = keyFrame(a, eapol, 0x13CA, bad, wrapped, bytes);
      d.takeEAPOL(eapol, n, false);
      expect("a different nonce is refused", !d.fPairwiseInstalled);
      n = keyFrame(a, eapol, 0x038A, a.aNonce, wrapped, bytes);
      sent = d.sentCount;
      d.takeEAPOL(eapol, n, false);
      expect("message 3 without the secure and install bits is refused", d.sentCount == sent && !d.fPairwiseInstalled);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      d.takeEAPOL(eapol, n, false);
      expect("the right one is then accepted", d.fPairwiseInstalled && d.fStation == kStationJoined);
   }
   // Given message 3 before message 1
   {
      OpenBCM43 d;
      AccessPoint a;
      setup(d, a);
      a.replay = 5;
      bytes = keyData(a, wrapped, d.fTarget.rsn, 20, true);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      sent = d.sentCount;
      d.takeEAPOL(eapol, n, false);
      expect("message 3 before message 1 is refused", d.sentCount == sent && !d.fPairwiseInstalled);
      n = keyFrame(a, eapol, 0x008A, a.aNonce, 0, 0, 0, false);
      d.takeEAPOL(eapol, n, false);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      n = n > 60 ? 60 : n;
      d.takeEAPOL(eapol, n, false);
      expect("a truncated frame is refused", !d.fPairwiseInstalled);
   }

   // Given a message 3 forged under an all-zero key
   {
      OpenBCM43 d;
      AccessPoint a;
      setup(d, a);
      memset(a.ptk, 0, sizeof(a.ptk));
      memset(a.aNonce, 0, sizeof(a.aNonce));
      a.replay = 5;
      bytes = keyData(a, wrapped, d.fTarget.rsn, 20, true);
      n = keyFrame(a, eapol, 0x13CA, a.aNonce, wrapped, bytes);
      // When
      d.takeEAPOL(eapol, n, false);
      // Then
      expect("a message 3 under an all-zero key is refused", d.sentCount == 0 && !d.fPairwiseInstalled);
   }

   // Data: transmit
   {
      mbuf_stub packet;
      memset(&packet, 0, sizeof(packet));
      static const UInt8 to[6] = { 0x01, 0x00, 0x5E, 0x00, 0x00, 0x01 };
      memcpy(packet.bytes, to, 6);
      memcpy(packet.bytes + 6, sSelf, 6);
      packet.bytes[12] = 0x08;
      packet.bytes[13] = 0x00;
      for (int i = 0; i < 100; i++)
         packet.bytes[14 + i] = i;
      packet.length = 114;
      driver.fTransmitPN = 77;
      // When
      UInt32 status = driver.outputPacket(&packet, 0);
      // Then
      UInt8 *f = lastFrame(driver);
      expect("packet accepted", status == kIOReturnOutputSuccess);
      expect("data header", f[0] == 0x08 && f[1] == 0x41 && !memcmp(f + 4, sAP, 6) && !memcmp(f + 10, sSelf, 6) && !memcmp(f + 16, to, 6));
      expect("packet number in the header", f[24] == 78 && f[27] == 0x20);
      UInt8 key[16];
      memcpy(key, ap.ptk + 32, 16);
      CryptoAES aes;
      UInt8 aad[32], nonce[13], mic[8];
      cryptoAESKey(&aes, key);
      UInt32 aadBytes = cryptoCCMPAAD(f, 24, aad, nonce, 78);
      memcpy(mic, f + 24 + 8 + 108, 8);
      expect("data decrypts", cryptoCCMDecrypt(&aes, nonce, aad, aadBytes, f + 32, 108, mic));
      expect("SNAP and payload", !memcmp(f + 32, "\xaa\xaa\x03\0\0\0\x08\0", 8) && f[40] == 0 && f[41] == 1 && f[139] == 99);
      driver.fStation = kStationAssociating;
      expect("not joined drops", driver.outputPacket(&packet, 0) == kIOReturnOutputDropped);
      driver.fStation = kStationJoined;
      driver.fTransmitBusy[driver.fTransmitNext] = true;
      expect("full ring stalls", driver.outputPacket(&packet, 0) == kIOReturnOutputStall && driver.fOutputStalled);
      driver.fTransmitBusy[driver.fTransmitNext] = false;
   }

   // Data: receive
   {
      UInt8 payload[128] = { 0xAA, 0xAA, 0x03, 0, 0, 0, 0x08, 0x00 };
      for (int i = 0; i < 60; i++)
         payload[8 + i] = i;
      driver.fReceivePN = 100;
      UInt32 received = driver.stubInterface.packets;
      // When
      n = ccmpFrame(frame, ap.ptk + 32, 101, 0, sAP, sSelf, sAP, payload, 68, false);
      driver.takeData(frame, n);
      // Then
      expect("unicast data arrives", driver.stubInterface.packets == received + 1 && driver.fReceivePN == 101);
      expect("Ethernet header", !memcmp(driver.stubInterface.last, sSelf, 6) && !memcmp(driver.stubInterface.last + 6, sAP, 6) && driver.stubInterface.last[12] == 8 && driver.stubInterface.lastBytes == 74);
      n = ccmpFrame(frame, ap.ptk + 32, 101, 0, sAP, sSelf, sAP, payload, 68, false);
      driver.takeData(frame, n);
      expect("replayed data is dropped", driver.stubInterface.packets == received + 1 && driver.fReplays == 1);
      n = ccmpFrame(frame, ap.ptk + 32, 102, 0, sAP, sSelf, sAP, payload, 68, false);
      frame[40] ^= 1;
      driver.takeData(frame, n);
      expect("altered data is dropped and the number not taken", driver.stubInterface.packets == received + 1 && driver.fReceivePN == 101 && driver.fDecryptErrors >= 1);
      n = ccmpFrame(frame, ap.ptk + 32, 102, 0, sAP, sSelf, sAP, payload, 68, false);
      driver.takeData(frame, n);
      expect("the good one is accepted", driver.stubInterface.packets == received + 2);
      static const UInt8 all[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
      driver.fGroupPN[2] = 5;
      UInt8 gtk[16];
      memcpy(gtk, ap.gtk, 16);
      n = ccmpFrame(frame, gtk, 6, 2, sAP, all, sAP, payload, 68, true);
      driver.takeData(frame, n);
      expect("group data arrives", driver.stubInterface.packets == received + 3 && driver.fGroupPN[2] == 6);
      n = ccmpFrame(frame, gtk, 7, 3, sAP, all, sAP, payload, 68, true);
      driver.takeData(frame, n);
      expect("unknown group key index is refused", driver.stubInterface.packets == received + 3);
      n = ccmpFrame(frame, ap.ptk + 32, 500, 1, sAP, sSelf, sAP, payload, 68, false);
      driver.takeData(frame, n);
      expect("unicast with a group index is refused", driver.stubInterface.packets == received + 3);
      n = ccmpFrame(frame, gtk, 8, 2, sAP, all, sSelf, payload, 68, true);
      driver.takeData(frame, n);
      expect("our own echo is dropped", driver.stubInterface.packets == received + 3);
      n = ccmpFrame(frame, ap.ptk + 32, 103, 0, sAP, sSelf, sAP, payload, 68, false);
      frame[1] &= ~0x40;
      memmove(frame + 24, payload, 68);
      driver.takeData(frame, 24 + 68);
      expect("plaintext data is dropped", driver.stubInterface.packets == received + 3 && driver.fPlaintextDropped >= 1);
      memset(frame, 0, 100);
      driver.takeData(frame, 10);
      driver.takeData(frame, 24);
      expect("short frames do not matter", driver.stubInterface.packets == received + 3);
   }

   // Rates
   driver.resetRates();
   for (int i = 0; i < 13; i++)
      driver.learnRate(true, 1);
   expect("rate goes up", driver.fRateStep == 2);
   for (int i = 0; i < 3; i++)
      driver.learnRate(false, 7);
   expect("rate goes down", driver.fRateStep == 1);

   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
