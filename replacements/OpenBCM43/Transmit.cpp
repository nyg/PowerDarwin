// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kStopTries = 10,
   kTSSIUnset = 0x7F
};

static const UInt8 sCCKRates[4][2] = { { 2, 0x0A }, { 4, 0x14 }, { 11, 0x37 }, { 22, 0x6E } };
static const UInt8 sOFDMRates[8][2] = { { 12, 0xB }, { 18, 0xF }, { 24, 0xA }, { 36, 0xE }, { 48, 0x9 }, { 72, 0xD }, { 96, 0x8 }, { 108, 0xC } };

static UInt8 rateCode(UInt8 rate, bool *ofdm)
{
   for (UInt32 i = 0; i < 4; i++) {
      if (sCCKRates[i][0] == rate) {
         *ofdm = false;
         return sCCKRates[i][1];
      }
   }
   for (UInt32 i = 0; i < 8; i++) {
      if (sOFDMRates[i][0] == rate) {
         *ofdm = true;
         return sOFDMRates[i][1];
      }
   }
   *ofdm = false;
   return sCCKRates[0][1];
}

static void writePLCP(UInt8 *plcp, UInt32 bytes, UInt8 rate)
{
   bool ofdm;
   UInt8 code = rateCode(rate, &ofdm);

   if (ofdm) {
      OSWriteLittleInt32(plcp, 0, code | (bytes << 5));
      return;
   }
   UInt32 length = bytes * 16 / rate;
   plcp[0] = code;
   plcp[1] = 0x04;
   if (bytes * 16 % rate) {
      length++;
      if (rate == 22 && bytes * 8 % 11 < 4)
         plcp[1] = 0x84;
   }
   OSWriteLittleInt16(plcp, 2, length);
}

void OpenBCM43::initTransmit(void)
{
   UInt16 control = 0xFC00 | kTransmitPHYAntennaAuto;

   for (UInt32 i = 0; i < 8; i++) {
      UInt32 offset = kSharedOFDMRates + (sOFDMRates[i][1] & 0xF) * 2;
      if (i != 1)
         writeMemory16(kMemoryShared, offset + 0x20, readMemory16(kMemoryShared, offset));
   }
   for (UInt32 i = 0; i < 4; i++) {
      UInt32 offset = kSharedCCKRates + (sCCKRates[i][1] & 0xF) * 2;
      writeMemory16(kMemoryShared, offset + 0x20, readMemory16(kMemoryShared, offset));
   }
   writeMemory16(kMemoryShared, kSharedBeaconPHYControl, control);
   writeMemory16(kMemoryShared, kSharedACKPHYControl, control);
   writeMemory16(kMemoryShared, kSharedProbePHYControl, control);
   writeMemory16(kMemoryScratch, kScratchShortRetry, 7);
   writeMemory16(kMemoryScratch, kScratchLongRetry, 4);
   writeMemory16(kMemoryScratch, kScratchMinimumWindow, 0xF);
   writeMemory16(kMemoryScratch, kScratchMaximumWindow, 0x3FF);
   write16(kMACKeyCount, 50);
}

bool OpenBCM43::startTransmit(void)
{
   if (!allocateBuffer(&fTransmitRing, kTransmitSlots * kDMADescriptorBytes) ||
         !allocateBuffer(&fTransmitBuffers, kTransmitFrames * kTransmitFrameBytes)) {
      IOLog("OpenBCM43: no transmit memory\n");
      return false;
   }
   fTransmitNext = 0;
   bzero(fTransmitBusy, sizeof(fTransmitBusy));
   UInt32 ring = fTransmitRing.address;
   write32(kTransmitControl, kTransmitEnable | kDMAParityDisable | ((ring >> 30) << kDMAAddressExtensionShift));
   write32(kTransmitRing, (ring & kDMAAddressMask) | kDMAClientWindow);
   return true;
}

void OpenBCM43::stopTransmit(void)
{
   if (!fRegisters)
      return;
   if (fTransmitRing.memory) {
      for (UInt32 i = 0; i < kStopTries; i++) {
         UInt32 state = read32(kTransmitStatus) & kTransmitState;
         if (state == 0 || state == kTransmitStateIdle || state == kTransmitStateStopped)
            break;
         IODelay(1000);
      }
      write32(kTransmitControl, 0);
      for (UInt32 i = 0; i < kStopTries && (read32(kTransmitStatus) & kTransmitState); i++)
         IODelay(1000);
   }
   freeBuffer(&fTransmitRing);
   freeBuffer(&fTransmitBuffers);
}

void OpenBCM43::writeTransmitDescriptor(UInt32 slot, UInt32 address, UInt32 bytes, UInt32 flags)
{
   UInt32 control = flags | (bytes & 0x1FFF) | ((address >> 30) << kDMAAddressExtensionShift);

   if (slot == kTransmitSlots - 1)
      control |= kDMADescriptorEnd;
   OSWriteLittleInt32(fTransmitRing.bytes, slot * kDMADescriptorBytes, control);
   OSWriteLittleInt32(fTransmitRing.bytes, slot * kDMADescriptorBytes + 4, (address & kDMAAddressMask) | kDMAClientWindow);
}

bool OpenBCM43::mayTransmit(void)
{
   return fWirelessOn && fTransmitReady && fChannel >= 1 && fChannel <= kLastPassiveChannel && fChannel == fTarget.channel;
}

bool OpenBCM43::sendFrame(const UInt8 *frame, UInt32 bytes, UInt8 rate)
{
   UInt32 index = fTransmitNext;

   if (!mayTransmit() || bytes < 24 || bytes > kTransmitMaxBody || fTransmitBusy[index]) {
      fTransmitRefused++;
      return false;
   }
   bool ofdm, unicast = !(frame[4] & 1);
   UInt8 code = rateCode(rate, &ofdm);
   UInt8 *header = fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   UInt32 address = fTransmitBuffers.address + index * kTransmitFrameBytes;

   bzero(header, kTransmitHeaderBytes);
   bcopy(frame, header + kTransmitBodyOffset, bytes);
   OSWriteLittleInt32(header, kHeaderMACControl,
      kTransmitMACStart | kTransmitMACSequence | (unicast ? kTransmitMACAck : 0));
   bcopy(frame, header + kHeaderFrameControl, 2);
   OSWriteLittleInt16(header, kHeaderPHYControl, kTransmitPHYAntennaAuto | (ofdm ? kTransmitPHYOFDM : 0));
   header[kHeaderPHYRate] = code;
   header[kHeaderFrameTypes] = ofdm ? 1 : 0;
   header[kHeaderChannel] = fChannel;
   bcopy(frame + 4, header + kHeaderReceiver, 6);
   writePLCP(header + kHeaderFallbackPLCP, bytes + 4, rate);
   bcopy(frame + 2, header + kHeaderFallbackDuration, 2);
   OSWriteLittleInt16(header, kHeaderCookie, ((kTransmitEngine + 1) << 12) | (index * 2 + 1));
   writePLCP(header + kHeaderPLCP, bytes + 4, rate);

   writeTransmitDescriptor(index * 2, address, kTransmitHeaderBytes, kTransmitFrameStart);
   writeTransmitDescriptor(index * 2 + 1, address + kTransmitBodyOffset, bytes, kTransmitFrameEnd | kTransmitInterrupt);
   OSSynchronizeIO();
   fTransmitBusy[index] = true;
   fTransmitUnicast[index] = unicast;
   fTransmitNext = (index + 1) % kTransmitFrames;
   fTransmitQueued++;
   write32(kTransmitIndex, fTransmitNext * 2 * kDMADescriptorBytes);
   return true;
}

void OpenBCM43::drainTransmitStatus(void)
{
   for (UInt32 i = 0; i < kTransmitFrames * 2; i++) {
      UInt32 status = read32(kTransmitStatus0);
      if (!(status & kTransmitStatusValid)) {
         if (fOutputStalled) {
            fOutputStalled = false;
            fQueue->service(IOBasicOutputQueue::kServiceAsync);
         }
         return;
      }
      read32(kTransmitStatus1);
      UInt32 cookie = status >> 16, index = (cookie & 0xFFF) / 2;
      fTransmitReports++;
      if ((cookie >> 12) != kTransmitEngine + 1 || index >= kTransmitFrames || !fTransmitBusy[index]) {
         fTransmitStrange++;
         continue;
      }
      fTransmitBusy[index] = false;
      if (status & kTransmitStatusAcked)
         fTransmitAcked++;
      else if (fTransmitUnicast[index])
         fNetworkStats->outputErrors++;
      if (((status >> 12) & 0xF) > 1)
         fNetworkStats->collisions += ((status >> 12) & 0xF) - 1;
      fTransmitTries += (status >> 12) & 0xF;
      if (fStation == kStationJoined)
         learnRate((status & kTransmitStatusAcked) != 0, (status >> 12) & 0xF);
      checkPower();
   }
}

bool OpenBCM43::estimatePower(SInt32 *quarterDBm, SInt32 *tssi)
{
   UInt16 low = readMemory16(kMemoryShared, kSharedTSSICCK), high = readMemory16(kMemoryShared, kSharedTSSICCK + 2);
   UInt8 samples[4] = { low & 0xFF, low >> 8, high & 0xFF, high >> 8 };
   SInt32 sum = 2;

   for (UInt32 i = 0; i < 4; i++) {
      if (samples[i] == 0 || samples[i] == kTSSIUnset)
         return false;
      sum += samples[i];
   }
   *tssi = sum / 4;
   SInt32 index = (SInt32)fSPROM.idleTSSI - (SInt32)fIdleTSSI + *tssi;
   if (index < 0)
      index = 0;
   if (index > 63)
      index = 63;
   *quarterDBm = fPowerTable[index];
   return true;
}

void OpenBCM43::checkPower(void)
{
   SInt32 power, tssi;

   if (!estimatePower(&power, &tssi))
      return;
   writeMemory16(kMemoryShared, kSharedTSSICCK, 0x7F7F);
   writeMemory16(kMemoryShared, kSharedTSSICCK + 2, 0x7F7F);
   fPowerSamples++;
   fLastPower = power;
   fLastTSSI = tssi;
   setProperty("Transmit Power Estimate", (UInt64)(UInt32)power, 32);
   if (power > fPowerLimit) {
      IOLog("OpenBCM43: estimated power %d quarter dBm is above the limit, transmission off\n", (int)power);
      fTransmitReady = false;
      fTransmitBarred = true;
   }
}
