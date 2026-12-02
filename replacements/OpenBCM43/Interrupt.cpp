// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

enum {
   kSuspendTries = 400,
   kMaxStrayInterrupts = 1000,
   kMaxTransmitErrors = 8
};

void OpenBCM43::haltMicrocode(void)
{
   write32(kMACControl, (read32(kMACControl) & ~(kMACMicrocodeRun | kMACOn)) | kMACMicrocodeJump0);
}

bool OpenBCM43::suspendMAC(void)
{
   write32(kMACControl, (read32(kMACControl) | kMACAwake) & ~kMACHardwarePowerSave);
   write32(kMACControl, read32(kMACControl) & ~kMACOn);
   read32(kMACControl);
   for (UInt32 i = 0; i < kSuspendTries; i++) {
      UInt32 reason = read32(kInterruptReason);
      if (reason == 0xFFFFFFFF)
         break;
      if (reason & kInterruptMACSuspended)
         return true;
      IODelay(100);
   }
   IOLog("OpenBCM43: the MAC does not suspend\n");
   return false;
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

void OpenBCM43::switchOff(const char *why)
{
   IOLog("OpenBCM43: %s, the chip is off\n", why);
   fTransmitReady = false;
   fTransmitBarred = true;
   leave(why);
   tearDown();
}

void OpenBCM43::handleInterrupt(void)
{
   if (!fWirelessOn)
      return;
   UInt32 reason = read32(kInterruptReason);
   UInt32 cause = reason == 0xFFFFFFFF ? 0 : reason & kInterruptsWanted;
   if (!cause) {
      if (++fStrayInterrupts >= kMaxStrayInterrupts)
         switchOff("too many stray interrupts");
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
      IOLog("OpenBCM43: DMA error 0x%08x\n", (unsigned)errors);
      switchOff("a DMA error");
      return;
   }
   if (cause & (kInterruptMACTransmitError | kInterruptPHYTransmitError)) {
      IOLog("OpenBCM43: transmit error 0x%08x\n", (unsigned)cause);
      if (++fTransmitErrors >= kMaxTransmitErrors && fTransmitReady) {
         IOLog("OpenBCM43: too many transmit errors, transmission off\n");
         barTransmission();
      }
   }
   if (cause & kInterruptTransmitted)
      drainTransmitStatus();
   if (received && fWirelessOn && !fSwitchOff)
      drainReceive();
   if (fSwitchOff)
      switchOff("transmission is off");
}
