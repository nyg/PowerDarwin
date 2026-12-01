// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <stdlib.h>

unsigned gLogLines;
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

static const UInt8 sRSN[20] = { 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 2, 0, 0 };

static void attach(OpenBCM43 &driver)
{
   memcpy(driver.fSPROM.address, sSelf, 6);
   driver.fSPROM.maxPower = 72;
   driver.fStationTimer = &driver.stubTimer;
   driver.fScanTimer = &driver.stubScanTimer;
   driver.fInterface = &driver.stubInterface;
   driver.fNetworkStats = &driver.stubStats;
   driver.fEnabled = true;
   driver.fMicrocode = &driver;
   driver.forgetKeys();
}

static void setup(OpenBCM43 &driver, AccessPoint &ap)
{
   attach(driver);
   memcpy(driver.fTarget.bssid, sAP, 6);
   memcpy(driver.fTarget.rsn, sRSN, 20);
   driver.fTarget.rsnBytes = 20;
   driver.fTarget.channel = 2;
   driver.fChannel = 2;
   driver.fWirelessOn = driver.fTransmitReady = true;
   driver.fHasPMK = true;
   memcpy(driver.fPMK, ap.pmk, 32);
   driver.fWaitSeconds = kFirstWaitSeconds;
   driver.fStation = kStationHandshake;
   cryptoPTK(ap.pmk, sAP, sSelf, ap.aNonce, driver.fSNonce, ap.ptk);
}

static void sendMessage1(OpenBCM43 &driver, AccessPoint &ap, UInt64 replay, bool encrypted = false)
{
   UInt8 eapol[1024];
   ap.replay = replay;
   UInt32 bytes = keyFrame(ap, eapol, 0x008A, ap.aNonce, 0, 0, 0, false);
   driver.takeEAPOL(eapol, bytes, encrypted);
   cryptoPTK(ap.pmk, sAP, sSelf, ap.aNonce, driver.fSNonce, ap.ptk);
}

static void sendMessage3(OpenBCM43 &driver, AccessPoint &ap, UInt64 replay, const UInt8 *rsn = sRSN, bool gtk = true, UInt16 info = 0x13CA, const UInt8 *nonce = 0)
{
   UInt8 eapol[1024], wrapped[512];
   ap.replay = replay;
   UInt32 bytes = keyData(ap, wrapped, rsn, 20, gtk);
   bytes = keyFrame(ap, eapol, info, nonce ? nonce : ap.aNonce, wrapped, bytes);
   driver.takeEAPOL(eapol, bytes, false);
}

static void sendGroupKey(OpenBCM43 &driver, AccessPoint &ap, UInt64 replay, UInt64 rsc, bool encrypted)
{
   UInt8 eapol[1024], wrapped[512];
   ap.replay = replay;
   UInt32 bytes = keyData(ap, wrapped, 0, 0, true);
   bytes = keyFrame(ap, eapol, 0x1382, 0, wrapped, bytes, rsc);
   driver.takeEAPOL(eapol, bytes, encrypted);
}

static void joinWith(OpenBCM43 &driver, AccessPoint &ap)
{
   setup(driver, ap);
   sendMessage1(driver, ap, 1);
   sendMessage3(driver, ap, 2);
}

static bool answered(OpenBCM43 &driver, AccessPoint &ap, UInt16 info, UInt64 replay)
{
   const UInt8 *eapol = lastFrame(driver) + kManagementHeaderBytes + 8;
   UInt8 copy[512], digest[16];
   UInt32 bytes = OSReadBigInt16(eapol, 2) + 4;

   memcpy(copy, eapol, bytes);
   memset(copy + 4 + kKeyMICOffset, 0, 16);
   cryptoEAPOLMIC(ap.ptk, copy, bytes, digest);
   return !memcmp(digest, eapol + 4 + kKeyMICOffset, 16) && OSReadBigInt16(eapol + 4, kKeyInfoOffset) == info &&
      OSReadBigInt64(eapol + 4, kKeyReplayOffset) == replay;
}

static void testHandshake(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   setup(driver, ap);
   // When
   sendMessage1(driver, ap, 1);
   // Then
   const UInt8 *frame = lastFrame(driver), *key = frame + 24 + 8 + 4;
   expect("message 2 has the plain header", frame[0] == 0x08 && frame[1] == 0x01);
   expect("message 2 goes to the access point", !memcmp(frame + 4, sAP, 6) && !memcmp(frame + 10, sSelf, 6));
   expect("message 2 has its information, MIC and replay counter", answered(driver, ap, kKeyInfoVersion | kKeyInfoPairwise | kKeyInfoMIC, 1));
   expect("message 2 has the RSN element", OSReadBigInt16(key, kKeyDataLengthOffset) == 22 && !memcmp(key + kKeyDataOffset, sRSNElement, 22));
   expect("message 2 has the nonce", !memcmp(key + kKeyNonceOffset, driver.fSNonce, 32));
   // When
   sendMessage3(driver, ap, 2);
   // Then
   expect("message 4 has its information, MIC and replay counter", answered(driver, ap, 0x030A, 2));
   expect("joined", driver.fStation == kStationJoined && driver.linkActive && driver.fPairwiseInstalled);
   expect("group key", driver.fGroupValid[1] && !memcmp(driver.fGroupBytes[1], ap.gtk, 16));
   expect("a join makes it keep trying", driver.fKeep && driver.fJoins == 1);
   expect("the monitor runs", driver.stubTimer.armed && driver.stubTimer.timeout == kMonitorMilliseconds);
}

static void testRepeatedMessages(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   UInt8 nonce[32];
   setup(driver, ap);
   sendMessage1(driver, ap, 1);
   memcpy(nonce, driver.fSNonce, 32);
   // When
   sendMessage1(driver, ap, 2);
   // Then
   expect("a repeated message 1 keeps the nonce", !memcmp(nonce, driver.fSNonce, 32) && answered(driver, ap, 0x010A, 2));
   // When
   ap.aNonce[0] ^= 1;
   sendMessage1(driver, ap, 3);
   // Then
   expect("a new message 1 gets a new nonce", memcmp(nonce, driver.fSNonce, 32) != 0);

   // Given
   sendMessage3(driver, ap, 4);
   UInt32 links = driver.linkChanges, sent = driver.sentCount;
   driver.fTransmitPN = 77;
   driver.fReceivePN = 55;
   // When
   sendMessage3(driver, ap, 5);
   // Then
   expect("a repeated message 3 is answered", driver.sentCount == sent + 1);
   expect("the packet numbers are not reset", driver.fTransmitPN == 77 && driver.fReceivePN == 55);
   expect("the link does not flap", driver.linkChanges == links);
   // When
   sent = driver.sentCount;
   sendMessage3(driver, ap, 5);
   // Then
   expect("a replayed message 3 is not answered", driver.sentCount == sent && driver.fTransmitPN == 77);
   // When
   sendMessage1(driver, ap, 9);
   // Then
   expect("a plain message 1 cannot restart it", driver.fPairwiseInstalled && driver.fStation == kStationJoined);
   // When
   sendMessage1(driver, ap, 10, true);
   // Then
   expect("an encrypted message 1 makes it join again", driver.fStation == kStationWaiting && !driver.fPairwiseInstalled && driver.fHasPMK);
}

static void testGroupKeys(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWith(driver, ap);
   for (int i = 0; i < 16; i++)
      ap.gtk[i] = 0x30 + i;
   ap.gtkIndex = 2;
   // When
   sendGroupKey(driver, ap, 10, 0x123456, true);
   // Then
   expect("group rekey", driver.fRekeys == 1 && driver.fGroupValid[2] && !memcmp(driver.fGroupBytes[2], ap.gtk, 16) && driver.fGroupPN[2] == 0x123456);
   expect("the group reply is encrypted", (lastFrame(driver)[1] & 0x40) != 0);
   // When
   UInt32 sent = driver.sentCount;
   sendGroupKey(driver, ap, 11, 0, false);
   // Then
   expect("a plain group rekey is refused", driver.fRekeys == 1 && driver.sentCount == sent);
   // When
   driver.fGroupPN[2] = 999;
   sendGroupKey(driver, ap, 12, 0, true);
   // Then
   expect("the same group key keeps its packet number", driver.fGroupPN[2] == 999);
}

static void testBadMessages(void)
{
   for (int kind = 0; kind < 7; kind++) {
      // Given
      OpenBCM43 driver;
      AccessPoint ap;
      UInt8 other[20], nonce[32], eapol[1024], wrapped[512];
      setup(driver, ap);
      sendMessage1(driver, ap, 1);
      memcpy(other, sRSN, 20);
      other[14] ^= 1;
      memcpy(nonce, ap.aNonce, 32);
      nonce[0] ^= 1;
      UInt32 sent = driver.sentCount, bytes;
      // When
      ap.replay = 2;
      bytes = keyData(ap, wrapped, sRSN, 20, true);
      bytes = keyFrame(ap, eapol, 0x13CA, ap.aNonce, wrapped, bytes);
      if (kind == 0) {
         eapol[4 + kKeyMICOffset] ^= 1;
         driver.takeEAPOL(eapol, bytes, false);
      } else if (kind == 1)
         sendMessage3(driver, ap, 2, other);
      else if (kind == 2)
         sendMessage3(driver, ap, 2, sRSN, false);
      else if (kind == 3)
         sendMessage3(driver, ap, 2, sRSN, true, 0x13CA, nonce);
      else if (kind == 4)
         sendMessage3(driver, ap, 2, sRSN, true, 0x038A);
      else if (kind == 5)
         driver.takeEAPOL(eapol, 60, false);
      else
         sendMessage3(driver, ap, 2, 0);
      // Then
      static const char *names[7] = { "a wrong MIC is refused", "a different RSN element is refused", "no group key is refused",
         "a different nonce is refused", "message 3 without the secure and install bits is refused", "a truncated frame is refused",
         "message 3 without an RSN element is refused" };
      bool ends = kind == 1 || kind == 2 || kind == 6;
      expect(names[kind], !driver.fPairwiseInstalled && driver.fStation == (ends ? (UInt32)kStationIdle : (UInt32)kStationHandshake));
      expect("nothing but a deauthentication is sent after it", driver.sentCount == sent + (ends ? 1 : 0) &&
         (!ends || lastFrame(driver)[0] == kManagementDeauthentication));
      if (!ends) {
         // When
         sendMessage3(driver, ap, 3);
         // Then
         expect("the right one is then accepted", driver.fPairwiseInstalled && driver.fStation == kStationJoined);
      } else
         expect("the key is forgotten when it never joined", !driver.fHasPMK && !driver.fPMK[5]);
   }
   for (int kind = 0; kind < 2; kind++) {
      // Given
      OpenBCM43 driver;
      AccessPoint ap;
      setup(driver, ap);
      if (kind == 1) {
         memset(ap.ptk, 0, sizeof(ap.ptk));
         memset(ap.aNonce, 0, sizeof(ap.aNonce));
      }
      // When
      sendMessage3(driver, ap, 5);
      // Then
      expect("message 3 before message 1 is refused", driver.sentCount == 0 && !driver.fPairwiseInstalled);
   }
}

static void testTransmit(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWith(driver, ap);
   static const UInt8 to[6] = { 0x01, 0x00, 0x5E, 0x00, 0x00, 0x01 };
   mbuf_stub packet;
   memset(&packet, 0, sizeof(packet));
   memcpy(packet.bytes, to, 6);
   memcpy(packet.bytes + 6, sSelf, 6);
   packet.bytes[12] = 0x08;
   for (int i = 0; i < 100; i++)
      packet.bytes[14 + i] = i;
   packet.length = 114;
   driver.fTransmitPN = 77;
   // When
   UInt32 status = driver.outputPacket(&packet, 0);
   // Then
   UInt8 *f = lastFrame(driver);
   expect("packet accepted", status == kIOReturnOutputSuccess && driver.stubStats.outputPackets == 1);
   expect("data header", f[0] == 0x08 && f[1] == 0x41 && !memcmp(f + 4, sAP, 6) && !memcmp(f + 10, sSelf, 6) && !memcmp(f + 16, to, 6));
   expect("packet number in the header", f[24] == 78 && f[27] == 0x20);
   CryptoAES aes;
   UInt8 aad[32], nonce[13], mic[8];
   cryptoAESKey(&aes, ap.ptk + 32);
   UInt32 aadBytes = cryptoCCMPAAD(f, 24, aad, nonce, 78);
   memcpy(mic, f + 24 + 8 + 108, 8);
   expect("data decrypts", cryptoCCMDecrypt(&aes, nonce, aad, aadBytes, f + 32, 108, mic));
   expect("SNAP and payload", !memcmp(f + 32, "\xaa\xaa\x03\0\0\0\x08\0", 8) && f[40] == 0 && f[41] == 1 && f[139] == 99);
   // When
   driver.fTransmitBusy[driver.fTransmitNext] = true;
   status = driver.outputPacket(&packet, 0);
   // Then
   expect("a full ring stalls", status == kIOReturnOutputStall && driver.fOutputStalled);
   // When
   driver.fTransmitBusy[driver.fTransmitNext] = false;
   driver.fChannel = 8;
   status = driver.outputPacket(&packet, 0);
   // Then
   expect("nothing is sent on another channel", status == kIOReturnOutputDropped);
   // When
   driver.fChannel = 2;
   driver.fStation = kStationAssociating;
   status = driver.outputPacket(&packet, 0);
   // Then
   expect("nothing is sent before it has joined", status == kIOReturnOutputDropped && driver.stubStats.outputErrors == 2);
}

struct Receiver {
   OpenBCM43 driver;
   AccessPoint ap;
   UInt8 payload[128], frame[2400], gtk[16];

   Receiver(void) {
      joinWith(driver, ap);
      memset(payload, 0, sizeof(payload));
      memcpy(payload, "\xaa\xaa\x03\0\0\0\x08\0", 8);
      for (int i = 0; i < 60; i++)
         payload[8 + i] = i;
      driver.fReceivePN = 100;
      driver.fReceiveWindow = 1;
      memcpy(gtk, ap.gtk, 16);
   }
   UInt32 make(UInt64 pn, UInt8 index, const UInt8 *key, const UInt8 *to, const UInt8 *from) {
      return ccmpFrame(frame, key, pn, index, sAP, to, from, payload, 68, false);
   }
   void unicast(UInt64 pn, bool retry = false) {
      UInt32 bytes = make(pn, 0, ap.ptk + 32, sSelf, sAP);
      if (retry)
         frame[1] |= kFrameRetry;
      driver.takeData(frame, bytes);
   }
   void group(UInt64 pn, UInt8 index, const UInt8 *from) {
      static const UInt8 all[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
      driver.takeData(frame, make(pn, index, gtk, all, from));
   }
   UInt32 packets(void) { return driver.stubInterface.packets; }
};

static void testReceive(void)
{
   // Given
   Receiver r;
   // When
   r.unicast(101);
   // Then
   IONetworkInterface &interface = r.driver.stubInterface;
   expect("unicast data arrives", r.packets() == 1 && r.driver.fReceivePN == 101 && r.driver.stubStats.inputPackets == 1);
   expect("Ethernet header", !memcmp(interface.last, sSelf, 6) && !memcmp(interface.last + 6, sAP, 6) && interface.last[12] == 8 && interface.lastBytes == 74);
   // When
   UInt32 bytes = r.make(102, 0, r.ap.ptk + 32, sSelf, sAP);
   r.frame[40] ^= 1;
   r.driver.takeData(r.frame, bytes);
   // Then
   expect("altered data is dropped and its number not taken", r.packets() == 1 && r.driver.fReceivePN == 101 && r.driver.fDecryptErrors == 1 && r.driver.stubStats.inputErrors == 1);
   // When
   r.unicast(102, true);
   // Then
   expect("a first copy with the retry bit arrives", r.packets() == 2);
   // When
   r.driver.fGroupPN[1] = 5;
   r.group(6, 1, sAP);
   // Then
   expect("group data arrives", r.packets() == 3 && r.driver.fGroupPN[1] == 6);
   // When
   r.group(7, 3, sAP);
   // Then
   expect("an unknown group key index is refused", r.packets() == 3);
   // When
   r.driver.takeData(r.frame, r.make(500, 1, r.ap.ptk + 32, sSelf, sAP));
   // Then
   expect("unicast with a group index is refused", r.packets() == 3);
   // When
   r.group(8, 1, sSelf);
   // Then
   expect("our own echo is dropped", r.packets() == 3);
   // When
   r.make(103, 0, r.ap.ptk + 32, sSelf, sAP);
   r.frame[1] &= ~kFrameProtected;
   memmove(r.frame + 24, r.payload, 68);
   r.driver.takeData(r.frame, 24 + 68);
   // Then
   expect("data in the clear is dropped", r.packets() == 3 && r.driver.fPlaintextDropped == 1);
   // When
   memset(r.frame, 0, 100);
   r.driver.takeData(r.frame, 10);
   r.driver.takeData(r.frame, 24);
   // Then
   expect("short frames do not matter", r.packets() == 3);
}

static void testReplays(void)
{
   // Given
   Receiver r;
   r.unicast(101);
   // When
   r.unicast(101, true);
   r.unicast(101);
   // Then
   expect("copies are dropped and counted as duplicates", r.packets() == 1 && r.driver.fReplays == 2 && r.driver.fDuplicates == 2 &&
      r.driver.fRetryDuplicates == 1 && r.driver.fOutOfOrder == 0 && r.driver.fMissing == 0);
   // When
   r.unicast(104);
   // Then
   expect("a gap is counted", r.packets() == 2 && r.driver.fMissing == 2);
   // When
   r.unicast(103);
   // Then
   expect("a late first copy is dropped and counted as out of order", r.packets() == 2 && r.driver.fOutOfOrder == 1 && r.driver.fReplays == 3);
   // When
   r.unicast(101);
   // Then
   expect("an older copy is still a duplicate", r.driver.fDuplicates == 3 && r.driver.fOutOfOrder == 1);
   // When
   r.unicast(300);
   r.unicast(299);
   r.unicast(236);
   // Then
   expect("a long gap empties the window", r.driver.fOutOfOrder == 2 && r.driver.fDuplicates == 4);
   // When
   r.driver.fGroupPN[1] = 5;
   r.group(5, 1, sAP);
   // Then
   expect("group copies are counted apart", r.driver.fGroupReplays == 1 && r.driver.fDuplicates == 4 && r.packets() == 3);
}

static UInt32 beaconFrame(UInt8 *frame, const UInt8 *bssid, const char *name, UInt8 channel, const UInt8 *country, UInt32 countryBytes, bool rsn = true)
{
   UInt32 offset = 36;

   memset(frame, 0, 36);
   frame[0] = 0x80;
   memcpy(frame + 16, bssid, 6);
   OSWriteLittleInt16(frame, 32, 100);
   OSWriteLittleInt16(frame, 34, 0x0411);
   frame[offset++] = 0;
   frame[offset++] = strlen(name);
   memcpy(frame + offset, name, strlen(name));
   offset += strlen(name);
   frame[offset++] = 3;
   frame[offset++] = 1;
   frame[offset++] = channel;
   if (country) {
      frame[offset++] = 7;
      frame[offset++] = countryBytes;
      memcpy(frame + offset, country, countryBytes);
      offset += countryBytes;
   }
   if (rsn) {
      frame[offset++] = 48;
      frame[offset++] = 20;
      memcpy(frame + offset, sRSN, 20);
      offset += 20;
   }
   return offset;
}

static void hear(OpenBCM43 &driver, const char *name, UInt8 channel, SInt32 signal, const UInt8 *country = 0, UInt32 countryBytes = 0, UInt8 last = 0x55, bool rsn = true)
{
   UInt8 frame[512], bssid[6];

   memcpy(bssid, sAP, 6);
   bssid[5] = last;
   driver.handleFrame(frame, beaconFrame(frame, bssid, name, channel, country, countryBytes, rsn), signal);
}

static void finishScan(OpenBCM43 &driver)
{
   for (int i = 0; i < 20 && driver.fScanChannel; i++)
      driver.scanStep();
}

static void answer(OpenBCM43 &driver, UInt8 type, UInt16 a, UInt16 b, UInt16 c)
{
   UInt8 frame[64];

   memset(frame, 0, sizeof(frame));
   frame[0] = type;
   memcpy(frame + 4, sSelf, 6);
   memcpy(frame + 10, sAP, 6);
   memcpy(frame + 16, sAP, 6);
   OSWriteLittleInt16(frame, 24, a);
   OSWriteLittleInt16(frame, 26, b);
   OSWriteLittleInt16(frame, 28, c);
   driver.handleFrame(frame, 30, -60);
}

static void reach(OpenBCM43 &driver, AccessPoint &ap, UInt32 station, bool start)
{
   if (start)
      driver.join((const UInt8 *)"net", 3, ap.pmk, false);
   hear(driver, "net", 2, -60);
   finishScan(driver);
   if (station == kStationAuthenticating)
      return;
   answer(driver, kManagementAuthentication, 0, 2, 0);
   if (station == kStationAssociating)
      return;
   answer(driver, kManagementAssociationResponse, 0x0411, 0, 0xC001);
   if (station == kStationHandshake)
      return;
   sendMessage1(driver, ap, 1);
   sendMessage3(driver, ap, 2);
}

static void testJoin(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   // When
   IOReturn status = driver.join((const UInt8 *)"net", 3, ap.pmk, false);
   // Then
   expect("a join starts with a passive scan", status == kIOReturnSuccess && driver.fStation == kStationScanning && driver.fScanChannel == 1 && driver.sentCount == 0);
   expect("a second join is refused", driver.join((const UInt8 *)"net", 3, ap.pmk, false) == kIOReturnBusy);
   // When
   hear(driver, "other", 2, -30, 0, 0, 0x66);
   hear(driver, "net", 11, -70, 0, 0, 0x77);
   hear(driver, "net", 2, -60);
   finishScan(driver);
   // Then
   expect("eleven channels are scanned", driver.channelSwitches == 11);
   expect("the strongest access point of the name is chosen", driver.fTarget.channel == 2 && driver.fTarget.bssid[5] == 0x55 && driver.fSignal == -960);
   UInt8 *f = lastFrame(driver);
   expect("authentication is sent", driver.sentCount == 1 && f[0] == kManagementAuthentication && f[24] == 0 && f[26] == 1);
   // When
   answer(driver, kManagementAuthentication, 0, 2, 0);
   // Then
   f = lastFrame(driver);
   expect("association is sent with the RSN element", driver.sentCount == 2 && f[0] == 0 && f[24] == 0x11 && f[25] == 0x04 &&
      f[28] == 0 && f[29] == 3 && !memcmp(f + 30, "net", 3) && !memcmp(f + 43, sRSNElement, 22));
   // When
   answer(driver, kManagementAssociationResponse, 0x0411, 0, 0xC001);
   // Then
   expect("it waits for the handshake", driver.fStation == kStationHandshake && driver.stubTimer.timeout == kHandshakeTimeoutMilliseconds);
   // When
   sendMessage1(driver, ap, 1);
   sendMessage3(driver, ap, 2);
   // Then
   expect("it joins", driver.fStation == kStationJoined && driver.linkActive);
   expect("a scan's command is refused while joined", driver.join((const UInt8 *)"net", 3, ap.pmk, false) == kIOReturnBusy && driver.burst(2) == kIOReturnBusy);
   // When
   driver.leave("test");
   // Then
   expect("leaving sends a deauthentication, forgets the key and stops", lastFrame(driver)[0] == kManagementDeauthentication && !driver.fHasPMK &&
      !driver.fPMK[5] && driver.fStation == kStationIdle && !driver.linkActive && !driver.fWirelessOn && !driver.stubTimer.armed && !driver.fKeep);
}

static void testJoinFailures(void)
{
   for (int keep = 0; keep < 2; keep++) {
      for (int kind = 0; kind < 6; kind++) {
         // Given
         OpenBCM43 driver;
         AccessPoint ap;
         attach(driver);
         driver.join((const UInt8 *)"net", 3, ap.pmk, keep != 0);
         // When
         if (kind == 0)
            finishScan(driver);
         else if (kind == 1) {
            driver.transmitFails = true;
            reach(driver, ap, kStationAuthenticating, false);
         } else if (kind == 2) {
            reach(driver, ap, kStationAuthenticating, false);
            for (int i = 0; i < 4; i++)
               driver.stationStep();
         } else if (kind == 3) {
            reach(driver, ap, kStationAuthenticating, false);
            answer(driver, kManagementAuthentication, 0, 2, 13);
         } else if (kind == 4) {
            reach(driver, ap, kStationAssociating, false);
            answer(driver, kManagementAssociationResponse, 0x0411, 17, 0);
         } else {
            reach(driver, ap, kStationHandshake, false);
            driver.stationStep();
         }
         // Then
         static const char *names[6] = { "a network that is not heard", "a burst that is refused", "no answer", "authentication refused",
            "association refused", "no message 1" };
         if (keep)
            expect(names[kind], driver.fStation == kStationWaiting && driver.fHasPMK && driver.stubTimer.armed && driver.stubTimer.timeout == 2000 && !driver.fWirelessOn);
         else
            expect(names[kind], driver.fStation == kStationIdle && !driver.fHasPMK && !driver.stubTimer.armed && !driver.fWirelessOn);
         if (kind == 2)
            expect("four tries are made", driver.sentCount == 4);
         if (kind <= 1)
            expect("nothing is sent", driver.sentCount == 0);
      }
   }
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   driver.powerFails = true;
   // When
   IOReturn status = driver.join((const UInt8 *)"net", 3, ap.pmk, true);
   // Then
   expect("a chip that does not start ends the join", status == kIOReturnIOError && driver.fStation == kStationIdle && !driver.fHasPMK);
   expect("an empty name is refused", driver.join((const UInt8 *)"", 0, ap.pmk, false) == kIOReturnBadArgument);
   driver.fEnabled = false;
   expect("an interface that is down is refused", driver.join((const UInt8 *)"net", 3, ap.pmk, false) == kIOReturnNotReady);
}

static void testRejoin(void)
{
   for (int kind = 0; kind < 3; kind++) {
      // Given
      OpenBCM43 driver;
      AccessPoint ap;
      attach(driver);
      reach(driver, ap, kStationJoined, true);
      driver.fTransmitPN = 500;
      UInt32 sent = driver.sentCount;
      expect("joined before the loss", driver.fStation == kStationJoined);
      // When
      if (kind == 0) {
         answer(driver, kManagementDeauthentication, 6, 0, 0);
         expect("nothing is sent back to the access point", driver.sentCount == sent);
      } else if (kind == 1)
         answer(driver, kManagementDisassociation, 4, 0, 0);
      else
         for (UInt32 i = 0; i < kBeaconLossSeconds; i++)
            driver.stationStep();
      // Then
      expect("a loss ends the link and keeps the key", driver.fStation == kStationWaiting && !driver.linkActive && driver.fHasPMK &&
         driver.fPMK[5] == ap.pmk[5] && !driver.fPairwiseInstalled && !driver.fPTKReady && !driver.fWirelessOn);
      expect("it waits two seconds", driver.stubTimer.armed && driver.stubTimer.timeout == 2000 && driver.fLosses == 1);
      // When
      driver.stationStep();
      // Then
      expect("it scans again", driver.fStation == kStationScanning && driver.fScanChannel == 1);
      // When
      for (int i = 0; i < 32; i++)
         ap.aNonce[i] += 3;
      reach(driver, ap, kStationJoined, false);
      // Then
      expect("it joins again with new keys", driver.fStation == kStationJoined && driver.linkActive && driver.fJoins == 2 && driver.fTransmitPN <= 1);
   }
}

static void testWaiting(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   reach(driver, ap, kStationJoined, true);
   answer(driver, kManagementDeauthentication, 6, 0, 0);
   // When
   UInt32 waits[8];
   for (int i = 0; i < 8; i++) {
      waits[i] = driver.stubTimer.timeout / 1000;
      driver.stationStep();
      finishScan(driver);
   }
   // Then
   expect("the wait doubles up to a minute", waits[0] == 2 && waits[1] == 4 && waits[2] == 8 && waits[3] == 16 && waits[4] == 32 && waits[5] == 60 && waits[6] == 60);
   expect("it never gives up", driver.fStation == kStationWaiting && driver.fHasPMK && driver.fLosses == 1);
   // When
   unsigned lines = gLogLines;
   for (int i = 0; i < 100; i++) {
      driver.stationStep();
      finishScan(driver);
   }
   // Then
   expect("a network that stays away fills no log", gLogLines == lines && driver.fStation == kStationWaiting);
   // When
   driver.stationStep();
   reach(driver, ap, kStationJoined, false);
   driver.stationStep();
   answer(driver, kManagementDeauthentication, 6, 0, 0);
   // Then
   expect("a join that does not last keeps the long wait", driver.fStation == kStationWaiting && driver.stubTimer.timeout == 60000);
   // When
   driver.stationStep();
   reach(driver, ap, kStationJoined, false);
   for (UInt32 i = 0; i <= kSettledSeconds; i++) {
      hear(driver, "net", 2, -60);
      driver.stationStep();
   }
   answer(driver, kManagementDeauthentication, 6, 0, 0);
   // Then
   expect("one that lasts makes it short again", driver.stubTimer.timeout == 2000);
   // When
   driver.leave("test");
   // Then
   expect("leaving ends the wait", driver.fStation == kStationIdle && !driver.stubTimer.armed && !driver.fHasPMK);
   // When
   UInt32 starts = driver.powerUps;
   driver.stationStep();
   // Then
   expect("nothing starts after it", driver.fStation == kStationIdle && driver.powerUps == starts);

   // Given
   OpenBCM43 other;
   attach(other);
   reach(other, ap, kStationJoined, true);
   // When
   other.fEnabled = false;
   other.lose("interface down");
   // Then
   expect("an interface that is down waits without a timer", other.fStation == kStationWaiting && !other.stubTimer.armed && other.fHasPMK);
   // When
   starts = other.powerUps;
   other.stationStep();
   // Then
   expect("and starts nothing", other.fStation == kStationWaiting && other.powerUps == starts);
}

static void testMonitor(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   reach(driver, ap, kStationJoined, true);
   // When
   for (int i = 0; i < 60; i++) {
      if (i % kBeaconLossSeconds == 0)
         hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("a few beacons keep it joined", driver.fStation == kStationJoined && driver.published > 50);
   expect("the signal follows the beacons", driver.fSignal / 16 > -60 && driver.fSignal / 16 < -49);
   // When
   UInt32 beacons = driver.fTargetBeacons;
   hear(driver, "net", 2, -20, 0, 0, 0x99);
   // Then
   expect("another access point's beacons do not count", driver.fTargetBeacons == beacons);
   // When
   driver.fTransmitErrors = 5;
   for (UInt32 i = 0; i < kTransmitErrorSeconds; i++) {
      hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("old transmit errors are forgotten", driver.fTransmitErrors == 0);
   // When
   driver.fTransmitReady = false;
   driver.fTransmitBarred = true;
   UInt32 sent = driver.sentCount;
   driver.stationStep();
   // Then
   expect("transmission turned off ends it for good", driver.fStation == kStationIdle && !driver.fHasPMK && driver.sentCount == sent && !driver.stubTimer.armed);

   // Given
   OpenBCM43 other;
   attach(other);
   reach(other, ap, kStationJoined, true);
   // When
   other.fTransmitBarred = true;
   answer(other, kManagementDeauthentication, 6, 0, 0);
   // Then
   expect("a barred transmitter never joins again by itself", other.fStation == kStationIdle && !other.stubTimer.armed);
   // When
   IOReturn status = other.join((const UInt8 *)"net", 3, ap.pmk, false);
   // Then
   expect("a new join lifts the bar", status == kIOReturnSuccess && !other.fTransmitBarred);
}

static void testCountry(void)
{
   static const UInt8 europe[6] = { 'C', 'H', ' ', 1, 13, 20 }, low[6] = { 'X', 'X', ' ', 1, 13, 5 },
      upper[6] = { 'X', 'X', ' ', 5, 7, 20 }, split[12] = { 'X', 'X', ' ', 36, 4, 23, 1, 1, 20, 2, 4, 7 },
      first[6] = { 'X', 'X', ' ', 1, 1, 20 }, odd[9] = { 'X', 'X', ' ', 201, 1, 1, 1, 11, 30 };
   static const struct { const char *name; const UInt8 *element; UInt32 bytes; bool joins; SInt32 limit; } sCases[] = {
      { "no country element", 0, 0, true, 40 }, { "a country with 20 dBm", europe, 6, true, 40 }, { "a country with 5 dBm", low, 6, true, 20 },
      { "a country without the channel", upper, 6, false, 0 }, { "a country with several ranges", split, 12, true, 28 },
      { "a country with an extension triplet", odd, 9, true, 40 }, { "an element that is cut", europe, 5, true, 40 },
      { "a range that ends before the channel", first, 6, false, 0 } };
   for (UInt32 i = 0; i < sizeof(sCases) / sizeof(sCases[0]); i++) {
      // Given
      OpenBCM43 driver;
      AccessPoint ap;
      attach(driver);
      driver.join((const UInt8 *)"net", 3, ap.pmk, false);
      // When
      hear(driver, "net", 2, -60, sCases[i].element, sCases[i].bytes);
      finishScan(driver);
      // Then
      expect(sCases[i].name, (driver.fStation == kStationAuthenticating) == sCases[i].joins && (!sCases[i].joins || driver.fPowerLimit == sCases[i].limit) &&
         driver.sentCount == (sCases[i].joins ? 1u : 0u));
   }
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   driver.fSPROM.maxPower = 12;
   driver.join((const UInt8 *)"net", 3, ap.pmk, false);
   // When
   hear(driver, "net", 2, -60, europe, 6);
   finishScan(driver);
   // Then
   expect("the SPROM's limit holds", driver.fPowerLimit == 12);
   for (int kind = 0; kind < 2; kind++) {
      // Given
      OpenBCM43 other;
      attach(other);
      other.join((const UInt8 *)"net", 3, ap.pmk, false);
      // When
      hear(other, "net", kind ? 2 : 13, -60, europe, 6, 0x55, kind == 0);
      finishScan(other);
      // Then
      expect(kind ? "a network without WPA2 is refused" : "channel 13 is refused", other.fStation == kStationIdle && other.sentCount == 0);
   }
}

static void testBadBeacons(void)
{
   for (int kind = 0; kind < 5; kind++) {
      // Given
      OpenBCM43 driver;
      UInt8 frame[512];
      attach(driver);
      UInt32 bytes = beaconFrame(frame, sAP, kind == 0 ? "0123456789012345678901234567890123456789" : "net", 2, 0, 0);
      if (kind == 2)
         bytes--;
      else if (kind == 3)
         bytes = 36 + 5 + 2;
      else if (kind == 4)
         bytes = 30;
      // When
      UInt8 *copy = (UInt8 *)malloc(bytes);
      memcpy(copy, frame, bytes);
      driver.handleFrame(copy, bytes, -50);
      free(copy);
      // Then
      static const char *names[5] = { "a long name is refused", "a good beacon is recorded", "a cut beacon is refused",
         "a beacon cut after an element's length is refused", "a short beacon is refused" };
      expect(names[kind], driver.fNetworks == (kind == 1 ? 1u : 0u) && driver.fMalformed == (kind == 1 ? 0u : 1u) && driver.fRecorded[0].used == (kind == 1));
   }
}

static void testSignal(void)
{
   static const struct { UInt8 raw; UInt16 status0, status3; SInt32 signal; } sCases[] = {
      { 31, 0, 0, -57 }, { 63, 0, 0, -25 }, { 0, 0, 0, -88 }, { 200, 0, 0, -25 }, { 31, 0, 0x400, -32 },
      { 0xC0, 1, 0, -76 }, { 0xC0, 1, 0x400, -48 }, { 10, 1, 0, 8 } };
   for (UInt32 i = 0; i < sizeof(sCases) / sizeof(sCases[0]); i++) {
      // Given
      UInt8 buffer[32];
      memset(buffer, 0, sizeof(buffer));
      buffer[6] = sCases[i].raw;
      OSWriteLittleInt16(buffer, 4, sCases[i].status0);
      OSWriteLittleInt16(buffer, 10, sCases[i].status3);
      // When
      SInt32 signal = OpenBCM43::signalOf(buffer);
      // Then
      expect("the signal is bwn's", signal == sCases[i].signal);
   }
}

static void samples(OpenBCM43 &driver, UInt32 where, UInt8 a, UInt8 b, UInt8 c, UInt8 d)
{
   driver.shared[where / 2] = a | (b << 8);
   driver.shared[where / 2 + 1] = c | (d << 8);
}

static void attachPower(OpenBCM43 &driver)
{
   attach(driver);
   driver.fSPROM.idleTSSI = 62;
   driver.fIdleTSSI = 66;
   for (int i = 0; i < 64; i++)
      driver.fPowerTable[i] = 100 - i * 2;
   samples(driver, kSharedTSSICCK, 0x7F, 0x7F, 0x7F, 0x7F);
   samples(driver, kSharedTSSIOFDM, 0x7F, 0x7F, 0x7F, 0x7F);
   driver.fTransmitReady = driver.fWirelessOn = true;
   driver.fPowerLimit = 40;
}

static void receiveOFDM(OpenBCM43 &driver, const UInt8 *to, bool ofdm)
{
   UInt8 buffer[32], frame[24];

   memset(buffer, 0, sizeof(buffer));
   memset(frame, 0, sizeof(frame));
   OSWriteLittleInt16(buffer, 4, ofdm ? kReceiveOFDM : 0);
   memcpy(frame + 4, to, 6);
   driver.countOFDM(buffer, frame);
}

static void testPower(void)
{
   static const struct { const char *name; UInt32 where; UInt8 raw[4]; UInt16 flags; bool valid; SInt32 tssi, power; } sCases[] = {
      { "a CCK sample is used as it is", kSharedTSSICCK, { 58, 58, 58, 58 }, 0, true, 58, 100 - 54 * 2 },
      { "an average is rounded", kSharedTSSICCK, { 57, 58, 58, 58 }, 0, true, 58, 100 - 54 * 2 },
      { "an unset CCK sample", kSharedTSSICCK, { 58, 58, 58, 0x7F }, 0, false, 0, 0 },
      { "a CCK sample of zero", kSharedTSSICCK, { 58, 0, 58, 58 }, 0, false, 0, 0 },
      { "an OFDM sample turns by 32", kSharedTSSIOFDM, { 0x5A, 0x5A, 0x5A, 0x5A }, 0, true, 58, 100 - 54 * 2 },
      { "an OFDM sample wraps at 64", kSharedTSSIOFDM, { 26, 26, 26, 26 }, 0, true, 58, 100 - 54 * 2 },
      { "a low OFDM sample", kSharedTSSIOFDM, { 40, 40, 40, 40 }, 0, true, 8, 100 - 4 * 2 },
      { "an unset OFDM sample", kSharedTSSIOFDM, { 0x7F, 26, 26, 26 }, 0, false, 0, 0 },
      { "an OFDM sample of zero", kSharedTSSIOFDM, { 26, 26, 0, 26 }, 0, false, 0, 0 },
      { "the CCK boost takes 13 from OFDM", kSharedTSSIOFDM, { 26, 26, 26, 26 }, kHostFlagCCKBoost, true, 45, 100 - 41 * 2 },
      { "the CCK boost stops at zero", kSharedTSSIOFDM, { 40, 40, 40, 40 }, kHostFlagCCKBoost, true, 0, 100 },
      { "the CCK boost does not change CCK", kSharedTSSICCK, { 58, 58, 58, 58 }, kHostFlagCCKBoost, true, 58, 100 - 54 * 2 },
      { "the index stops at zero", kSharedTSSICCK, { 1, 1, 1, 1 }, 0, true, 1, 100 },
      { "the index stops at 63", kSharedTSSICCK, { 0x7E, 0x7E, 0x7E, 0x7E }, 0, true, 0x7E, 100 - 63 * 2 } };
   for (UInt32 i = 0; i < sizeof(sCases) / sizeof(sCases[0]); i++) {
      // Given
      OpenBCM43 driver;
      SInt32 power = 0, tssi = 0;
      attachPower(driver);
      samples(driver, sCases[i].where, sCases[i].raw[0], sCases[i].raw[1], sCases[i].raw[2], sCases[i].raw[3]);
      driver.shared[kSharedHostFlagsLow / 2] = sCases[i].flags;
      // When
      bool valid = driver.estimatePower(sCases[i].where, &power, &tssi);
      // Then
      expect(sCases[i].name, valid == sCases[i].valid && (!valid || (tssi == sCases[i].tssi && power == sCases[i].power)));
   }
   for (int ofdm = 0; ofdm < 2; ofdm++) {
      UInt32 where = ofdm ? kSharedTSSIOFDM : kSharedTSSICCK;
      UInt8 strong = ofdm ? 54 : 22, weak = ofdm ? 26 : 58;
      // Given
      OpenBCM43 driver;
      attachPower(driver);
      samples(driver, where, weak, weak, weak, weak);
      // When
      driver.checkPower();
      // Then
      expect(ofdm ? "a weak OFDM estimate changes nothing" : "a weak CCK estimate changes nothing", driver.fTransmitReady && !driver.fTransmitBarred && driver.suspends == 0 &&
         driver.shared[where / 2] == 0x7F7F && driver.shared[where / 2 + 1] == 0x7F7F && (ofdm ? driver.fOFDMSamples : driver.fPowerSamples) == 1 &&
         (ofdm ? driver.fOFDMPower : driver.fLastPower) == -8);
      // When
      samples(driver, where, strong, strong, strong, strong);
      driver.checkPower();
      // Then
      expect(ofdm ? "a strong OFDM estimate stops the MAC at once" : "a strong CCK estimate stops the MAC at once",
         !driver.fTransmitReady && driver.fTransmitBarred && driver.suspends == 1);
   }
   // Given
   OpenBCM43 limit;
   attachPower(limit);
   limit.fPowerLimit = -8;
   samples(limit, kSharedTSSIOFDM, 26, 26, 26, 26);
   // When
   limit.checkPower();
   // Then
   expect("an estimate at the limit is allowed", limit.fTransmitReady);
   // When
   limit.fPowerLimit = -9;
   samples(limit, kSharedTSSIOFDM, 26, 26, 26, 26);
   limit.checkPower();
   // Then
   expect("an estimate above the limit is not", !limit.fTransmitReady);

   // Given
   OpenBCM43 driver;
   attachPower(driver);
   // When
   for (UInt32 i = 0; i < kOFDMSampleFrames; i++)
      receiveOFDM(driver, sSelf, true);
   // Then
   expect("OFDM frames without samples are counted", driver.fOFDMFrames == kOFDMSampleFrames && driver.fUnmeasured == kOFDMSampleFrames && driver.fTransmitReady);
   // When
   samples(driver, kSharedTSSIOFDM, 26, 26, 26, 26);
   for (UInt32 i = 0; i < kOFDMSampleFrames; i++)
      receiveOFDM(driver, sSelf, true);
   // Then
   expect("a sample is taken while receiving and clears the count", driver.fOFDMSamples == 1 && driver.fUnmeasured == 0 && driver.fTransmitReady);
   // When
   receiveOFDM(driver, sSelf, false);
   receiveOFDM(driver, sAP, true);
   // Then
   expect("CCK frames and other receivers' frames do not count", driver.fOFDMFrames == 2 * kOFDMSampleFrames && driver.fUnmeasured == 0);
   // When
   for (UInt32 i = 0; i < kMaxUnmeasured - 1; i++)
      receiveOFDM(driver, sSelf, true);
   // Then
   expect("31 unmeasured frames are allowed", driver.fTransmitReady);
   // When
   receiveOFDM(driver, sSelf, true);
   // Then
   expect("the 32nd unmeasured frame turns transmission off", !driver.fTransmitReady && driver.fTransmitBarred && driver.suspends == 1);
   // When
   receiveOFDM(driver, sSelf, true);
   // Then
   expect("nothing is counted or stopped twice", driver.suspends == 1 && driver.fUnmeasured == kMaxUnmeasured);

   // Given
   OpenBCM43 joined;
   AccessPoint ap;
   attach(joined);
   reach(joined, ap, kStationJoined, true);
   joined.fSPROM.idleTSSI = joined.fIdleTSSI = 62;
   joined.fPowerLimit = 40;
   for (int i = 0; i < 64; i++)
      joined.fPowerTable[i] = 100 - i * 2;
   samples(joined, kSharedTSSICCK, 0x7F, 0x7F, 0x7F, 0x7F);
   samples(joined, kSharedTSSIOFDM, 52, 52, 52, 52);
   UInt32 suspends = joined.suspends;
   // When
   for (UInt32 i = 0; i < kOFDMSampleFrames; i++)
      receiveOFDM(joined, sSelf, true);
   joined.stationStep();
   // Then
   expect("a strong answer ends the association for good", joined.fStation == kStationIdle && !joined.fHasPMK && !joined.stubTimer.armed && joined.suspends == suspends + 1);
}

static void testRates(void)
{
   // Given
   OpenBCM43 driver;
   attach(driver);
   driver.resetRates();
   // When
   for (int i = 0; i < 13; i++)
      driver.learnRate(true, 1);
   // Then
   expect("the rate goes up", driver.fRateStep == 2);
   // When
   for (int i = 0; i < 3; i++)
      driver.learnRate(false, 7);
   // Then
   expect("the rate goes down", driver.fRateStep == 1);
}

static void testNoise(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   UInt8 frame[600];
   UInt32 seed = 12345;
   attach(driver);
   reach(driver, ap, kStationJoined, true);
   // When
   for (int i = 0; i < 200000; i++) {
      UInt32 bytes = 24 + (seed >> 8) % 500;
      for (UInt32 j = 0; j < bytes; j++) {
         seed = seed * 1103515245 + 12345;
         frame[j] = seed >> 16;
      }
      static const UInt8 types[8] = { 0x80, 0x80, 0xB0, 0x10, 0x08, 0x08, 0x88, 0x40 };
      frame[0] = types[(seed >> 5) & 7];
      frame[1] = (frame[1] & 0x48) | 2;
      memcpy(frame + 4, sSelf, 6);
      memcpy(frame + 10, sAP, 6);
      UInt8 *copy = (UInt8 *)malloc(bytes);
      memcpy(copy, frame, bytes);
      driver.handleFrame(copy, bytes, -50);
      free(copy);
   }
   // Then
   expect("random frames change nothing", driver.fStation == kStationJoined && driver.fPairwiseInstalled && driver.stubInterface.packets == 0);
}

int main(void)
{
   cryptoInit();
   testHandshake();
   testRepeatedMessages();
   testGroupKeys();
   testBadMessages();
   testTransmit();
   testReceive();
   testReplays();
   testJoin();
   testJoinFailures();
   testRejoin();
   testWaiting();
   testMonitor();
   testCountry();
   testBadBeacons();
   testSignal();
   testPower();
   testRates();
   testNoise();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
