// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <stdlib.h>

unsigned gLogLines;
OSBoolean gTrue, gFalse;
int OSData::live, OSData::failAt;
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
   driver.fMicrocode = (OSData *)driver.stubFirmware;
   driver.fRunning = true;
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
      if (kind)
         sendMessage1(driver, ap, 1);
      else
         joinWith(driver, ap);
      ap.gtkIndex = 0;
      ap.gtk[0] ^= 1;
      UInt32 sent = driver.sentCount;
      // When
      if (kind)
         sendMessage3(driver, ap, 2);
      else
         sendGroupKey(driver, ap, 10, 0, true);
      // Then
      if (kind)
         expect("message 3 with a group key of index 0 is refused", !driver.fPairwiseInstalled && driver.fStation == kStationIdle &&
            lastFrame(driver)[0] == kManagementDeauthentication);
      else
         expect("a group key change to index 0 is refused", driver.fRekeys == 0 && driver.sentCount == sent && driver.fStation == kStationJoined);
      expect("and nothing is kept of it", !driver.fGroupValid[0]);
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

static void testForgedVersion(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   UInt8 eapol[1024], wrapped[512];
   setup(driver, ap);
   sendMessage1(driver, ap, 1);
   ap.replay = 2;
   UInt32 bytes = keyFrame(ap, eapol, 0x13CA, ap.aNonce, wrapped, keyData(ap, wrapped, sRSN, 20, true));
   // When
   eapol[0] = 2;
   driver.takeEAPOL(eapol, bytes, false);
   // Then
   expect("a frame with a wrong MIC does not set the version", driver.fEAPOLVersion == 1 && !driver.fPairwiseInstalled);
   // When
   ap.version = 2;
   sendMessage3(driver, ap, 3);
   // Then
   expect("one with the right MIC does", driver.fEAPOLVersion == 2 && driver.fStation == kStationJoined && lastFrame(driver)[32] == 2);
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
   driver.fOutputStalled = false;
   driver.fTransmitOutstanding = kTransmitOutstanding - kTransmitReserved;
   status = driver.outputPacket(&packet, 0);
   // Then
   expect("so does data two frames below as many as the chip keeps reports for", status == kIOReturnOutputStall && driver.fOutputStalled);
   // When
   driver.fTransmitOutstanding = 0;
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

static void testTransmitReserve(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWith(driver, ap);
   ap.gtkIndex = 2;
   driver.fTransmitOutstanding = kTransmitOutstanding - kTransmitReserved;
   UInt32 sent = driver.sentCount;
   // When
   sendGroupKey(driver, ap, 10, 0, true);
   driver.fTransmitOutstanding++;
   sendGroupKey(driver, ap, 11, 0, true);
   // Then
   expect("the driver's own frames take the two places data leaves", driver.fRekeys == 2 && driver.sentCount == sent + 2);
   // When
   driver.fTransmitOutstanding++;
   sendGroupKey(driver, ap, 12, 0, true);
   // Then
   expect("but none beyond what the chip keeps reports for", driver.fTransmitOutstanding == kTransmitOutstanding && driver.sentCount == sent + 2);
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

static void testFragments(void)
{
   for (int protect = 0; protect < 2; protect++) {
      for (int kind = 0; kind < 4; kind++) {
         // Given
         Receiver r;
         UInt32 bytes;
         if (protect)
            bytes = r.make(101, 0, r.ap.ptk + 32, sSelf, sAP);
         else {
            r.driver.fPairwiseInstalled = false;
            r.make(101, 0, r.ap.ptk + 32, sSelf, sAP);
            r.frame[1] &= ~kFrameProtected;
            memcpy(r.frame + 24, "\xaa\xaa\x03\0\0\0\x88\x8e", 8);
            bytes = 24 + keyFrame(r.ap, r.frame + 32, 0x008A, r.ap.aNonce, 0, 0, 0, false) + 8;
         }
         UInt32 messages = r.driver.fMessages;
         // When
         r.frame[1] |= kind == 1 || kind == 3 ? 0x04 : 0;
         r.frame[22] = kind >= 2 ? 1 + kind : 0;
         r.driver.takeData(r.frame, bytes);
         // Then
         static const char *names[4] = { "a whole frame is taken", "a first fragment is dropped", "a last fragment is dropped", "a middle fragment is dropped" };
         bool taken = protect ? r.packets() == 1 && r.driver.fReceivePN == 101 : r.driver.fMessages == messages + 1;
         expect(names[kind], taken == (kind == 0) && r.driver.fFragments == (kind == 0 ? 0u : 1u) && r.driver.fDecryptErrors == 0);
      }
   }
   for (UInt32 number = 1; number < 16; number++) {
      // Given
      Receiver r;
      UInt32 bytes = r.make(101, 0, r.ap.ptk + 32, sSelf, sAP);
      // When
      r.frame[22] = number;
      r.driver.takeData(r.frame, bytes);
      // Then
      expect("every fragment number but 0 is dropped", r.packets() == 0 && r.driver.fFragments == 1);
   }
   // Given
   Receiver r;
   UInt32 bytes = r.make(101, 0, r.ap.ptk + 32, sSelf, sAP);
   // When
   r.frame[22] = 0xF0;
   r.frame[23] = 0xFF;
   r.driver.takeData(r.frame, bytes);
   // Then
   expect("a sequence number alone is no fragment", r.packets() == 1 && r.driver.fFragments == 0);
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

static UInt32 beaconFrame(UInt8 *frame, const UInt8 *bssid, const char *name, UInt8 channel, const UInt8 *country, UInt32 countryBytes, bool rsn = true, const UInt8 *elements = 0, UInt32 elementBytes = 0)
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
   if (elements) {
      memcpy(frame + offset, elements, elementBytes);
      offset += elementBytes;
   }
   return offset;
}

static void hear(OpenBCM43 &driver, const char *name, UInt8 channel, SInt32 signal, const UInt8 *country = 0, UInt32 countryBytes = 0, UInt8 last = 0x55, bool rsn = true,
   const UInt8 *elements = 0, UInt32 elementBytes = 0)
{
   UInt8 frame[512], bssid[6];

   memcpy(bssid, sAP, 6);
   bssid[5] = last;
   driver.handleFrame(frame, beaconFrame(frame, bssid, name, channel, country, countryBytes, rsn, elements, elementBytes), signal);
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

static void reach(OpenBCM43 &driver, AccessPoint &ap, UInt32 station, bool start, const UInt8 *elements = 0, UInt32 elementBytes = 0)
{
   if (start)
      driver.join((const UInt8 *)"net", 3, ap.pmk, false);
   hear(driver, "net", 2, -60, 0, 0, 0x55, true, elements, elementBytes);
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
   expect("a scan's command is refused while joined", driver.join((const UInt8 *)"net", 3, ap.pmk, false) == kIOReturnBusy);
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
   expect("a join without a key is refused", driver.join((const UInt8 *)"net", 3, 0, false) == kIOReturnBadArgument && driver.fStation == kStationIdle);
   expect("an empty name is refused", driver.join((const UInt8 *)"", 0, ap.pmk, false) == kIOReturnBadArgument);
   driver.fEnabled = false;
   expect("an interface that is down is refused", driver.join((const UInt8 *)"net", 3, ap.pmk, false) == kIOReturnNotReady);
}

static void testCrowd(void)
{
   for (int kind = 0; kind < 2; kind++) {
      // Given
      OpenBCM43 driver;
      AccessPoint ap;
      attach(driver);
      if (kind == 0)
         driver.join((const UInt8 *)"net", 3, ap.pmk, false);
      else
         driver.startScan();
      // When
      for (int i = 0; i < 100; i++)
         hear(driver, "other", 1, -30, 0, 0, 100 + i);
      hear(driver, "ne", 1, -30, 0, 0, 1);
      hear(driver, "nets", 1, -30, 0, 0, 2);
      hear(driver, "nat", 1, -30, 0, 0, 3);
      hear(driver, "net", 2, -60);
      // Then
      if (kind == 0)
         expect("a join records only its network", driver.fNetworks == 1 && driver.fBeacons == 104 && driver.fRecorded[0].used && !driver.fRecorded[1].used);
      else
         expect("a scan records what fits", driver.fNetworks == kRecordedBeacons);
      // When
      finishScan(driver);
      // Then
      expect("a network behind 100 others is joined", (driver.fStation == kStationAuthenticating) == (kind == 0));
   }
}

struct Files {
   OSData data[3];
   OSDictionary files, command;

   Files(void) {
      static const UInt8 sMicrocode[16] = { 'u', 5, 1, 0, 0, 0, 0, 8, 1, 2, 3, 4, 5, 6, 7, 8 };
      static const UInt8 sValues[18] = { 'i', 5, 1, 0, 0, 0, 0, 2, 0x01, 0x20, 0xAB, 0xCD, 0x81, 0x24, 0x01, 0x02, 0x03, 0x04 };
      static const UInt8 sBandValues[8] = { 'i', 5, 1, 0, 0, 0, 0, 0 };
      data[0].set(sMicrocode, 16);
      data[1].set(sValues, 18);
      data[2].set(sBandValues, 8);
   }
   OSDictionary *request(void) {
      static const char *names[3] = { "ucode5", "b0g0initvals5", "b0g0bsinitvals5" };
      files = OSDictionary();
      for (int i = 0; i < 3; i++)
         files.set(names[i], &data[i]);
      command = OSDictionary();
      command.set("Firmware", &files);
      return &command;
   }
};

static void testFirmware(void)
{
   // Given
   OpenBCM43 driver;
   Files files;
   attach(driver);
   driver.fMicrocode = 0;
   // When
   IOReturn status = driver.takeProperties(files.request());
   // Then
   expect("firmware is kept and the chip starts", status == kIOReturnSuccess && driver.fMicrocode && driver.fValues && driver.fBandValues &&
      driver.firmwareLoaded && driver.fWirelessOn && OSData::live == 3);
   expect("a check of the values writes nothing", driver.writes16 == 0 && driver.writes32 == 0);
   expect("a walk writes them", driver.walkInitialValues(driver.fValues, true) && driver.writes16 == 1 && driver.writes32 == 1 &&
      driver.lastRegister == 0x124 && driver.lastValue == 0x01020304);
   // When
   status = driver.takeProperties(files.request());
   // Then
   expect("firmware is not replaced while the chip is on", status == kIOReturnBusy && OSData::live == 3 && driver.fWirelessOn);
   // When
   driver.tearDown();
   files.data[0].bytes[8] = 99;
   OSData *old = driver.fMicrocode;
   status = driver.takeProperties(files.request());
   // Then
   expect("it is replaced while the chip is off", status == kIOReturnSuccess && OSData::live == 3 && driver.fMicrocode->bytes[8] == 99 && old);
   // When
   driver.tearDown();
   driver.powerFails = true;
   status = driver.takeProperties(files.request());
   // Then
   expect("a chip that does not start is reported, and takes other firmware", status == kIOReturnIOError && !driver.fWirelessOn && OSData::live == 3);
   driver.powerFails = false;
   expect("another upload then starts it", driver.takeProperties(files.request()) == kIOReturnSuccess && driver.fWirelessOn);
   // When
   driver.tearDown();
   driver.fEnabled = false;
   status = driver.takeProperties(files.request());
   // Then
   expect("an interface that is down keeps it for later", status == kIOReturnSuccess && !driver.fWirelessOn);
   for (int i = 1; i <= 3; i++) {
      // When
      OSData::failAt = i;
      status = driver.takeProperties(files.request());
      OSData::failAt = 0;
      // Then
      expect("without memory nothing is kept", status == kIOReturnNoMemory && OSData::live == 0 && !driver.fMicrocode && !driver.fValues &&
         !driver.fBandValues && !driver.firmwareLoaded);
      expect("and an upload after it is taken", driver.takeProperties(files.request()) == kIOReturnSuccess && OSData::live == 3 && driver.firmwareLoaded);
   }
   // When
   driver.releaseFirmware();
   driver.releaseFirmware();
   // Then
   expect("release is complete and may be repeated", OSData::live == 0 && !driver.fMicrocode && !driver.fValues && !driver.fBandValues);
}

static void testBadFirmware(void)
{
   for (UInt32 bytes = 0; bytes < 18; bytes++) {
      // Given
      OpenBCM43 driver;
      Files files;
      // When
      files.data[1].cut(bytes);
      // Then
      expect("a list that is cut is not read past its end", !driver.walkInitialValues(&files.data[1], true));
   }
   for (int kind = 0; kind < 21; kind++) {
      // Given
      OpenBCM43 driver;
      Files files;
      attach(driver);
      driver.fMicrocode = 0;
      UInt8 *code = files.data[0].bytes, *values = files.data[1].bytes;
      OSDictionary *request = files.request();
      // When
      switch (kind) {
         case 0: files.data[0].cut(0); break;
         case 1: code[7] = 0; files.data[0].cut(8); break;
         case 2: files.data[0].cut(12); break;
         case 3: files.data[0].cut(15); break;
         case 4: code[0] = 'i'; break;
         case 5: code[7] = 12; break;
         case 6: code[7] = 6; files.data[0].cut(14); break;
         case 7: files.data[1].cut(0); break;
         case 8: files.data[1].cut(7); break;
         case 9: files.data[1].cut(9); break;
         case 10: files.data[1].cut(17); break;
         case 11: values[0] = 'u'; break;
         case 12: values[7] = 1; break;
         case 13: values[7] = 3; break;
         case 14: values[4] = 0xFF; break;
         case 15: values[8] = 0x10; break;
         case 16: files.data[2].cut(4); break;
         case 17: files.data[1].cut(13); break;
         case 18: files.data[1].cut(12); break;
         case 19: code[7] = 0; files.data[0].cut(4); break;
         default: files.files.used = 2; break;
      }
      IOReturn status = driver.takeProperties(request);
      // Then
      char name[64];
      snprintf(name, sizeof(name), "bad firmware %d is refused", kind);
      expect(name, status == kIOReturnBadArgument && !driver.fMicrocode && !driver.firmwareLoaded && OSData::live == 0 && driver.powerUps == 0);
   }
   // Given
   OpenBCM43 driver;
   Files files;
   attach(driver);
   driver.fMicrocode = 0;
   driver.fEnabled = false;
   driver.takeProperties(files.request());
   // When
   OSDictionary *request = files.request();
   files.data[0].cut(12);
   // Then
   expect("bad firmware does not displace good firmware", driver.takeProperties(request) == kIOReturnBadArgument && driver.fMicrocode && OSData::live == 3);
   driver.releaseFirmware();
}

static void testCommands(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   OSData name("net", 3), key(ap.pmk, 32), shortKey(ap.pmk, 31), longKey("0123456789012345678901234567890123", 33);
   attach(driver);
   // When, Then
   OSDictionary none, wrong, early, late, join, keep, burst, leave;
   expect("a join without a key is refused", driver.takeProperties(&none.set("Join", &name)) == kIOReturnBadArgument);
   expect("a key that is no data is refused", driver.takeProperties(&wrong.set("Join", &name).set("Key", &gTrue)) == kIOReturnBadArgument);
   expect("a short key is refused", driver.takeProperties(&early.set("Join", &name).set("Key", &shortKey)) == kIOReturnBadArgument);
   expect("a long key is refused", driver.takeProperties(&late.set("Join", &name).set("Key", &longKey)) == kIOReturnBadArgument);
   expect("nothing is transmitted or started by them", driver.sentCount == 0 && driver.powerUps == 0 && driver.fStation == kStationIdle);
   expect("an unknown command is refused", driver.takeProperties(&burst.set("Burst", &gTrue)) == kIOReturnBadArgument && driver.powerUps == 0);
   expect("a join with its key starts", driver.takeProperties(&join.set("Join", &name).set("Key", &key)) == kIOReturnSuccess &&
      driver.fStation == kStationScanning && driver.fHasPMK && !driver.fKeep && !memcmp(driver.fPMK, ap.pmk, 32));
   leave.set("Leave", &gTrue);
   expect("a leave ends it", driver.takeProperties(&leave) == kIOReturnSuccess && driver.fStation == kStationIdle && !driver.fHasPMK);
   expect("a join that is kept", driver.takeProperties(&keep.set("Join", &name).set("Key", &key).set("Keep", &gTrue)) == kIOReturnSuccess && driver.fKeep);

   // Given
   OpenBCM43 stopped;
   Files files;
   OSDictionary scan;
   attach(stopped);
   reach(stopped, ap, kStationJoined, true);
   answer(stopped, kManagementDeauthentication, 6, 0, 0);
   expect("waiting before the driver stops", stopped.fStation == kStationWaiting);
   // When
   stopped.fRunning = false;
   stopped.fStationTimer = stopped.fScanTimer = 0;
   // Then
   scan.set("Scan", &gTrue);
   expect("a driver that has stopped refuses every command", stopped.takeProperties(&leave) == kIOReturnNotReady && stopped.takeProperties(&join) == kIOReturnNotReady &&
      stopped.takeProperties(&scan) == kIOReturnNotReady && stopped.takeProperties(files.request()) == kIOReturnNotReady);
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

static void testReportLoss(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   reach(driver, ap, kStationJoined, true);
   driver.fTransmitOutstanding = 3;
   // When
   for (int i = 0; i < 30; i++) {
      hear(driver, "net", 2, -50);
      driver.fTransmitReports++;
      driver.stationStep();
   }
   // Then
   expect("frames out with reports coming in keep it joined", driver.fStation == kStationJoined && driver.fTransmitStalls == 0);
   // When
   driver.fTransmitOutstanding = 0;
   for (int i = 0; i < 30; i++) {
      hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("so does no report with no frame out", driver.fStation == kStationJoined && driver.fTransmitStalls == 0);
   // When
   driver.fTransmitOutstanding = 1;
   for (UInt32 i = 0; i < kReportLossSeconds - 1; i++) {
      hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("four seconds without a report for a frame out are allowed", driver.fStation == kStationJoined && driver.fTransmitStalls == 0);
   // When
   hear(driver, "net", 2, -50);
   driver.stationStep();
   // Then
   expect("the fifth ends the association, counted as a stall, and keeps the key", driver.fStation == kStationWaiting && driver.fTransmitStalls == 1 &&
      driver.fLosses == 1 && !driver.fWirelessOn && driver.fHasPMK && !driver.linkActive);
   expect("it waits two seconds", driver.stubTimer.armed && driver.stubTimer.timeout == 2000);
   // When
   driver.stationStep();
   for (int i = 0; i < 32; i++)
      ap.aNonce[i] += 3;
   reach(driver, ap, kStationJoined, false);
   // Then
   expect("it joins again with no frame out", driver.fStation == kStationJoined && driver.fJoins == 2 && driver.fTransmitOutstanding == 0);
   // When
   for (UInt32 i = 0; i < kReportLossSeconds; i++) {
      hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("and stays joined", driver.fStation == kStationJoined && driver.fTransmitStalls == 1);
}

static void testMonitor(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   reach(driver, ap, kStationJoined, true);
   driver.resetPower();
   driver.fPowerLimit = 40;
   driver.fPowerTable[driver.fSPROM.idleTSSI > 63 ? 63 : driver.fSPROM.idleTSSI] = -20;
   driver.fStepSamplesCCK = 4;
   driver.fLastPower = 10;
   UInt32 attenuations = driver.attenuations;
   // When
   for (int i = 0; i < 60; i++) {
      if (i % kBeaconLossSeconds == 0)
         hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("a few beacons keep it joined", driver.fStation == kStationJoined && driver.published > 50);
   expect("and the power its step once 4 readings are in", driver.fPowerStep == 70 && driver.attenuations == attenuations + 1);
   expect("the signal follows the beacons", driver.fSignal / 16 > -60 && driver.fSignal / 16 < -49);
   // When
   UInt32 beacons = driver.fTargetBeacons;
   hear(driver, "net", 2, -20, 0, 0, 0x99);
   // Then
   expect("another access point's beacons do not count", driver.fTargetBeacons == beacons);
   // When
   driver.fTransmitErrors = 5;
   driver.fStrayInterrupts = 900;
   for (UInt32 i = 0; i < kTransmitErrorSeconds; i++) {
      hear(driver, "net", 2, -50);
      driver.stationStep();
   }
   // Then
   expect("old transmit errors and stray interrupts are forgotten", driver.fTransmitErrors == 0 && driver.fStrayInterrupts == 0);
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
      first[6] = { 'X', 'X', ' ', 1, 1, 20 }, odd[9] = { 'X', 'X', ' ', 201, 1, 1, 1, 11, 30 },
      lowLast[9] = { 'X', 'X', ' ', 1, 4, 7, 2, 4, 3 }, lowFirst[9] = { 'X', 'X', ' ', 1, 4, 3, 2, 4, 7 }, zero[6] = { 'X', 'X', ' ', 1, 13, 0 },
      negative[6] = { 'X', 'X', ' ', 1, 13, 0xFD }, negativeFirst[9] = { 'X', 'X', ' ', 1, 4, 0xFD, 2, 4, 20 },
      negativeLast[9] = { 'X', 'X', ' ', 1, 4, 20, 2, 4, 0x80 }, negativeOther[9] = { 'X', 'X', ' ', 1, 4, 20, 9, 4, 0xFD };
   static const struct { const char *name; const UInt8 *element; UInt32 bytes; bool joins; SInt32 limit; } sCases[] = {
      { "no country element", 0, 0, true, 40 }, { "a country with 20 dBm", europe, 6, true, 40 }, { "a country with 5 dBm", low, 6, true, 20 },
      { "a country without the channel", upper, 6, false, 0 }, { "a country with several ranges", split, 12, true, 28 },
      { "a country with an extension triplet", odd, 9, true, 40 }, { "an element that is cut", europe, 5, true, 40 },
      { "a range that ends before the channel", first, 6, false, 0 }, { "the lowest of two ranges, last", lowLast, 9, true, 12 },
      { "the lowest of two ranges, first", lowFirst, 9, true, 12 }, { "a limit of 0 dBm", zero, 6, true, 0 },
      { "a negative limit", negative, 6, false, 0 }, { "a negative limit first", negativeFirst, 9, false, 0 },
      { "a negative limit last", negativeLast, 9, false, 0 }, { "a negative limit of another channel", negativeOther, 9, true, 40 } };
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
   driver.countReceived(buffer, frame);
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
         !driver.fTransmitReady && driver.fTransmitBarred && driver.suspends == 1 && driver.halts == 0 && driver.fSwitchOff);
   }
   // Given
   OpenBCM43 deaf;
   attachPower(deaf);
   deaf.suspendFails = true;
   // When
   samples(deaf, kSharedTSSICCK, 22, 22, 22, 22);
   deaf.checkPower();
   // Then
   expect("a MAC that does not suspend has its microcode halted", !deaf.fTransmitReady && deaf.suspends == 1 && deaf.halts == 1 && deaf.fSwitchOff);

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
   for (UInt32 i = 0; i < kSampleFrames; i++)
      receiveOFDM(driver, sSelf, true);
   // Then
   expect("OFDM frames without samples are counted", driver.fOFDMFrames == kSampleFrames && driver.fUnmeasuredOFDM == kSampleFrames && driver.fTransmitReady);
   // When
   samples(driver, kSharedTSSIOFDM, 26, 26, 26, 26);
   for (UInt32 i = 0; i < kSampleFrames; i++)
      receiveOFDM(driver, sSelf, true);
   // Then
   expect("a sample is taken while receiving and clears the count", driver.fOFDMSamples == 1 && driver.fUnmeasuredOFDM == 0 && driver.fTransmitReady);
   // When
   receiveOFDM(driver, sSelf, false);
   receiveOFDM(driver, sAP, true);
   // Then
   receiveOFDM(driver, sAP, false);
   expect("a CCK frame counts apart, and other receivers' frames do not", driver.fOFDMFrames == 2 * kSampleFrames && driver.fUnmeasuredOFDM == 0 && driver.fUnmeasuredCCK == 1);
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
   expect("nothing is counted or stopped twice", driver.suspends == 1 && driver.fUnmeasuredOFDM == kMaxUnmeasured);

   for (int kind = 0; kind < 3; kind++) {
      // Given
      OpenBCM43 cck;
      attachPower(cck);
      samples(cck, kSharedTSSIOFDM, 26, 26, 26, 26);
      // When
      for (UInt32 i = 0; i < kMaxUnmeasured - 1; i++) {
         if (kind == 0 || (kind == 2 && i % 2))
            cck.countSent(false);
         else
            receiveOFDM(cck, sSelf, false);
      }
      // Then
      expect("31 CCK frames without an estimate are allowed", cck.fTransmitReady && cck.fUnmeasuredCCK == kMaxUnmeasured - 1);
      // When
      OpenBCM43 again = cck;
      again.fStationTimer = &again.stubTimer;
      samples(again, kSharedTSSICCK, 58, 58, 58, 58);
      again.countSent(false);
      // Then
      expect("an estimate starts the count again", again.fTransmitReady && again.fUnmeasuredCCK == 0 && again.fPowerSamples == 1);
      // When
      if (kind)
         receiveOFDM(cck, sSelf, false);
      else
         cck.countSent(false);
      // Then
      static const char *names[3] = { "the 32nd sent frame turns transmission off", "the 32nd received frame turns it off", "both kinds count together" };
      expect(names[kind], !cck.fTransmitReady && cck.fTransmitBarred && cck.suspends == 1 && cck.fSwitchOff);
      // When
      cck.countSent(false);
      receiveOFDM(cck, sSelf, false);
      // Then
      expect("nothing is counted after it", cck.suspends == 1 && cck.fUnmeasuredCCK == kMaxUnmeasured);
   }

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
   for (UInt32 i = 0; i < kSampleFrames; i++)
      receiveOFDM(joined, sSelf, true);
   joined.stationStep();
   // Then
   expect("a strong answer ends the association for good", joined.fStation == kStationIdle && !joined.fHasPMK && !joined.stubTimer.armed && joined.suspends == suspends + 1);
}

static const UInt32 sTimeOnAir[kRateSteps][4] = { { 670, 220, 75, 67 }, { 740, 200, 175, 73 }, { 830, 610, 440, 280 }, { 880, 750, 565, 560 } };
static const UInt32 sWeakSignal[kRateSteps][4] = { { 950, 950, 940, 930 }, { 900, 880, 860, 850 }, { 100, 60, 30, 20 }, { 0, 0, 0, 0 } };
static const UInt32 sGoodLink[kRateSteps][4] = { { 970, 960, 950, 950 }, { 970, 960, 950, 950 }, { 960, 950, 940, 930 }, { 950, 940, 930, 920 } };
static const UInt32 sInterference[kRateSteps][4] = { { 20, 20, 20, 20 }, { 30, 30, 30, 30 }, { 60, 60, 60, 60 }, { 120, 120, 120, 120 } };
static const UInt32 sSlowOnly[kRateSteps][4] = { { 930, 930, 930, 930 }, { 850, 850, 850, 850 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sDark[kRateSteps][4] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sLargeFrames[kRateSteps][4] = { { 67, 67, 67, 67 }, { 73, 73, 73, 73 }, { 280, 280, 280, 280 }, { 560, 560, 560, 560 } };
static const UInt32 sSlowestOnly[kRateSteps][4] = { { 200, 200, 200, 200 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sEdgeOfRange[kRateSteps][4] = { { 100, 100, 100, 100 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sNearEdge[kRateSteps][4] = { { 950, 950, 950, 950 }, { 950, 950, 950, 950 }, { 950, 950, 950, 950 }, { 350, 350, 350, 350 } };
static const UInt32 sFairSignal[kRateSteps][4] = { { 950, 950, 950, 950 }, { 950, 950, 950, 950 }, { 900, 900, 900, 900 }, { 250, 250, 250, 250 } };

static const UInt8 sGRates[] = { 1, 8, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24, 42, 1, 0x00, 50, 4, 0x30, 0x48, 0x60, 0x6C };
static const UInt8 sGProtected[] = { 1, 8, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24, 42, 1, 0x02, 50, 4, 0x30, 0x48, 0x60, 0x6C };
static const UInt8 sSomeOFDM[] = { 1, 6, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 50, 1, 0x6C };
static const UInt8 sSlowOFDM[] = { 1, 6, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12 };
static const UInt8 sGOnly[] = { 1, 8, 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
static const UInt32 sGTimeOnAir[kRateSteps][4] = { { 670, 220, 75, 67 }, { 740, 200, 175, 73 }, { 830, 610, 440, 280 }, { 880, 750, 565, 560 },
   { 900, 820, 700, 600 }, { 910, 850, 760, 700 }, { 920, 870, 800, 760 }, { 930, 890, 840, 820 }, { 935, 900, 860, 850 }, { 940, 905, 870, 860 } };
static const UInt32 sGWeakTop[kRateSteps][4] = { { 950, 950, 950, 950 }, { 950, 950, 950, 950 }, { 940, 940, 930, 930 }, { 930, 920, 910, 900 },
   { 930, 920, 910, 900 }, { 920, 910, 900, 890 }, { 910, 900, 880, 870 }, { 880, 860, 830, 800 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sMeasuredOFDM[kRateSteps][4] = { { 670, 220, 75, 67 }, { 740, 200, 175, 73 }, { 830, 610, 440, 280 }, { 756, 735, 669, 590 },
   { 765, 752, 694, 664 }, { 781, 683, 621, 695 }, { 729, 676, 573, 521 }, { 611, 378, 365, 281 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
static const UInt32 sGUnheard[kRateSteps][4] = { { 950, 950, 950, 950 }, { 950, 950, 950, 950 }, { 940, 940, 930, 930 }, { 930, 920, 910, 900 } };

struct RateRun {
   UInt32 frames[kRateSteps], delivered;
};

static UInt32 sizeClass(UInt32 bytes)
{
   return bytes <= 200 ? 0 : bytes <= 700 ? 1 : bytes <= 1300 ? 2 : 3;
}

static UInt32 nextChance(UInt32 *seed)
{
   *seed = *seed * 1103515245 + 12345;
   return (*seed >> 16) % 1000;
}

struct RateReport {
   UInt32 step, fallback, tries;
   bool acked;
};

static RateRun sendOver(OpenBCM43 &driver, const UInt32 (*chance)[4], UInt32 packets, UInt32 *seed, bool learn = true, UInt32 delay = 0)
{
   static const UInt32 sLengths[4] = { 1500, 80, 1500, 628 };
   RateRun run;
   RateReport pending[kTransmitFrames];
   UInt32 head = 0, waiting = 0;
   mbuf_stub packet;

   memset(&run, 0, sizeof(run));
   memset(&packet, 0, sizeof(packet));
   memcpy(packet.bytes, sAP, 6);
   memcpy(packet.bytes + 6, sSelf, 6);
   packet.bytes[12] = 0x08;
   for (UInt32 i = 0; i < packets || waiting; i++) {
      if (i < packets) {
         packet.length = 14 + sLengths[i % 4];
         if (driver.outputPacket(&packet, 0) != kIOReturnOutputSuccess)
            continue;
         RateReport &report = pending[(head + waiting++) % kTransmitFrames];
         UInt32 size = sizeClass(driver.sentBytes[(driver.sentCount - 1) % 16]);
         report.step = driver.lastStep;
         report.fallback = driver.lastFallback;
         report.tries = 0;
         report.acked = false;
         while (!report.acked && report.tries < 7) {
            report.tries++;
            UInt32 at = report.tries > kFallbackAfterTries && report.fallback < kRateSteps ? report.fallback : report.step;
            report.acked = nextChance(seed) < chance[at][size];
         }
         run.frames[report.step]++;
         run.delivered += report.acked;
      }
      while (waiting > (i < packets ? delay : 0)) {
         RateReport &report = pending[head];
         head = (head + 1) % kTransmitFrames;
         waiting--;
         if (learn)
            driver.learnReport(report.step, report.fallback, report.acked, report.tries);
      }
   }
   return run;
}

static void joinAfresh(OpenBCM43 &driver, AccessPoint &ap)
{
   attach(driver);
   reach(driver, ap, kStationJoined, true);
}

static void age(OpenBCM43 &driver, UInt32 frames)
{
   for (UInt32 i = 0; i < frames; i++)
      driver.chooseRateStep();
}

static void testRateStart(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   // When
   joinAfresh(driver, ap);
   // Then
   expect("a join starts at 11 Mbit/s", driver.fRateStep == 3);
}

static void testRateTimeOnAir(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 7;
   // When
   RateRun run = sendOver(driver, sTimeOnAir, 4000, &seed);
   // Then
   expect("where loss grows with time on air, it settles at 11 Mbit/s", driver.fRateStep == 3);
   expect("and sends almost every frame at it", run.frames[3] >= 3800);
   expect("and loses almost no packet", run.delivered >= 3960);
}

static void testRateWeakSignal(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 11;
   // When
   RateRun run = sendOver(driver, sWeakSignal, 4000, &seed);
   // Then
   expect("where only slow rates get through, it settles at 2 Mbit/s", driver.fRateStep == 1);
   expect("and sends at most one frame in eight at 5.5 or 11 Mbit/s", run.frames[2] + run.frames[3] <= 500);
   expect("and loses almost no packet", run.delivered >= 3900);
}

static void testRateFollowsTheChannel(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 13;
   sendOver(driver, sTimeOnAir, 2000, &seed);
   // When
   sendOver(driver, sWeakSignal, 2000, &seed);
   // Then
   expect("it moves down when the signal weakens", driver.fRateStep == 1);
   // When
   sendOver(driver, sTimeOnAir, 3000, &seed);
   // Then
   expect("and up again when it comes back", driver.fRateStep == 3);
}

static void testRateClimbsBack(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 19;
   sendOver(driver, sWeakSignal, 8000, &seed);
   // When
   RateRun run = sendOver(driver, sGoodLink, 3000, &seed);
   // Then
   expect("after a weak spell, a good link brings it back to 11 Mbit/s", driver.fRateStep == 3);
   expect("trying faster steps costs almost no packet", run.delivered >= 2990);
}

static void testRateMeasuresTheSlowerStep(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 41;
   // When
   RateRun run = sendOver(driver, sNearEdge, 5000, &seed);
   // Then
   expect("where 5.5 Mbit/s does better than 11 Mbit/s at a third of its tries, a fresh join measures it and settles there", driver.fRateStep == 2 && run.frames[2] >= 4400);
   expect("and loses at most 1 % of 5,000 packets", run.delivered >= 4950);
}

static void testRateLeavesInterference(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 23;
   sendOver(driver, sInterference, 3000, &seed);
   // When
   RateRun first = sendOver(driver, sFairSignal, 400, &seed);
   // Then
   expect("after a spell of interference, a link that needs 5.5 Mbit/s gets it within 400 frames", driver.fRateStep == 2);
   // When
   RateRun rest = sendOver(driver, sFairSignal, 4600, &seed);
   // Then
   expect("and loses at most 1 % of 5,000 packets", first.delivered + rest.delivered >= 4950);
}

static void testRateWalksDown(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 37;
   sendOver(driver, sInterference, 3000, &seed);
   // When
   sendOver(driver, sSlowOnly, 300, &seed);
   // Then
   expect("when 5.5 and 11 Mbit/s get nothing through, it goes below them within 300 frames", driver.fRateStep <= 1);
   // When
   RateRun rest = sendOver(driver, sSlowOnly, 4700, &seed);
   // Then
   expect("and settles at 2 Mbit/s", driver.fRateStep == 1 && rest.frames[1] >= 4600 && rest.delivered >= 4650);
}

static void testRateClimbsAfterBlackout(void)
{
   // Given
   OpenBCM43 driver, held;
   AccessPoint ap;
   joinAfresh(driver, ap);
   joinAfresh(held, ap);
   UInt32 seed = 43, heldSeed = 47;
   sendOver(driver, sDark, 300, &seed);
   // Then
   expect("300 frames that get nothing through take it down to 1 Mbit/s", driver.fRateStep == 0);
   // When
   RateRun first = sendOver(driver, sLargeFrames, 150, &seed);
   // Then
   expect("on the measured link with large frames only, 11 Mbit/s is in use again within 150 frames", driver.fRateStep == 3);
   // When
   RateRun rest = sendOver(driver, sLargeFrames, 4850, &seed);
   RateRun fixed = sendOver(held, sLargeFrames, 5000, &heldSeed, false);
   // Then
   expect("and it loses at most 100 packets more than a driver held at 11 Mbit/s", 5000 - first.delivered - rest.delivered <= 5000 - fixed.delivered + 100);
}

static void testRateClimbsAfterBlackoutOnSettledLink(void)
{
   // Given
   OpenBCM43 driver, held;
   AccessPoint ap;
   joinAfresh(driver, ap);
   joinAfresh(held, ap);
   UInt32 seed = 67, heldSeed = 71;
   sendOver(driver, sLargeFrames, 500, &seed);
   sendOver(driver, sDark, 300, &seed);
   // Then
   expect("on a link settled for 500 frames, the same blackout takes it down to 1 Mbit/s", driver.fRateStep == 0);
   // When
   RateRun first = sendOver(driver, sLargeFrames, 500, &seed);
   // Then
   expect("once the link is back, 11 Mbit/s is in use again within 500 frames", driver.fRateStep == 3);
   // When
   RateRun rest = sendOver(driver, sLargeFrames, 4500, &seed);
   RateRun fixed = sendOver(held, sLargeFrames, 5000, &heldSeed, false);
   // Then
   expect("and it loses at most 100 packets more than a driver held at 11 Mbit/s", 5000 - first.delivered - rest.delivered <= 5000 - fixed.delivered + 100);
}

static void testRateBlackoutThenWeakSignal(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 53;
   sendOver(driver, sDark, 300, &seed);
   // When
   RateRun run = sendOver(driver, sWeakSignal, 5000, &seed);
   // Then
   expect("after the same blackout, where only slow rates get through, it settles at 2 Mbit/s", driver.fRateStep == 1);
   expect("and loses at most 1 % of 5,000 packets", run.delivered >= 4950);
}

static void testRateProbesCostLittle(void)
{
   // Given
   OpenBCM43 slowest, edge;
   AccessPoint ap;
   joinAfresh(slowest, ap);
   joinAfresh(edge, ap);
   UInt32 seed = 59, edgeSeed = 61;
   sendOver(slowest, sDark, 300, &seed);
   sendOver(edge, sDark, 300, &edgeSeed);
   // When
   RateRun run = sendOver(slowest, sSlowestOnly, 5000, &seed);
   RateRun edgeRun = sendOver(edge, sEdgeOfRange, 5000, &edgeSeed);
   // Then
   expect("where only 1 Mbit/s gets through, at a fifth of its tries, it loses at most 1,200 of 5,000 packets, about 1,050 at 1 Mbit/s alone", slowest.fRateStep == 0 && 5000 - run.delivered <= 1200);
   expect("at a tenth of its tries, where it measures the faster steps on one frame in eight, at most 2,850, about 2,400 at 1 Mbit/s alone", edge.fRateStep == 0 && 5000 - edgeRun.delivered <= 2850);
}

static UInt32 countProbes(OpenBCM43 &driver, UInt32 frames, UInt32 *target)
{
   UInt32 probes = 0;
   for (UInt32 i = 0; i < frames; i++) {
      UInt32 step = driver.chooseRateStep();
      if (step != driver.fRateStep) {
         probes++;
         *target = step;
      }
   }
   return probes;
}

static void testRateProbesFasterSteps(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   age(driver, 200);
   driver.fRateStep = 0;
   driver.fRateChance[0] = 100;
   driver.fRateChance[1] = driver.fRateChance[2] = 0;
   driver.fRateMeasured[0] = driver.fRateClock;
   driver.fRateMeasured[1] = driver.fRateClock - 10;
   driver.fRateMeasured[2] = driver.fRateClock - 50;
   driver.fRateMeasured[3] = driver.fRateClock - 30;
   UInt32 target = kRateNone;
   // When
   UInt32 poor = countProbes(driver, 64, &target);
   // Then
   expect("while the step in use gets under an eighth of its tries through, a faster step is measured on one frame in eight", poor == 8);
   expect("the one measured longest ago", target == 2);
   // When
   driver.fRateChance[0] = 200;
   UInt32 fair = countProbes(driver, 64, &target);
   // Then
   expect("above an eighth, on one frame in 16", fair == 4);
   // When
   driver.learnRate(3, false, 16);
   // Then
   expect("and a window at a faster step that does not win makes it half as often", driver.fRateStep == 0 && driver.fRateProbeEvery == 32);
}

static void testRateUnderInterference(void)
{
   // Given
   OpenBCM43 driver, held;
   AccessPoint ap;
   joinAfresh(driver, ap);
   joinAfresh(held, ap);
   UInt32 seed = 29, heldSeed = 31;
   sendOver(driver, sInterference, 3000, &seed, true, 16);
   // When
   RateRun run = sendOver(driver, sInterference, 5000, &seed, true, 16);
   RateRun fixed = sendOver(held, sInterference, 5000, &heldSeed, false);
   // Then
   expect("a driver that does not learn stays at 11 Mbit/s", fixed.frames[3] == 5000);
   expect("under lasting interference, with reports 16 frames late, it loses at most 10 % more than one held at 11 Mbit/s", (5000 - run.delivered) * 100 <= (5000 - fixed.delivered) * 110);
   // When
   run = sendOver(driver, sTimeOnAir, 4000, &seed, true, 16);
   // Then
   expect("once the interference ends, it keeps 11 Mbit/s and loses almost no packet", driver.fRateStep == 3 && run.delivered >= 3960);
   expect("and spends almost no frame on 5.5 Mbit/s, which cannot beat 11 Mbit/s there", run.frames[2] <= 40);
}

static void testRateStepsDown(void)
{
   // Given
   OpenBCM43 driver, beside;
   AccessPoint ap;
   joinAfresh(driver, ap);
   age(driver, 200);
   driver.learnRate(2, false, 16);
   for (int i = 0; i < 2; i++)
      driver.learnRate(1, false, 7);
   joinAfresh(beside, ap);
   age(beside, 200);
   for (int i = 0; i < 16; i++)
      beside.learnRate(2, true, 1);
   age(beside, 200);
   // When
   driver.learnRate(3, false, 16);
   beside.learnRate(3, true, 8);
   beside.learnRate(3, false, 8);
   // Then
   expect("when neither 11 nor 5.5 Mbit/s gets anything through, it steps down", driver.fRateStep == 2);
   expect("and the tries counted before the move are dropped", driver.fRateTries[1] == 0 && driver.fRateAcks[1] == 0);
   expect("an old estimate of the step beside still counts", beside.fRateStep == 2);
}

static void farStepsDriver(OpenBCM43 &driver, AccessPoint &ap, UInt32 wait)
{
   joinAfresh(driver, ap);
   driver.learnRate(2, false, 16);
   for (int i = 0; i < 16; i++)
      driver.learnRate(1, true, 1);
   age(driver, wait);
   driver.learnRate(3, true, 8);
   driver.learnRate(3, false, 8);
}

static void testRateFarSteps(void)
{
   // Given
   OpenBCM43 fresh, old;
   AccessPoint ap;
   // When
   farStepsDriver(fresh, ap, 0);
   farStepsDriver(old, ap, 200);
   // Then
   expect("a fresh estimate two steps away draws the rate there", fresh.fRateStep == 1);
   expect("one older than 128 frames does not", old.fRateStep == 3);
   // When
   UInt32 refresh = 0;
   for (int i = 0; i < 8; i++)
      refresh += old.chooseRateStep() == 2;
   // Then
   expect("and the old estimate of the slower step is measured again, on one frame in four", refresh == 2);
}

static void testRateLearnsPerStep(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinAfresh(driver, ap);
   UInt32 seed = 17;
   sendOver(driver, sTimeOnAir, 1000, &seed);
   UInt32 chances[kRateSteps];
   memcpy(chances, driver.fRateChance, sizeof(chances));
   // When
   for (int i = 0; i < 40; i++)
      driver.learnRate(kRateNone, false, 7);
   // Then
   expect("frames sent at the management rate teach nothing", driver.fRateStep == 3 && !memcmp(chances, driver.fRateChance, sizeof(chances)));
   // When
   for (int i = 0; i < 40; i++)
      driver.learnRate(0, false, 7);
   // Then
   expect("failures at 1 Mbit/s do not move 11 Mbit/s", driver.fRateStep == 3 && driver.fRateChance[3] == chances[3] && driver.fRateChance[0] == 0);
   // When
   UInt8 eapol[16];
   memset(eapol, 0, sizeof(eapol));
   driver.sendEAPOL(eapol, sizeof(eapol), true);
   // Then
   expect("key frames go at the management rate, outside the rate control", driver.lastRate == kRateManagement && driver.lastStep == kRateNone);
}

static void joinWithRates(OpenBCM43 &driver, AccessPoint &ap, const UInt8 *elements, UInt32 bytes)
{
   attach(driver);
   reach(driver, ap, kStationJoined, true, elements, bytes);
}

static void testRateLadder(void)
{
   static const UInt8 sAll[10] = { 2, 4, 11, 22, 24, 36, 48, 72, 96, 108 };
   static const UInt8 sSome[6] = { 2, 4, 11, 22, 24, 108 };
   // Given
   OpenBCM43 g, some, slow, guarded, plain, only;
   AccessPoint ap;
   // When
   joinWithRates(g, ap, sGRates, sizeof(sGRates));
   joinWithRates(only, ap, sGOnly, sizeof(sGOnly));
   joinWithRates(some, ap, sSomeOFDM, sizeof(sSomeOFDM));
   joinWithRates(slow, ap, sSlowOFDM, sizeof(sSlowOFDM));
   joinWithRates(guarded, ap, sGProtected, sizeof(sGProtected));
   joinAfresh(plain, ap);
   // Then
   expect("a network that announces the OFDM rates gets the four CCK steps and OFDM from 12 to 54 Mbit/s", g.fRateCount == 10 && !memcmp(g.fRateLadder, sAll, 10));
   expect("and a join there starts at 11 Mbit/s", g.fStation == kStationJoined && g.fRateStep == 3);
   expect("OFDM rates the beacon marks as basic are used like the others", only.fRateCount == 10 && !memcmp(only.fRateLadder, sAll, 10));
   expect("only the OFDM rates a network announces are used", some.fRateCount == 6 && !memcmp(some.fRateLadder, sSome, 6));
   expect("6 and 9 Mbit/s are not used", slow.fRateCount == 4);
   expect("a network that asks for protection gets CCK only", guarded.fRateCount == 4);
   expect("a network that announces no rates gets CCK only", plain.fRateCount == 4);
}

static void testRateFollowsProtection(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   UInt32 seed = 71;
   sendOver(driver, sGTimeOnAir, 1000, &seed);
   // When
   hear(driver, "net", 2, -60, 0, 0, 0x55, true, sGProtected, sizeof(sGProtected));
   // Then
   expect("when the network's beacon asks for protection, OFDM is dropped and the rate starts again at 11 Mbit/s", driver.fRateCount == 4 && driver.fRateStep == 3);
   // Given
   UInt32 tries[kRateSteps], acks[kRateSteps], chances[kRateSteps];
   memcpy(chances, driver.fRateChance, sizeof(chances));
   // When
   driver.learnReport(7, 3, true, 5);
   memcpy(tries, driver.fRateTries, sizeof(tries));
   memcpy(acks, driver.fRateAcks, sizeof(acks));
   // Then
   expect("a report of a frame sent at an OFDM step before the ladder shrank teaches its CCK fallback its own tries and nothing else",
      tries[3] == 2 && acks[3] == 1 && tries[7] == 0 && acks[7] == 0 && driver.fRateStep == 3 && !memcmp(chances, driver.fRateChance, sizeof(chances)));
   // When
   driver.learnReport(7, 6, false, 7);
   // Then
   expect("one whose fallback was an OFDM step teaches nothing",
      !memcmp(tries, driver.fRateTries, sizeof(tries)) && !memcmp(acks, driver.fRateAcks, sizeof(acks)) && !memcmp(chances, driver.fRateChance, sizeof(chances)));
   // When
   RateRun run = sendOver(driver, sGTimeOnAir, 500, &seed);
   // Then
   expect("and no frame is sent in OFDM", run.frames[4] + run.frames[5] + run.frames[6] + run.frames[7] + run.frames[8] + run.frames[9] == 0);
   // When
   hear(driver, "net", 2, -60, 0, 0, 0x55, true, sGRates, sizeof(sGRates));
   // Then
   expect("when it no longer asks, OFDM comes back", driver.fRateCount == 10);
   // When
   hear(driver, "net", 2, -60, 0, 0, 0x66, true, sGProtected, sizeof(sGProtected));
   // Then
   expect("another network's beacon changes nothing", driver.fRateCount == 10);
}

static void testRateClimbsToOFDM(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   UInt32 seed = 73;
   // When
   RateRun first = sendOver(driver, sGTimeOnAir, 50, &seed);
   // Then
   expect("where loss grows with time on air, 54 Mbit/s is in use within 50 frames of the join", driver.fRateStep == 9);
   // When
   RateRun run = sendOver(driver, sGTimeOnAir, 5000, &seed);
   // Then
   expect("and it stays at 48 or 54 Mbit/s and sends most frames at 54", driver.fRateStep >= 8 && run.frames[9] >= 4000);
   expect("and loses almost no packet", first.delivered + run.delivered >= 5045);
}

static void testRateWeakHighOrder(void)
{
   // Given
   OpenBCM43 g;
   AccessPoint ap;
   joinWithRates(g, ap, sGRates, sizeof(sGRates));
   UInt32 seed = 79;
   // When
   RateRun run = sendOver(g, sGWeakTop, 5000, &seed);
   // Then
   expect("where 48 and 54 Mbit/s get nothing through, it settles at 36 Mbit/s", g.fRateStep == 7 && run.frames[7] >= 4900);
   expect("and loses at most 10 of 5,000 packets, though it keeps measuring 48 and 54 Mbit/s", run.delivered >= 4990);
}

static void testRateMeasuredOFDM(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   UInt32 seed = 101;
   // When
   RateRun run = sendOver(driver, sMeasuredOFDM, 5000, &seed);
   // Then
   expect("on the iMac's link as measured with OFDM, it sends almost every frame at 18, 24 or 36 Mbit/s", run.frames[5] + run.frames[6] + run.frames[7] >= 4700);
   expect("and loses at most 30 of 5,000 packets, though nothing gets through at 48 and 54 Mbit/s", run.delivered >= 4970);
}

static void testRateOFDMUnheard(void)
{
   // Given
   OpenBCM43 driver, held;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   joinAfresh(held, ap);
   UInt32 seed = 83, heldSeed = 89;
   // When
   RateRun run = sendOver(driver, sGUnheard, 5000, &seed);
   RateRun fixed = sendOver(held, sGUnheard, 5000, &heldSeed, false);
   // Then
   expect("where no OFDM frame gets through, it settles at 11 Mbit/s", driver.fRateStep == 3);
   expect("and the OFDM steps it keeps measuring cost at most 10 packets of 5,000 more than a driver held at 11 Mbit/s", 5000 - run.delivered <= 5000 - fixed.delivered + 10);
}

static void testRateOFDMAfterBlackout(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   UInt32 seed = 97;
   sendOver(driver, sGTimeOnAir, 500, &seed);
   sendOver(driver, sDark, 300, &seed);
   // Then
   expect("300 frames that get nothing through take it down to 1 Mbit/s", driver.fRateStep == 0);
   // When
   RateRun run = sendOver(driver, sGTimeOnAir, 3000, &seed);
   // Then
   expect("once the link is back, 54 Mbit/s is in use again within 3,000 frames", driver.fRateStep == 9);
}

static void testRateFallback(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   joinWithRates(driver, ap, sGRates, sizeof(sGRates));
   // Then
   expect("with nothing measured, a frame at the step in use falls back to itself, and one at a faster step to the step in use",
      driver.fallbackStep(3) == 3 && driver.fallbackStep(9) == 3 && driver.fallbackStep(1) == 1);
   // When
   driver.fRateStep = 6;
   driver.fRateChance[4] = 700;
   driver.fRateChance[5] = 720;
   driver.fRateChance[6] = 530;
   driver.fRateChance[3] = 600;
   driver.fRateMeasured[3] = driver.fRateMeasured[4] = driver.fRateMeasured[5] = driver.fRateMeasured[6] = driver.fRateClock;
   // Then
   expect("a frame falls back to the step at or below its own that gets most of its tries through", driver.fallbackStep(6) == 5 && driver.fallbackStep(9) == 5 && driver.fallbackStep(4) == 4);
   // When
   driver.fRateMeasured[5] = driver.fRateClock - 200;
   // Then
   expect("an old estimate does not make a step the fallback", driver.fallbackStep(6) == 4);
   // When
   driver.fRateTries[6] = driver.fRateAcks[6] = driver.fRateTries[4] = driver.fRateAcks[4] = 0;
   driver.learnReport(6, 4, true, 2);
   // Then
   expect("a frame acknowledged within three tries teaches only its own step", driver.fRateTries[6] == 2 && driver.fRateAcks[6] == 1 && driver.fRateTries[4] == 0);
   // When
   driver.learnReport(6, 4, true, 5);
   // Then
   expect("after three tries the rest count for the fallback step", driver.fRateTries[6] == 5 && driver.fRateAcks[6] == 1 && driver.fRateTries[4] == 2 && driver.fRateAcks[4] == 1);
   // When
   driver.learnReport(6, 6, false, 7);
   // Then
   expect("a frame whose fallback is its own step counts all its tries there", driver.fRateTries[6] == 12 && driver.fRateAcks[6] == 1);
   // When
   UInt8 payload[64];
   memset(payload, 0, sizeof(payload));
   driver.sendProtected(sAP, 0x08, 0x00, sizeof(payload), 9);
   // Then
   expect("a probe at 54 Mbit/s carries the fallback's rate in its header", driver.lastRate == 108 && driver.lastFallback == 4 && driver.lastFallbackRate == 24);
}

static void testPowerOfOFDMFrames(void)
{
   // Given
   OpenBCM43 driver;
   attachPower(driver);
   samples(driver, kSharedTSSICCK, 58, 58, 58, 58);
   // When
   for (UInt32 i = 0; i < kMaxUnmeasured - 1; i++)
      driver.countSent(true);
   // Then
   expect("OFDM frames sent are counted apart, and a CCK estimate does not stand for them", driver.fTransmitReady && driver.fOFDMSent == kMaxUnmeasured - 1 && driver.fUnmeasuredOFDM == kMaxUnmeasured - 1);
   // When
   OpenBCM43 again = driver;
   again.fStationTimer = &again.stubTimer;
   samples(again, kSharedTSSIOFDM, 26, 26, 26, 26);
   again.countSent(true);
   // Then
   expect("an OFDM estimate starts their count again", again.fTransmitReady && again.fUnmeasuredOFDM == 0 && again.fOFDMSamples == 1);
   // When
   driver.countSent(true);
   // Then
   expect("the 32nd OFDM frame sent without an OFDM estimate turns transmission off", !driver.fTransmitReady && driver.fTransmitBarred && driver.fSwitchOff);
}

static void testPowerOfFallbackTries(void)
{
   // Given
   OpenBCM43 driver;
   attachPower(driver);
   // When
   driver.countReport(true, false, 5);
   // Then
   expect("a frame sent in OFDM whose tries went on at a CCK fallback counts for both detectors", driver.fUnmeasuredOFDM == 1 && driver.fUnmeasuredCCK == 1 && driver.fOFDMSent == 1);
   // When
   driver.countReport(true, false, 3);
   // Then
   expect("one through within three tries counts for its own modulation only", driver.fUnmeasuredOFDM == 2 && driver.fUnmeasuredCCK == 1);
   // When
   driver.countReport(true, true, 7);
   // Then
   expect("one whose fallback is OFDM too counts once", driver.fUnmeasuredOFDM == 3 && driver.fUnmeasuredCCK == 1 && driver.fOFDMSent == 3);
   // Given
   OpenBCM43 unseen;
   attachPower(unseen);
   // When
   for (UInt32 i = 0; i < kMaxUnmeasured - 1; i++) {
      samples(unseen, kSharedTSSIOFDM, 26, 26, 26, 26);
      unseen.countReport(true, false, 5);
   }
   // Then
   expect("31 of them with OFDM estimates but no CCK one leave transmission on", unseen.fTransmitReady && unseen.fUnmeasuredOFDM == 0 && unseen.fUnmeasuredCCK == kMaxUnmeasured - 1);
   // When
   samples(unseen, kSharedTSSIOFDM, 26, 26, 26, 26);
   unseen.countReport(true, false, 5);
   // Then
   expect("the 32nd turns transmission off", !unseen.fTransmitReady && unseen.fTransmitBarred && unseen.fSwitchOff);
}

static void reading(OpenBCM43 &driver, bool ofdm, SInt32 power)
{
   SInt32 index = (100 - power) / 2;
   UInt8 tssi;

   if (index > 60)
      index = 60;
   if (index < 0)
      index = 0;
   tssi = (UInt8)(index + 2);
   if (ofdm)
      tssi = (UInt8)((tssi - 32) & 0x3F);
   samples(driver, ofdm ? kSharedTSSIOFDM : kSharedTSSICCK, tssi, tssi, tssi, tssi);
   driver.checkPower();
}

struct PowerRun {
   UInt32 lowestStep, seconds, steps, settledAt;
   SInt32 highest;
   UInt32 basebands[80], radios[80];
};

static PowerRun climb(OpenBCM43 &driver, SInt32 (*power)(UInt32 step), UInt32 seconds, UInt32 readings = 4, int only = -1)
{
   PowerRun run;

   memset(&run, 0, sizeof(run));
   run.lowestStep = driver.fPowerStep;
   run.highest = -1000;
   for (UInt32 s = 0; s < seconds && !driver.fPowerHeld; s++) {
      UInt32 before = driver.fPowerStep;
      for (UInt32 r = 0; r < readings; r++) {
         bool ofdm = only < 0 ? r % 2 : only;
         SInt32 p = power(driver.fPowerStep) + (ofdm ? 2 : 0);
         reading(driver, ofdm, p);
         SInt32 estimate = ofdm ? driver.fOFDMPower : driver.fLastPower;
         if (estimate > run.highest)
            run.highest = estimate;
      }
      driver.adjustPower();
      if (driver.fPowerStep != before && run.steps < 80) {
         run.basebands[run.steps] = driver.lastBaseband;
         run.radios[run.steps] = driver.lastRadio;
         run.steps++;
         run.settledAt = s;
      }
      if (driver.fPowerStep < run.lowestStep)
         run.lowestStep = driver.fPowerStep;
      run.seconds = s + 1;
   }
   return run;
}

static void attachSteps(OpenBCM43 &driver)
{
   attachPower(driver);
   driver.fSPROM.idleTSSI = 60;
   driver.fIdleTSSI = 62;
   driver.resetPower();
}

static SInt32 sloped(UInt32 step) { return 90 - 2 * (SInt32)step; }
static SInt32 blind(UInt32) { return -1000; }
static SInt32 leaping(UInt32 step) { return step <= 50 ? 120 - 2 * (SInt32)step : 90 - 2 * (SInt32)step; }

static void testPowerClimbs(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   // When
   PowerRun run = climb(driver, sloped, 120);
   // Then
   expect("from the strongest attenuation, the first step takes off half a dB of baseband attenuation", run.steps > 0 && run.basebands[0] == 10 && run.radios[0] == 15);
   expect("baseband goes down to 2 at radio 15, then radio steps down with baseband back at 5", run.basebands[8] == 2 && run.radios[8] == 15 && run.basebands[9] == 5 && run.radios[9] == 14);
   expect("bwn's own first setting, baseband 2 and radio 10, is on the way", run.basebands[28] == 2 && run.radios[28] == 10);
   expect("it settles with the higher estimate, OFDM here, between 8 and 9 dBm, and never above 9 dBm", run.highest == 32 && driver.fOFDMPower == 32 && driver.fLastPower == 30 && driver.fPowerStep == 30 && !driver.fPowerHeld);
   expect("within 41 steps of a second each, and stays there", run.steps == 41 && run.settledAt == 40 && run.seconds == 120 && driver.fTransmitReady);
   expect("the highest estimate of each modulation is kept", driver.fHighestCCK == 30 && driver.fHighestOFDM == 32);
}

static void testPowerStepsBack(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   driver.fPowerLimit = 48;
   driver.fPowerStep = 22;
   // When
   PowerRun run = climb(driver, sloped, 10);
   // Then
   expect("an estimate above 1 dB under the limit takes the attenuation up one step at a time until it is no longer above", driver.fPowerStep == 24 && run.steps == 2 && run.radios[0] == 5 && run.basebands[0] == 3 && run.highest == 48);
}

static void testPowerWaitsForReadings(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   // When
   climb(driver, sloped, 1, 3);
   // Then
   expect("with fewer than 4 readings since the last step, the attenuation stays", driver.fPowerStep == 71 && driver.attenuations == 0);
   // When
   reading(driver, false, sloped(71));
   samples(driver, kSharedTSSICCK, 40, 40, 40, 40);
   samples(driver, kSharedTSSIOFDM, 9, 9, 9, 9);
   driver.adjustPower();
   // Then
   expect("the fourth reading lets it take a step", driver.fPowerStep == 70 && driver.attenuations == 1);
   // When
   driver.adjustPower();
   // Then
   expect("without a new reading since that step, the next check does not move", driver.fPowerStep == 70 && driver.attenuations == 1);
   expect("and the detector's words left from before the step are cleared, so the next readings come from frames sent after it",
      driver.shared[kSharedTSSICCK / 2] == 0x7F7F && driver.shared[kSharedTSSICCK / 2 + 1] == 0x7F7F && driver.shared[kSharedTSSIOFDM / 2] == 0x7F7F && driver.shared[kSharedTSSIOFDM / 2 + 1] == 0x7F7F);
   // When
   OpenBCM43 off = driver;
   off.fStationTimer = &off.stubTimer;
   off.fTransmitReady = false;
   off.fStepSamplesCCK = 4;
   off.adjustPower();
   // Then
   expect("nor while transmission is off", off.fPowerStep == 70 && off.attenuations == 1);
}

static void testPowerBlindDetector(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   driver.fPowerTable[60] = 10;
   // When
   PowerRun run = climb(driver, blind, 120);
   // Then
   expect("a detector that stays at its idle level lets the driver go no further than where 0.5 dB a step from its idle entry meets the limit",
      run.lowestStep == 56);
   expect("where it goes back to the strongest attenuation and holds", driver.fPowerHeld && driver.fPowerStep == 71 && driver.lastBaseband == 11 && driver.lastRadio == 15);
   // When
   UInt32 applied = driver.attenuations;
   for (int r = 0; r < 8; r++)
      reading(driver, r % 2, 20);
   driver.adjustPower();
   // Then
   expect("and stays held whatever it reads", driver.fPowerHeld && driver.fPowerStep == 71 && driver.attenuations == applied);

   // Given
   OpenBCM43 country;
   attachSteps(country);
   country.fPowerTable[60] = 10;
   country.fPowerLimit = 32;
   // When
   run = climb(country, blind, 120);
   // Then
   expect("a lower limit stops a blind climb sooner", run.lowestStep == 60 && country.fPowerHeld && country.fPowerStep == 71);
}

static void testPowerJumpOverSteps(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++)
      for (int leap = 0; leap < 2; leap++) {
         // Given
         OpenBCM43 driver;
         attachSteps(driver);
         driver.fPowerLimit = 80;
         climb(driver, sloped, 1, 4, ofdm);
         climb(driver, sloped, 30, 4, !ofdm);
         UInt32 step = driver.fPowerStep;
         // When
         for (int r = 0; r < 4; r++)
            reading(driver, ofdm, leap ? 54 : 52);
         driver.adjustPower();
         // Then
         if (!leap)
            expect("an estimate read again after 31 steps on the other modulation may be up to 0.5 dB a step plus 2.5 dB higher",
               step == 40 && (ofdm ? driver.fStepOFDMAt : driver.fStepCCKAt) == 40 && !driver.fPowerHeld && driver.fPowerStep == 39);
         else
            expect("and one more holds the power", step == 40 && driver.fPowerHeld && driver.fPowerStep == 71);
      }
}

static void testPowerJumpThreshold(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++)
      for (int rise = 12; rise <= 14; rise += 2) {
         // Given
         OpenBCM43 driver;
         attachSteps(driver);
         driver.fPowerStep = 50;
         (ofdm ? driver.fStepOFDM : driver.fStepCCK) = 20;
         (ofdm ? driver.fStepOFDMAt : driver.fStepCCKAt) = 51;
         // When
         for (int r = 0; r < 4; r++)
            reading(driver, ofdm, 20 + rise);
         driver.adjustPower();
         // Then
         if (rise == 12)
            expect("3 dB more one step on is within the guard", !driver.fPowerHeld && driver.fPowerStep == 50);
         else
            expect("more than 3 dB one step on holds the power", driver.fPowerHeld && driver.fPowerStep == 71);
      }
}

static void testPowerReset(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   climb(driver, sloped, 20);
   driver.holdPower("test");
   driver.fStepSamplesCCK = 2;
   // When
   driver.resetPower();
   // Then
   expect("a new bring-up starts the climb again from the strongest attenuation, the hold cleared",
      driver.fPowerStep == 71 && !driver.fPowerHeld && driver.fStepSamplesCCK == 0 && driver.fStepSamplesOFDM == 0 &&
      driver.fStepCCK == -1000 && driver.fStepOFDM == -1000 && driver.fHighestCCK == -1000 && driver.fHighestOFDM == -1000);
   // When
   PowerRun run = climb(driver, sloped, 120);
   // Then
   expect("and climbs one step at a time from there", run.steps == 41 && run.basebands[0] == 10 && run.radios[0] == 15);
}

static SInt32 flat(UInt32) { return 14; }

static void testPowerBoundOfUnreadModulation(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++)
      for (SInt32 power = 26; power <= 28; power += 2) {
         // Given
         OpenBCM43 driver;
         attachSteps(driver);
         // When
         for (int r = 0; r < 4; r++)
            reading(driver, ofdm, power);
         driver.adjustPower();
         // Then
         if (power == 26)
            expect("a modulation unread since the join takes the other's estimate plus 1 dB, under 8 dBm here, so the power steps",
               driver.fPowerStep == 70);
         else
            expect("and at 8 dBm it does not", driver.fPowerStep == 71 && !driver.fPowerHeld);
      }

   // Given
   OpenBCM43 both;
   attachSteps(both);
   // When
   for (int r = 0; r < 4; r++)
      reading(both, r % 2, 30);
   both.adjustPower();
   // Then
   expect("a modulation's own reading takes no gap", both.fPowerStep == 70);
}

static SInt32 near8(UInt32) { return 28; }
static SInt32 slotA(UInt32 step) { return step >= 66 ? 10 : 10 + (66 - (SInt32)step) * 4 / 5; }

static void testPowerClimbOnOneModulation(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++)
      for (int low = 0; low < 2; low++) {
         // Given
         OpenBCM43 driver;
         attachSteps(driver);
         driver.fPowerStep = 63;
         for (int r = 0; r < 4; r++)
            reading(driver, !ofdm, 14);
         driver.adjustPower();
         // When
         PowerRun run = climb(driver, low ? flat : near8, 30, 4, ofdm);
         // Then
         if (!low) {
            expect("a climb on one modulation near 8 dBm stops where the other's last reading plus 0.5 dB a step since reaches 8 dBm",
               driver.fPowerStep == 54 && run.lowestStep == 54 && !driver.fPowerHeld && driver.fTransmitReady);
            // When
            for (int r = 0; r < 4; r++)
               reading(driver, !ofdm, 20);
            driver.adjustPower();
            // Then
            expect("and goes on once the other is read again", driver.fPowerStep == 53);
         } else
            expect("a climb on one modulation well under 8 dBm takes the other at its estimate plus 1 dB, the lower bound, and goes on",
               driver.fPowerStep == 32 && run.steps == 30 && !driver.fPowerHeld);
      }
}

static void testPowerClimbAfterJoin(void)
{
   // Given
   OpenBCM43 both, joined;
   attachSteps(both);
   attachSteps(joined);
   both.fPowerTable[60] = joined.fPowerTable[60] = 10;
   // When
   PowerRun run = climb(both, slotA, 600);
   climb(joined, slotA, 3, 4, 0);
   PowerRun after = climb(joined, slotA, 600, 4, 1);
   // Then
   expect("with both modulations read every second, a detector like the iMac's takes the climb to 8 dBm",
      both.fPowerStep == 42 && both.fOFDMPower == 32 && run.settledAt == 28 && !both.fPowerHeld);
   expect("with CCK read during the join only and OFDM alone after it, the climb goes on to 1 dB under that, CCK counted at OFDM's estimate plus 1 dB",
      joined.fPowerStep == 47 && joined.fOFDMPower == 28 && after.settledAt == 20 && !joined.fPowerHeld && joined.fTransmitReady);
}

static void testPowerUnreadModulationAboveLimit(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++) {
      // Given
      OpenBCM43 driver;
      attachSteps(driver);
      climb(driver, flat, 10, 4, ofdm);
      UInt32 step = driver.fPowerStep;
      // When
      reading(driver, !ofdm, 42);
      // Then
      expect("the first reading of the modulation not read during the climb, above the limit, switches transmission off",
         step == 61 && !driver.fTransmitReady && driver.fTransmitBarred && driver.fSwitchOff);
   }
}

static void testPowerJump(void)
{
   // Given
   OpenBCM43 driver;
   attachSteps(driver);
   // When
   PowerRun run = climb(driver, leaping, 120);
   // Then
   expect("an estimate more than 3 dB above the one at the step before sends the attenuation back to the strongest and holds it",
      driver.fPowerHeld && driver.fPowerStep == 71 && driver.lastBaseband == 11 && driver.lastRadio == 15 && run.lowestStep == 50);
   expect("the jump itself stays under the limit here, and transmission goes on", run.highest <= 40 && driver.fTransmitReady);
   // Given
   OpenBCM43 cck, ofdm;
   attachSteps(cck);
   attachSteps(ofdm);
   // When
   climb(cck, leaping, 120, 4, 0);
   climb(ofdm, leaping, 120, 4, 1);
   // Then
   expect("a jump of the CCK estimate alone holds the power", cck.fPowerHeld && cck.fPowerStep == 71);
   expect("and so does one of the OFDM estimate alone", ofdm.fPowerHeld && ofdm.fPowerStep == 71);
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

static void topOfTable(OpenBCM43 &driver)
{
   static const SInt32 sTop[5] = { 41, 39, 36, 34, 31 };

   for (int i = 0; i < 5; i++)
      driver.fPowerTable[47 + i] = sTop[i];
}

static SInt32 indexOf(OpenBCM43 &driver, SInt32 power)
{
   for (SInt32 i = 63; i >= 0; i--)
      if (driver.fPowerTable[i] == power)
         return i;
   return 63;
}

static void readingOf(OpenBCM43 &driver, bool ofdm, SInt32 power)
{
   UInt8 tssi = (UInt8)(indexOf(driver, power) + 2);

   if (ofdm)
      tssi = (UInt8)((tssi - 32) & 0x3F);
   samples(driver, ofdm ? kSharedTSSIOFDM : kSharedTSSICCK, tssi, tssi, tssi, tssi);
   driver.checkPower();
}

static void round(OpenBCM43 &driver, SInt32 cck, SInt32 ofdm)
{
   readingOf(driver, false, cck);
   readingOf(driver, true, ofdm);
   readingOf(driver, false, cck);
   readingOf(driver, true, ofdm);
   driver.adjustPower();
}

static void atStep(OpenBCM43 &driver, UInt32 step)
{
   attachSteps(driver);
   topOfTable(driver);
   driver.fPowerStep = step;
}

static void testPowerDipDoesNotClimb(void)
{
   // Given
   OpenBCM43 driver;
   atStep(driver, 42);
   round(driver, 34, 36);
   // When
   for (int i = 0; i < 5; i++)
      round(driver, 31, 31);
   // Then
   expect("readings that dip at a step where 8 dBm was read do not take the power a step stronger", driver.fPowerStep == 42 && driver.attenuations == 0);
   // Given
   OpenBCM43 once;
   atStep(once, 42);
   round(once, 30, 32);
   // When
   for (int i = 0; i < 10; i++)
      round(once, 30, 30);
   // Then
   expect("one reading of 8 dBm at a step is enough", once.fPowerStep == 42 && once.attenuations == 0);
   // Given
   OpenBCM43 cck;
   atStep(cck, 42);
   round(cck, 32, 30);
   // When
   for (int i = 0; i < 10; i++)
      round(cck, 30, 30);
   // Then
   expect("one reading of 8 dBm at a step is enough, CCK's too", cck.fPowerStep == 42 && cck.attenuations == 0);
}

static void roundOf(OpenBCM43 &driver, bool ofdm, SInt32 power)
{
   for (int i = 0; i < 4; i++)
      readingOf(driver, ofdm, power);
   driver.adjustPower();
}

static void testPowerOneModulationKeepsOtherPeak(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++) {
      // Given
      OpenBCM43 driver;
      atStep(driver, 42);
      round(driver, ofdm ? 26 : 34, ofdm ? 34 : 26);
      // When
      for (int i = 0; i < 10; i++)
         roundOf(driver, !ofdm, 26);
      // Then
      expect(ofdm ? "rounds of CCK alone at 6.5 dBm do not bring OFDM's bound under its 8.5 dBm at the step"
            : "rounds of OFDM alone at 6.5 dBm do not bring CCK's bound under its 8.5 dBm at the step",
         driver.fPowerStep == 42 && driver.attenuations == 0);
   }
}

static void testPowerJumpJudgedAtStepReturnedTo(void)
{
   for (int ofdm = 0; ofdm < 2; ofdm++) {
      // Given
      OpenBCM43 driver;
      atStep(driver, 43);
      round(driver, 24, 24);
      round(driver, 26, 26);
      readingOf(driver, ofdm, 38);
      driver.adjustPower();
      roundOf(driver, !ofdm, 26);
      bool back = driver.fPowerStep == 42 && driver.fStrongestAllowed == 42 && !driver.fPowerHeld;
      // When
      readingOf(driver, ofdm, 38);
      driver.adjustPower();
      // Then
      expect("back at 42 after 9.5 dBm at 41, with only the other modulation read since", back);
      expect("9.5 dBm there is judged against the 6.5 dBm that 42 read, not the 9.5 dBm of 41, and holds the power",
         driver.fPowerHeld && driver.fPowerStep == 71);
   }
}

static void testPowerStepsBackAtOnce(void)
{
   // Given
   OpenBCM43 driver;
   atStep(driver, 42);
   round(driver, 31, 31);
   UInt32 attenuations = driver.attenuations;
   // When
   readingOf(driver, false, 39);
   driver.adjustPower();
   // Then
   expect("the readings under 8 dBm took it a step stronger", attenuations == 1);
   expect("one reading above the target takes it back without waiting for 4", driver.fPowerStep == 42 && driver.attenuations == 2);
}

static void testPowerAboveTargetBansStep(void)
{
   // Given
   OpenBCM43 driver;
   atStep(driver, 43);
   round(driver, 31, 31);
   round(driver, 34, 36);
   round(driver, 36, 36);
   bool climbed = driver.fPowerStep == 42;
   // When
   readingOf(driver, false, 39);
   driver.adjustPower();
   UInt32 attenuations = driver.attenuations;
   for (int i = 0; i < 10; i++)
      round(driver, i % 2 ? 31 : 28, 31);
   // Then
   expect("43 at 31 lets it reach 42, where 34 and 36 keep it", climbed);
   expect("after 39 at 42 the loop stays at 43 whatever 43 reads", driver.fPowerStep == 43 && driver.fStrongestAllowed == 43 && driver.attenuations == attenuations);
}

static void testPowerMemoryClearedAtBringUp(void)
{
   // Given
   OpenBCM43 driver;
   atStep(driver, 43);
   round(driver, 31, 31);
   round(driver, 36, 39);
   for (int i = 47; i < 52; i++)
      driver.fPowerTable[i] = 100 - i * 2;
   // When
   driver.resetPower();
   PowerRun run = climb(driver, sloped, 120);
   // Then
   expect("a bring-up forgets the estimates of each step and the strongest step allowed", driver.fStrongestAllowed == 0 && driver.fPowerStep == 30 && run.steps == 41);
}

static void slotBeacon(OpenBCM43 &driver, UInt8 last, UInt16 capabilities)
{
   UInt8 frame[512], bssid[6];

   memcpy(bssid, sAP, 6);
   bssid[5] = last;
   UInt32 bytes = beaconFrame(frame, bssid, "net", 2, 0, 0);
   OSWriteLittleInt16(frame, 34, capabilities);
   driver.handleFrame(frame, bytes, -50);
}

static void testSlotTime(void)
{
   // Given
   OpenBCM43 driver;
   AccessPoint ap;
   attach(driver);
   // When
   reach(driver, ap, kStationAssociating, true);
   slotBeacon(driver, 0x55, 0x0411);
   // Then
   expect("the slot stays at the chip's 20 us until the association", driver.slotWrites == 0 && !driver.fShortSlot);
   // When
   answer(driver, kManagementAssociationResponse, 0x0411, 0, 0xC001);
   // Then
   expect("an association answered with Short Slot sets 9 us", driver.slotWrites == 1 && driver.slotValue == kMACSlotTimeBase + kShortSlot &&
      driver.fShortSlot);
   // When
   sendMessage1(driver, ap, 1);
   sendMessage3(driver, ap, 2);
   slotBeacon(driver, 0x55, 0x0411);
   // Then
   expect("beacons that keep it change nothing", driver.fStation == kStationJoined && driver.slotWrites == 1);
   // When
   slotBeacon(driver, 0x55, 0x0011);
   // Then
   expect("a beacon of the network without Short Slot sets 20 us while joined", driver.slotWrites == 2 &&
      driver.slotValue == kMACSlotTimeBase + kLongSlot && !driver.fShortSlot);
   // When
   slotBeacon(driver, 0x99, 0x0411);
   // Then
   expect("another network's beacons change nothing", driver.slotWrites == 2 && !driver.fShortSlot);
   // When
   slotBeacon(driver, 0x55, 0x0411);
   slotBeacon(driver, 0x55, 0x0411);
   // Then
   expect("Short Slot back sets 9 us once", driver.slotWrites == 3 && driver.slotValue == kMACSlotTimeBase + kShortSlot);
   // When
   answer(driver, kManagementDeauthentication, 6, 0, 0);
   driver.stationStep();
   for (int i = 0; i < 32; i++)
      ap.aNonce[i] += 3;
   reach(driver, ap, kStationAssociating, false);
   // Then
   expect("a join starts again from the chip's 20 us", !driver.fShortSlot && driver.slotWrites == 3);
   // When
   answer(driver, kManagementAssociationResponse, 0x0011, 0, 0xC001);
   slotBeacon(driver, 0x55, 0x0011);
   // Then
   expect("an association answered without Short Slot keeps 20 us", !driver.fShortSlot && driver.slotWrites == 3);
}

int main(void)
{
   gTrue.kind = gFalse.kind = OSBoolean::kKind;
   cryptoInit();
   testHandshake();
   testRepeatedMessages();
   testGroupKeys();
   testBadMessages();
   testForgedVersion();
   testTransmit();
   testTransmitReserve();
   testReceive();
   testFragments();
   testReplays();
   testJoin();
   testJoinFailures();
   testCrowd();
   testFirmware();
   testBadFirmware();
   testCommands();
   testRejoin();
   testWaiting();
   testReportLoss();
   testMonitor();
   testCountry();
   testBadBeacons();
   testSignal();
   testPower();
   testRateStart();
   testRateTimeOnAir();
   testRateWeakSignal();
   testRateFollowsTheChannel();
   testRateClimbsBack();
   testRateMeasuresTheSlowerStep();
   testRateLeavesInterference();
   testRateWalksDown();
   testRateClimbsAfterBlackout();
   testRateClimbsAfterBlackoutOnSettledLink();
   testRateBlackoutThenWeakSignal();
   testRateProbesCostLittle();
   testRateProbesFasterSteps();
   testRateUnderInterference();
   testRateStepsDown();
   testRateFarSteps();
   testRateLearnsPerStep();
   testRateLadder();
   testRateFollowsProtection();
   testRateClimbsToOFDM();
   testRateWeakHighOrder();
   testRateMeasuredOFDM();
   testRateOFDMUnheard();
   testRateOFDMAfterBlackout();
   testRateFallback();
   testPowerOfOFDMFrames();
   testPowerOfFallbackTries();
   testPowerClimbs();
   testPowerStepsBack();
   testPowerWaitsForReadings();
   testPowerBlindDetector();
   testPowerJumpOverSteps();
   testPowerJumpThreshold();
   testPowerReset();
   testPowerBoundOfUnreadModulation();
   testPowerClimbOnOneModulation();
   testPowerClimbAfterJoin();
   testPowerUnreadModulationAboveLimit();
   testPowerJump();
   testPowerDipDoesNotClimb();
   testPowerOneModulationKeepsOtherPeak();
   testPowerJumpJudgedAtStepReturnedTo();
   testPowerStepsBackAtOnce();
   testPowerAboveTargetBansStep();
   testPowerMemoryClearedAtBringUp();
   testNoise();
   testSlotTime();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
