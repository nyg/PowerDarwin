// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kCCMPBytes = 8,
   kMICBytes = 8,
   kSNAPBytes = 8,
   kEthernetBytes = 14,
   kMaxEthernet = 1514,
   kProtectedBytes = kManagementHeaderBytes + kCCMPBytes + kSNAPBytes + kMICBytes,
   kRateWindow = 16,
   kRateStale = 128,
   kRefreshEvery = 4,
   kProbeFirst = 16,
   kProbeLast = 128,
   kProbePoor = 8,
   kChanceUnit = 1024,
   kChanceUnknown = 0xFFFFFFFF,
   kCCKSteps = 4,
   kOFDMSteps = 6,
   kStartStep = 3
};

static const UInt8 sSNAP[6] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00 };
static const UInt8 sCCKSteps[kCCKSteps] = { 2, 4, 11, 22 };
static const UInt8 sOFDMSteps[kOFDMSteps] = { 24, 36, 48, 72, 96, 108 };

static UInt32 rateThroughput(const UInt8 *ladder, const UInt32 *chance, UInt32 step)
{
   return ladder[step] * (chance[step] == kChanceUnknown ? kChanceUnit / 2 : chance[step]);
}

static bool announces(const OpenBCM43Beacon *network, UInt8 rate)
{
   for (UInt32 i = 0; i < network->rateCount; i++) {
      if ((network->rates[i] & 0x7F) == rate)
         return true;
   }
   return false;
}

void OpenBCM43::resetRates(void)
{
   fRateCount = 0;
   for (UInt32 i = 0; i < kCCKSteps; i++)
      fRateLadder[fRateCount++] = sCCKSteps[i];
   for (UInt32 i = 0; i < kOFDMSteps && !fTarget.protection; i++) {
      if (announces(&fTarget, sOFDMSteps[i]))
         fRateLadder[fRateCount++] = sOFDMSteps[i];
   }
   for (UInt32 i = 0; i < kRateSteps; i++) {
      fRateChance[i] = kChanceUnknown;
      fRateTries[i] = fRateAcks[i] = fRateMeasured[i] = 0;
   }
   fRateStep = kStartStep;
   fRateClock = fRateFrames = 0;
   fRateProbeEvery = kProbeFirst;
}

bool OpenBCM43::rateStale(UInt32 step)
{
   return fRateClock - fRateMeasured[step] >= kRateStale;
}

UInt32 OpenBCM43::chooseRateStep(void)
{
   fRateClock++;
   if (fRateStep > 0 && rateStale(fRateStep - 1) && !(fRateClock % kRefreshEvery) &&
         rateThroughput(fRateLadder, fRateChance, fRateStep) < fRateLadder[fRateStep - 1] * kChanceUnit)
      return fRateStep - 1;
   UInt32 every = fRateChance[fRateStep] < kChanceUnit / 8 ? (UInt32)kProbePoor : fRateProbeEvery;
   if (fRateStep + 1 >= fRateCount || ++fRateFrames < every)
      return fRateStep;
   fRateFrames = 0;
   UInt32 probe = fRateStep + 1;
   for (UInt32 i = probe + 1; i < fRateCount; i++) {
      if (fRateClock - fRateMeasured[i] > fRateClock - fRateMeasured[probe])
         probe = i;
   }
   return probe;
}

void OpenBCM43::learnRate(UInt32 step, bool acked, UInt32 tries)
{
   if (step >= fRateCount || !tries)
      return;
   fRateTries[step] += tries;
   if (acked)
      fRateAcks[step]++;
   if (fRateTries[step] < kRateWindow)
      return;
   UInt32 chance = fRateAcks[step] * kChanceUnit / fRateTries[step];
   if (fRateChance[step] != kChanceUnknown && !rateStale(step))
      chance = (fRateChance[step] * 3 + chance) / 4;
   fRateChance[step] = chance;
   fRateMeasured[step] = fRateClock;
   fRateTries[step] = fRateAcks[step] = 0;
   UInt32 best = fRateStep > 0 && !fRateChance[fRateStep] ? fRateStep - 1 : fRateStep;
   for (UInt32 i = 0; i < fRateCount; i++) {
      bool beside = i + 1 == fRateStep || i == fRateStep + 1;
      if ((beside || !rateStale(i)) && rateThroughput(fRateLadder, fRateChance, i) > rateThroughput(fRateLadder, fRateChance, best))
         best = i;
   }
   if (best != fRateStep) {
      for (UInt32 i = 0; i < kRateSteps; i++)
         fRateTries[i] = fRateAcks[i] = 0;
      fRateStep = best;
      fRateFrames = 0;
      fRateProbeEvery = kProbeFirst;
   } else if (step > fRateStep && fRateProbeEvery < kProbeLast) {
      fRateProbeEvery *= 2;
   }
}

UInt32 OpenBCM43::fallbackStep(UInt32 step)
{
   if (step >= fRateCount)
      return kRateNone;
   UInt32 best = step > fRateStep ? fRateStep : step;
   for (UInt32 i = 0; i <= step; i++) {
      if (fRateChance[i] != kChanceUnknown && !rateStale(i) &&
            (fRateChance[best] == kChanceUnknown || rateStale(best) || fRateChance[i] >= fRateChance[best]))
         best = i;
   }
   return best;
}

void OpenBCM43::learnReport(UInt32 step, UInt32 fallback, bool acked, UInt32 tries)
{
   if (fallback == step || fallback >= fRateCount || tries <= kFallbackAfterTries) {
      learnRate(step, acked, tries);
      return;
   }
   learnRate(step, false, kFallbackAfterTries);
   learnRate(fallback, acked, tries - kFallbackAfterTries);
}

void OpenBCM43::buildDataHeader(UInt8 *frame, const UInt8 *destination, bool protect)
{
   bzero(frame, kManagementHeaderBytes);
   frame[0] = kDataFrame;
   frame[1] = 0x01 | (protect ? kFrameProtected : 0);
   OSWriteLittleInt16(frame, 2, kACKDuration);
   bcopy(fTarget.bssid, frame + 4, 6);
   bcopy(fSPROM.address, frame + 10, 6);
   bcopy(destination, frame + 16, 6);
}

bool OpenBCM43::sendProtected(const UInt8 *destination, UInt8 typeHigh, UInt8 typeLow, UInt32 payload, UInt32 step)
{
   UInt8 *frame = fFrame, *cipher = frame + kManagementHeaderBytes, *body = cipher + kCCMPBytes, aad[32], nonce[13];

   bcopy(sSNAP, body, 6);
   body[6] = typeHigh;
   body[7] = typeLow;
   buildDataHeader(frame, destination, true);
   fTransmitPN++;
   cipher[0] = fTransmitPN;
   cipher[1] = fTransmitPN >> 8;
   cipher[2] = 0;
   cipher[3] = 0x20;
   cipher[4] = fTransmitPN >> 16;
   cipher[5] = fTransmitPN >> 24;
   cipher[6] = fTransmitPN >> 32;
   cipher[7] = fTransmitPN >> 40;
   UInt32 aadBytes = cryptoCCMPAAD(frame, kManagementHeaderBytes, aad, nonce, fTransmitPN);
   cryptoCCMEncrypt(&fPairwise, nonce, aad, aadBytes, body, kSNAPBytes + payload, body + kSNAPBytes + payload);
   if (step >= fRateCount)
      return sendFrame(frame, kProtectedBytes + payload, kRateManagement);
   UInt32 fallback = fallbackStep(step);
   return sendFrame(frame, kProtectedBytes + payload, fRateLadder[step], step, fRateLadder[fallback], fallback);
}

bool OpenBCM43::sendEAPOL(const UInt8 *eapol, UInt32 bytes, bool protect)
{
   UInt8 *frame = fFrame;

   if (protect) {
      bcopy(eapol, frame + kManagementHeaderBytes + kCCMPBytes + kSNAPBytes, bytes);
      return sendProtected(fTarget.bssid, 0x88, 0x8E, bytes, kRateNone);
   }
   buildDataHeader(frame, fTarget.bssid, false);
   bcopy(sSNAP, frame + kManagementHeaderBytes, 6);
   frame[kManagementHeaderBytes + 6] = 0x88;
   frame[kManagementHeaderBytes + 7] = 0x8E;
   bcopy(eapol, frame + kManagementHeaderBytes + kSNAPBytes, bytes);
   return sendFrame(frame, kManagementHeaderBytes + kSNAPBytes + bytes, kRateManagement);
}

UInt32 OpenBCM43::outputPacket(mbuf_t packet, void *param)
{
   UInt32 bytes = mbuf_pkthdr_len(packet);
   UInt8 ethernet[kEthernetBytes];

   if (fStation != kStationJoined || !fPairwiseInstalled || bytes < kEthernetBytes || bytes > kMaxEthernet || !mayTransmit()) {
      fOutputDropped++;
      fNetworkStats->outputErrors++;
      freePacket(packet);
      return kIOReturnOutputDropped;
   }
   if (fTransmitBusy[fTransmitNext] || fTransmitOutstanding >= kTransmitOutstanding - kTransmitReserved) {
      fOutputStalled = true;
      return kIOReturnOutputStall;
   }
   mbuf_copydata(packet, 0, kEthernetBytes, ethernet);
   UInt32 payload = bytes - kEthernetBytes;
   mbuf_copydata(packet, kEthernetBytes, payload, fFrame + kManagementHeaderBytes + kCCMPBytes + kSNAPBytes);
   bool sent = sendProtected(ethernet, ethernet[12], ethernet[13], payload, chooseRateStep());
   freePacket(packet);
   if (!sent) {
      fOutputDropped++;
      fNetworkStats->outputErrors++;
      return kIOReturnOutputDropped;
   }
   fDataSent++;
   fNetworkStats->outputPackets++;
   return kIOReturnOutputSuccess;
}

void OpenBCM43::countReplay(const UInt8 *frame, bool unicast, UInt64 number)
{
   fReplays++;
   if (!unicast) {
      fGroupReplays++;
      return;
   }
   UInt64 age = fReceivePN - number;
   if (age < 64 && !((fReceiveWindow >> age) & 1)) {
      fOutOfOrder++;
      return;
   }
   fDuplicates++;
   if (frame[1] & kFrameRetry)
      fRetryDuplicates++;
}

void OpenBCM43::takeData(UInt8 *frame, UInt32 length)
{
   UInt32 headerBytes = kManagementHeaderBytes + ((frame[0] & 0x80) ? 2 : 0);
   bool unicast = !(frame[4] & 1);

   if ((frame[1] & 3) != kFrameFromAP || length < headerBytes + kSNAPBytes)
      return;
   if ((frame[1] & kFrameMoreFragments) || (frame[22] & kFrameFragment)) {
      fFragments++;
      return;
   }
   if (unicast ? memcmp(frame + 4, fSPROM.address, 6) != 0 : fPairwiseInstalled && (frame[16 + 5] == fSPROM.address[5]) && !memcmp(frame + 16, fSPROM.address, 6))
      return;
   UInt8 *payload = frame + headerBytes;
   UInt32 bytes = length - headerBytes;
   if (frame[1] & kFrameProtected) {
      UInt8 aad[32], nonce[13];
      if (!fPairwiseInstalled || bytes < kCCMPBytes + kSNAPBytes + kMICBytes || !(payload[3] & 0x20)) {
         fDecryptErrors++;
         fNetworkStats->inputErrors++;
         return;
      }
      UInt8 index = payload[3] >> 6;
      UInt64 number = payload[0] | ((UInt64)payload[1] << 8) | ((UInt64)payload[4] << 16) | ((UInt64)payload[5] << 24) |
         ((UInt64)payload[6] << 32) | ((UInt64)payload[7] << 40);
      const CryptoAES *key = 0;
      UInt64 *last = 0;
      if (unicast && index == 0) {
         key = &fPairwise;
         last = &fReceivePN;
      } else if (!unicast && index >= 1 && index <= 3 && fGroupValid[index]) {
         key = &fGroup[index];
         last = &fGroupPN[index];
      }
      if (!key) {
         fDecryptErrors++;
         fNetworkStats->inputErrors++;
         return;
      }
      if (number <= *last) {
         countReplay(frame, unicast, number);
         return;
      }
      UInt32 textBytes = bytes - kCCMPBytes - kMICBytes;
      UInt32 aadBytes = cryptoCCMPAAD(frame, headerBytes, aad, nonce, number);
      if (!cryptoCCMDecrypt(key, nonce, aad, aadBytes, payload + kCCMPBytes, textBytes, payload + kCCMPBytes + textBytes)) {
         fDecryptErrors++;
         fNetworkStats->inputErrors++;
         return;
      }
      if (unicast) {
         UInt64 step = number - *last;
         fMissing += step - 1;
         fReceiveWindow = step < 64 ? (fReceiveWindow << step) | 1 : 1;
      }
      *last = number;
      payload += kCCMPBytes;
      bytes = textBytes;
   } else if (fPairwiseInstalled && (bytes < kSNAPBytes || memcmp(payload, sSNAP, 6) || payload[6] != 0x88 || payload[7] != 0x8E)) {
      fPlaintextDropped++;
      return;
   }
   if (bytes < kSNAPBytes || memcmp(payload, sSNAP, 6))
      return;
   if (payload[6] == 0x88 && payload[7] == 0x8E) {
      if (unicast && !memcmp(frame + 10, fTarget.bssid, 6))
         takeEAPOL(payload + kSNAPBytes, bytes - kSNAPBytes, frame[1] & kFrameProtected);
      return;
   }
   if (fStation != kStationJoined || !fPairwiseInstalled)
      return;
   UInt32 total = bytes - kSNAPBytes + kEthernetBytes;
   mbuf_t packet = allocatePacket(total);
   if (!packet)
      return;
   UInt8 ethernet[kEthernetBytes];
   bcopy(frame + 4, ethernet, 6);
   bcopy(frame + 16, ethernet + 6, 6);
   ethernet[12] = payload[6];
   ethernet[13] = payload[7];
   if (mbuf_copyback(packet, 0, kEthernetBytes, ethernet, MBUF_DONTWAIT) ||
         mbuf_copyback(packet, kEthernetBytes, bytes - kSNAPBytes, payload + kSNAPBytes, MBUF_DONTWAIT)) {
      freePacket(packet);
      return;
   }
   fDataReceived++;
   fNetworkStats->inputPackets++;
   fInterface->inputPacket(packet, total, IONetworkInterface::kInputOptionQueuePacket);
   fInputQueued = true;
}

void OpenBCM43::flushInput(void)
{
   if (!fInputQueued)
      return;
   fInputQueued = false;
   fInterface->flushInputQueue();
}
