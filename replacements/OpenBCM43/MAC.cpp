// SPDX-License-Identifier: MIT AND BSD-2-Clause AND ISC

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kMicrocodeTries = 20,
   kOldestMicrocode = 0x128,
   kSuspendTries = 400,
   kMaxStrayInterrupts = 1000,
   kMaxTransmitErrors = 8
};

static const UInt8 sNoAddress[6] = { 0, 0, 0, 0, 0, 0 };

bool OpenBCM43::initClocks(void)
{
   if (!selectCore(0))
      return false;
   write32(kChipCommonSystemClock, (read32(kChipCommonSystemClock) & 0xFFFF) | kSystemClockILP1MHz);
   return true;
}

bool OpenBCM43::preparePCICore(void)
{
   for (UInt32 i = 0; i < fCoreCount; i++) {
      if (fCores[i].code != kCorePCI)
         continue;
      if (!selectCore(i))
         return false;
      write32(kPCICoreTranslation2, read32(kPCICoreTranslation2) |
         kPCICorePrefetch | kPCICoreBurst | kPCICoreReadMultiple);
      write32(kPCICoreClockRun, read32(kPCICoreClockRun) | kPCICoreClockRunDisable);
      return true;
   }
   IOLog("OpenBCM43: no PCI core\n");
   return false;
}

void OpenBCM43::setAddressFilter(UInt32 index, const UInt8 *address)
{
   write16(kMACFilterControl, index | kMACFilterSelect);
   for (UInt32 i = 0; i < 6; i += 2)
      write16(kMACFilterData, address[i] | (address[i + 1] << 8));
}

bool OpenBCM43::resetWireless(void)
{
   UInt32 phy = kStateTargetPHYClock | kStateTargetPHYReset | kStateTargetForceClock;

   if (!resetCore(kStateTargetPHYClock | kStateTargetPHYReset | kStateTargetGMode,
         kStateTargetPHYClock | kStateTargetPHYReset | kStateTargetGMode))
      return false;
   IODelay(2000);
   modifyState(kStateTargetLow, kStateTargetForceClock, phy);
   IODelay(2000);
   modifyState(kStateTargetLow, kStateTargetPHYClock, phy);
   IODelay(2000);
   write32(kMACControl, (read32(kMACControl) & ~kMACGMode) | kMACGMode | kMACIHROn);
   return true;
}

void OpenBCM43::selectMemory(UInt32 space, UInt32 offset)
{
   write32(kSharedMemoryControl, (space << 16) | offset);
}

UInt16 OpenBCM43::readMemory16(UInt32 space, UInt32 offset)
{
   if (space == kMemoryShared) {
      selectMemory(space, offset >> 2);
      return read16(offset & 2 ? kSharedMemoryDataHigh : kSharedMemoryData);
   }
   selectMemory(space, offset);
   return read16(kSharedMemoryData);
}

void OpenBCM43::writeMemory16(UInt32 space, UInt32 offset, UInt16 value)
{
   if (space == kMemoryShared) {
      selectMemory(space, offset >> 2);
      write16(offset & 2 ? kSharedMemoryDataHigh : kSharedMemoryData, value);
      return;
   }
   selectMemory(space, offset);
   write16(kSharedMemoryData, value);
}

bool OpenBCM43::loadMicrocode(OSData *microcode)
{
   UInt32 bytes = microcode->getLength();
   const UInt8 *data = (const UInt8 *)microcode->getBytesNoCopy();

   if (bytes < kFirmwareHeaderBytes || data[0] != kFirmwareTypeMicrocode ||
      OSReadBigInt32(data, 4) != bytes - kFirmwareHeaderBytes || (bytes & 3)) {
      IOLog("OpenBCM43: not a microcode file\n");
      return false;
   }
   write32(kMACControl, read32(kMACControl) | kMACMicrocodeJump0);
   for (UInt32 i = 0; i < 64; i++)
      writeMemory16(kMemoryScratch, i, 0);
   for (UInt32 i = 0; i < 4096; i += 2)
      writeMemory16(kMemoryShared, i, 0);
   write32(kSharedMemoryControl, ((kMemoryMicrocode | kMemoryAutoIncrement) << 16));
   for (UInt32 i = kFirmwareHeaderBytes; i < bytes; i += 4) {
      write32(kSharedMemoryData, OSReadBigInt32(data, i));
      IODelay(10);
   }
   write32(kInterruptReason, 0xFFFFFFFF);
   write32(kMACControl, (read32(kMACControl) & ~kMACMicrocodeJump0) | kMACMicrocodeRun);
   bool suspended = false;
   for (UInt32 i = 0; i <= kMicrocodeTries && !suspended; i++) {
      suspended = read32(kInterruptReason) == kInterruptMACSuspended;
      if (!suspended)
         IOSleep(50);
   }
   if (!suspended) {
      IOLog("OpenBCM43: the microcode does not start (reason 0x%08x)\n", (unsigned)read32(kInterruptReason));
      return false;
   }
   read32(kInterruptReason);
   fMicrocodeRevision = readMemory16(kMemoryShared, kSharedMicrocodeRevision);
   fMicrocodePatch = readMemory16(kMemoryShared, kSharedMicrocodePatch);
   UInt16 date = readMemory16(kMemoryShared, kSharedMicrocodeDate);
   if (fMicrocodeRevision <= kOldestMicrocode) {
      IOLog("OpenBCM43: microcode revision 0x%x is too old\n", fMicrocodeRevision);
      return false;
   }
   if (!waitsLong())
      IOLog("OpenBCM43: microcode revision %u, patch %u, date 0x%04x, time 0x%04x, capabilities 0x%04x%s\n",
         fMicrocodeRevision, fMicrocodePatch, date,
         readMemory16(kMemoryShared, kSharedMicrocodeTime), readMemory16(kMemoryShared, kSharedCapabilities),
         date == kMicrocodeDateOpen ? ", open" : "");
   return true;
}

bool OpenBCM43::writeInitialValues(OSData *values)
{
   UInt32 bytes = values->getLength();
   const UInt8 *data = (const UInt8 *)values->getBytesNoCopy();

   if (bytes < kFirmwareHeaderBytes || data[0] != kFirmwareTypeInitialValues) {
      IOLog("OpenBCM43: not an initial values file\n");
      return false;
   }
   UInt32 count = OSReadBigInt32(data, 4), offset = kFirmwareHeaderBytes;
   for (UInt32 i = 0; i < count; i++) {
      if (offset + 2 > bytes)
         return false;
      UInt16 head = OSReadBigInt16(data, offset);
      offset += 2;
      if ((head & 0x7FFF) >= 0x1000 || offset + (head & 0x8000 ? 4 : 2) > bytes)
         return false;
      if (head & 0x8000) {
         write32(head & 0x7FFF, OSReadBigInt32(data, offset));
         offset += 4;
      } else {
         write16(head & 0x7FFF, OSReadBigInt16(data, offset));
         offset += 2;
      }
   }
   return offset == bytes;
}

bool OpenBCM43::bringUp(OSData *microcode, OSData *values, OSData *bandValues)
{
   if (!initClocks() || !preparePCICore() || !selectCore(kWirelessCore))
      return false;
   fWirelessOn = true;
   if (!resetWireless())
      return false;
   UInt16 phy = read16(kPHYVersion);
   write16(kRadioControl, kRadioControlID);
   UInt16 low = read16(kRadioDataLow);
   write16(kRadioControl, kRadioControlID);
   UInt32 radio = low | ((UInt32)read16(kRadioDataHigh) << 16);
   if (!waitsLong())
      IOLog("OpenBCM43: PHY version 0x%04x, radio 0x%08x\n", phy, (unsigned)radio);
   if (phy != kPHYVersionKnown || radio != kRadioKnown) {
      IOLog("OpenBCM43: PHY 0x%04x or radio 0x%08x is not handled\n", phy, (unsigned)radio);
      return false;
   }
   write32(kMACControl, kMACIHROn | kMACSharedMemoryOn | kMACStation | kMACGMode);
   if (!loadMicrocode(microcode))
      return false;
   write32(kMACControl, read32(kMACControl) & ~kMACGPIOMask);
   write16(kGPIOMask, read16(kGPIOMask) | 0xF);
   if (!writeInitialValues(values) || (bandValues && !writeInitialValues(bandValues))) {
      IOLog("OpenBCM43: initial values refused\n");
      return false;
   }
   fTransmitReady = false;
   initPHY(fTransmitWanted ? fStartChannel : 1);
   initMAC();
   if (fTransmitWanted) {
      initTransmit();
      if (!calibrateTransmit() || !startTransmit())
         return false;
      switchChannel(fStartChannel);
      fTransmitReady = true;
   }
   if (!startReceive())
      return false;
   resumeMAC();
   return true;
}

void OpenBCM43::suspendMAC(void)
{
   write32(kMACControl, (read32(kMACControl) | kMACAwake) & ~kMACHardwarePowerSave);
   write32(kMACControl, read32(kMACControl) & ~kMACOn);
   read32(kMACControl);
   for (UInt32 i = 0; i < kSuspendTries; i++) {
      if (read32(kInterruptReason) & kInterruptMACSuspended)
         return;
      IODelay(100);
   }
   IOLog("OpenBCM43: the MAC does not suspend\n");
}

void OpenBCM43::resumeMAC(void)
{
   write32(kMACControl, read32(kMACControl) | kMACOn);
   write32(kInterruptReason, kInterruptMACSuspended);
   read32(kMACControl);
   read32(kInterruptReason);
   write32(kMACControl, (read32(kMACControl) | kMACAwake) & ~kMACHardwarePowerSave);
}

void OpenBCM43::enableInterrupts(void)
{
   for (UInt32 i = 0; i < kDMAEngines; i++)
      write32(kDMAMask0 + i * kDMAReasonStep, kDMAReasonErrors | (i == 0 ? kDMAReasonReceived : 0));
   while (read32(kTransmitStatus0) & kTransmitStatusValid)
      read32(kTransmitStatus1);
   write32(kInterruptReason, 0xFFFFFFFF);
   fInterruptSource->enable();
   fPCI->configWrite32(kConfigInterruptMask,
      fPCI->configRead32(kConfigInterruptMask) | (1 << (kConfigInterruptCoreShift + kWirelessCore)));
   write32(kInterruptMask, kInterruptsWanted);
}

void OpenBCM43::disableInterrupts(void)
{
   if (fRegisters && fWirelessOn && selectCore(kWirelessCore)) {
      write32(kInterruptMask, 0);
      read32(kInterruptMask);
   }
   fPCI->configWrite32(kConfigInterruptMask,
      fPCI->configRead32(kConfigInterruptMask) & ~(1 << (kConfigInterruptCoreShift + kWirelessCore)));
   if (fInterruptSource)
      fInterruptSource->disable();
}

void OpenBCM43::interruptAction(OSObject *owner, IOInterruptEventSource *source, int count)
{
   OpenBCM43 *self = OSDynamicCast(OpenBCM43, owner);

   if (self)
      self->handleInterrupt();
}

void OpenBCM43::handleInterrupt(void)
{
   if (!fWirelessOn)
      return;
   UInt32 reason = read32(kInterruptReason);
   UInt32 cause = reason == 0xFFFFFFFF ? 0 : reason & kInterruptsWanted;
   if (!cause) {
      if (++fStrayInterrupts >= kMaxStrayInterrupts) {
         IOLog("OpenBCM43: too many stray interrupts (0x%08x), interrupts off\n", (unsigned)reason);
         disableInterrupts();
      }
      return;
   }
   fInterrupts++;
   UInt32 errors = 0, received = 0;
   for (UInt32 i = 0; i < kDMAEngines; i++) {
      UInt32 dma = read32(kDMAReason0 + i * kDMAReasonStep) & (kDMAReasonErrors | kDMAReasonReceived);
      if (!dma)
         continue;
      write32(kDMAReason0 + i * kDMAReasonStep, dma);
      errors |= dma & kDMAReasonErrors;
      if (i == 0)
         received = dma & kDMAReasonReceived;
   }
   write32(kInterruptReason, cause);
   if (errors) {
      IOLog("OpenBCM43: DMA error 0x%08x, the chip is off\n", (unsigned)errors);
      fTransmitReady = false;
      fTransmitBarred = true;
      leave("a DMA error");
      tearDown();
      return;
   }
   if (cause & (kInterruptMACTransmitError | kInterruptPHYTransmitError)) {
      IOLog("OpenBCM43: transmit error 0x%08x\n", (unsigned)cause);
      if (++fTransmitErrors >= kMaxTransmitErrors && fTransmitReady) {
         IOLog("OpenBCM43: too many transmit errors, transmission off\n");
         fTransmitReady = false;
         fTransmitBarred = true;
      }
   }
   if (cause & kInterruptTransmitted)
      drainTransmitStatus();
   if (received && fWirelessOn)
      drainReceive();
}

void OpenBCM43::initMAC(void)
{
   writeMemory16(kMemoryShared, kSharedCoreRevision, fCores[kWirelessCore].revision);
   write32(kMACReceiveLazy, 0x01000000);
   write32(kMACControl, read32(kMACControl) & ~kMACStation);
   write32(kMACControl, read32(kMACControl) | kMACStation);
   writeMemory16(kMemoryShared, 0x74, 0);
   write32(kMACControl, (read32(kMACControl) & ~(kMACAccessPoint | kMACPassControl | kMACPassBadPLCP | kMACPassBadFCS)) |
      kMACBeaconPromiscuous | kMACPromiscuous);
   write16(kMACCFPPreTBTT, 50);
   write32(kMACTimeHigh, 0x80000000);
   write32(kMACTimeConfigStart, 0x02000000);
   writeHostFlags(readHostFlags() | kHostFlagSymbolWorkaround);
   writeMemory16(kMemoryShared, kSharedShortRetryFallback, 3);
   writeMemory16(kMemoryShared, kSharedLongRetryFallback, 2);
   writeMemory16(kMemoryShared, kSharedProbeResponseTime, 1);
   setAddressFilter(kMACFilterSelf, sNoAddress);
   setAddressFilter(kMACFilterBSSID, sNoAddress);
}

void OpenBCM43::tearDown(void)
{
   if (!fWirelessOn || !fRegisters)
      return;
   if (fScanTimer)
      fScanTimer->cancelTimeout();
   fScanChannel = 0;
   fTransmitReady = false;
   disableInterrupts();
   if (selectCore(kWirelessCore)) {
      write32(kMACControl, (read32(kMACControl) & ~(kMACMicrocodeRun | kMACOn)) | kMACMicrocodeJump0);
      stopTransmit();
      stopReceive();
      suspendCore(0);
   }
   fWirelessOn = false;
}
