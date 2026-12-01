// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>
extern "C" {
#include <sys/random.h>
}

static bool sameBytes(const UInt8 *a, const UInt8 *b, UInt32 bytes)
{
   UInt8 bad = 0;

   while (bytes--)
      bad |= *a++ ^ *b++;
   return bad == 0;
}

void OpenBCM43::forgetKeys(void)
{
   forgetSession();
   bzero(fPMK, sizeof(fPMK));
   fHasPMK = false;
}

void OpenBCM43::forgetSession(void)
{
   bzero(fPTK, sizeof(fPTK));
   bzero(fANonce, sizeof(fANonce));
   bzero(fSNonce, sizeof(fSNonce));
   bzero(&fPairwise, sizeof(fPairwise));
   bzero(fGroup, sizeof(fGroup));
   bzero(fGroupBytes, sizeof(fGroupBytes));
   bzero(fGroupValid, sizeof(fGroupValid));
   fPTKReady = fPairwiseInstalled = false;
   fTransmitPN = fReceivePN = fReceiveWindow = fReplay = 0;
   fReplayValid = false;
   bzero(fGroupPN, sizeof(fGroupPN));
   fEAPOLVersion = 1;
}

bool OpenBCM43::sendKeyFrame(UInt16 info, UInt64 replay, const UInt8 *nonce, const UInt8 *data, UInt32 dataBytes, bool protect)
{
   UInt8 *eapol = fKeyFrame;
   UInt32 bytes = kEAPOLHeaderBytes + kEAPOLKeyBytes + dataBytes;
   UInt8 mic[16];

   bzero(eapol, bytes);
   eapol[0] = fEAPOLVersion;
   eapol[1] = kEAPOLTypeKey;
   OSWriteBigInt16(eapol, 2, kEAPOLKeyBytes + dataBytes);
   UInt8 *key = eapol + kEAPOLHeaderBytes;
   key[0] = kEAPOLDescriptor;
   OSWriteBigInt16(key, kKeyInfoOffset, info);
   OSWriteBigInt64(key, kKeyReplayOffset, replay);
   if (nonce)
      bcopy(nonce, key + kKeyNonceOffset, 32);
   if (dataBytes) {
      OSWriteBigInt16(key, kKeyDataLengthOffset, dataBytes);
      bcopy(data, key + kKeyDataOffset, dataBytes);
   }
   if (info & kKeyInfoMIC) {
      cryptoEAPOLMIC(fPTK, eapol, bytes, mic);
      bcopy(mic, key + kKeyMICOffset, 16);
      bzero(mic, sizeof(mic));
   }
   return sendEAPOL(eapol, bytes, protect);
}

bool OpenBCM43::keyFrameValid(const UInt8 *eapol, UInt32 bytes)
{
   UInt8 mic[16], copy[kEAPOLHeaderBytes + kEAPOLKeyBytes + kMaxKeyData];

   if (bytes > sizeof(copy))
      return false;
   bcopy(eapol, copy, bytes);
   bzero(copy + kEAPOLHeaderBytes + kKeyMICOffset, 16);
   cryptoEAPOLMIC(fPTK, copy, bytes, mic);
   bool valid = sameBytes(mic, eapol + kEAPOLHeaderBytes + kKeyMICOffset, 16);
   bzero(mic, sizeof(mic));
   return valid;
}

void OpenBCM43::installGroupKey(const UInt8 *gtk, UInt8 index, UInt64 packetNumber)
{
   if (fGroupValid[index] && sameBytes(fGroupBytes[index], gtk, kGTKBytes))
      return;
   cryptoAESKey(&fGroup[index], gtk);
   bcopy(gtk, fGroupBytes[index], kGTKBytes);
   fGroupPN[index] = packetNumber;
   fGroupValid[index] = true;
}

bool OpenBCM43::takeKeyData(const UInt8 *wrapped, UInt32 bytes, bool pairwise, UInt64 packetNumber)
{
   UInt8 plain[kMaxKeyData];
   bool gotGTK = false, gotRSN = false, good = true;

   if (bytes < 24 || bytes > sizeof(plain) || bytes % 8 || !cryptoUnwrap(fPTK + 16, wrapped, bytes, plain)) {
      IOLog("OpenBCM43: the key data does not unwrap\n");
      return false;
   }
   bytes -= 8;
   for (UInt32 offset = 0; offset + 2 <= bytes && good;) {
      UInt8 type = plain[offset], length = plain[offset + 1];
      if (type == 0xDD && length == 0)
         break;
      if (offset + 2 + length > bytes) {
         good = false;
         break;
      }
      const UInt8 *body = plain + offset + 2;
      if (type == kElementRSN) {
         gotRSN = length == fTarget.rsnBytes && sameBytes(body, fTarget.rsn, length);
         if (!gotRSN) {
            IOLog("OpenBCM43: the access point's RSN element differs from its beacon's\n");
            good = false;
         }
      } else if (type == 0xDD && length == 6 + kGTKBytes && body[0] == 0x00 && body[1] == 0x0F && body[2] == 0xAC && body[3] == 1) {
         fPendingGTKIndex = body[4] & 3;
         bcopy(body + 6, fPendingGTK, kGTKBytes);
         gotGTK = true;
      }
      offset += 2 + length;
   }
   if (good && !gotGTK) {
      IOLog("OpenBCM43: no group key in the key data\n");
      good = false;
   }
   if (good && fPendingGTKIndex == 0) {
      IOLog("OpenBCM43: the group key has index 0\n");
      good = false;
   }
   if (good && pairwise && !gotRSN) {
      IOLog("OpenBCM43: no RSN element in message 3\n");
      good = false;
   }
   if (good)
      installGroupKey(fPendingGTK, fPendingGTKIndex, packetNumber);
   bzero(plain, sizeof(plain));
   bzero(fPendingGTK, sizeof(fPendingGTK));
   return good;
}

void OpenBCM43::takeEAPOL(const UInt8 *eapol, UInt32 bytes, bool encrypted)
{
   if (bytes < kEAPOLHeaderBytes + kEAPOLKeyBytes || eapol[1] != kEAPOLTypeKey)
      return;
   UInt32 length = OSReadBigInt16(eapol, 2);
   if (length < kEAPOLKeyBytes || length + kEAPOLHeaderBytes > bytes || length > kEAPOLKeyBytes + kMaxKeyData)
      return;
   UInt32 frameBytes = length + kEAPOLHeaderBytes;
   const UInt8 *key = eapol + kEAPOLHeaderBytes;
   UInt16 info = OSReadBigInt16(key, kKeyInfoOffset), dataBytes = OSReadBigInt16(key, kKeyDataLengthOffset);
   UInt64 replay = OSReadBigInt64(key, kKeyReplayOffset);

   if (key[0] != kEAPOLDescriptor || (info & kKeyInfoVersionMask) != kKeyInfoVersion || (info & kKeyInfoError) ||
         dataBytes > length - kEAPOLKeyBytes || !(info & kKeyInfoAck)) {
      IOLog("OpenBCM43: an EAPOL-Key frame was refused, information 0x%04x\n", info);
      return;
   }
   if (!(info & kKeyInfoMIC)) {
      if (!(info & kKeyInfoPairwise) || (info & (kKeyInfoEncrypted | kKeyInfoSecure)))
         return;
      fMessages++;
      IOLog("OpenBCM43: message 1, information 0x%04x\n", info);
      if (!fHasPMK)
         return;
      if (fPairwiseInstalled && !encrypted) {
         fPlaintextDropped++;
         return;
      }
      if (fPairwiseInstalled) {
         lose("the access point starts a new handshake");
         return;
      }
      if (!fPTKReady || !sameBytes(key + kKeyNonceOffset, fANonce, 32)) {
         bcopy(key + kKeyNonceOffset, fANonce, 32);
         read_random(fSNonce, sizeof(fSNonce));
      }
      cryptoPTK(fPMK, fTarget.bssid, fSPROM.address, fANonce, fSNonce, fPTK);
      fPTKReady = true;
      fReplay = replay;
      fReplayValid = false;
      fEAPOLVersion = eapol[0];
      setState(kStationHandshake);
      fStationTimer->setTimeoutMS(kHandshakeTimeoutMilliseconds);
      sendKeyFrame(kKeyInfoVersion | kKeyInfoPairwise | kKeyInfoMIC, replay, fSNonce, sRSNElement, sRSNBytes, false);
      return;
   }
   if (!fPTKReady) {
      IOLog("OpenBCM43: a key frame came before message 1\n");
      return;
   }
   if (!keyFrameValid(eapol, frameBytes)) {
      IOLog("OpenBCM43: a key frame has a wrong MIC\n");
      return;
   }
   if (fReplayValid && replay <= fReplay) {
      IOLog("OpenBCM43: a key frame is a replay\n");
      return;
   }
   fEAPOLVersion = eapol[0];
   UInt64 packetNumber = 0;
   for (UInt32 i = 0; i < 6; i++)
      packetNumber |= (UInt64)key[kKeyRSCOffset + i] << (8 * i);
   if (info & kKeyInfoPairwise) {
      if ((info & (kKeyInfoInstall | kKeyInfoSecure | kKeyInfoEncrypted)) != (kKeyInfoInstall | kKeyInfoSecure | kKeyInfoEncrypted) ||
            !sameBytes(key + kKeyNonceOffset, fANonce, 32)) {
         IOLog("OpenBCM43: message 3 was refused, information 0x%04x\n", info);
         return;
      }
      if (!fPairwiseInstalled && !takeKeyData(key + kKeyDataOffset, dataBytes, true, packetNumber)) {
         lose("message 3 was refused");
         return;
      }
      fReplay = replay;
      fReplayValid = true;
      if (!sendKeyFrame(kKeyInfoVersion | kKeyInfoPairwise | kKeyInfoMIC | kKeyInfoSecure, replay, 0, 0, 0, encrypted))
         return;
      if (!fPairwiseInstalled) {
         cryptoAESKey(&fPairwise, fPTK + 32);
         fTransmitPN = fReceivePN = fReceiveWindow = 0;
         fPairwiseInstalled = true;
         fJoins++;
         fKeep = true;
         fStationTimer->setTimeoutMS(kMonitorMilliseconds);
         setState(kStationJoined);
         publishStatistics();
         IOLog("OpenBCM43: joined, group key %u\n", fPendingGTKIndex);
         setLinkStatus(kIONetworkLinkValid | kIONetworkLinkActive,
            IONetworkMedium::getMediumWithType(fMediumDictionary, kIOMediumEthernetAuto), 11000000ULL);
      }
      return;
   }
   if (!encrypted || !fPairwiseInstalled || !(info & kKeyInfoSecure) || !(info & kKeyInfoEncrypted)) {
      IOLog("OpenBCM43: a group key frame was refused, information 0x%04x\n", info);
      return;
   }
   if (!takeKeyData(key + kKeyDataOffset, dataBytes, false, packetNumber))
      return;
   fReplay = replay;
   fReplayValid = true;
   fRekeys++;
   sendKeyFrame(kKeyInfoVersion | kKeyInfoMIC | kKeyInfoSecure, replay, 0, 0, 0, true);
   IOLog("OpenBCM43: group key changed to %u\n", fPendingGTKIndex);
}
