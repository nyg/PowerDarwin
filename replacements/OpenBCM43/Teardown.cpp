// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

enum {
   kStopTries = 10
};

bool OpenBCM43::stopReceive(void)
{
   return !fReceiveRing.memory || resetReceiveEngine();
}

bool OpenBCM43::stopTransmit(void)
{
   if (!fTransmitRing.memory)
      return true;
   for (UInt32 i = 0; i < kStopTries; i++) {
      UInt32 state = read32(kTransmitStatus) & kTransmitState;
      if (state == 0 || state == kTransmitStateIdle || state == kTransmitStateStopped)
         break;
      IODelay(1000);
   }
   write32(kTransmitControl, 0);
   for (UInt32 i = 0; i < kStopTries; i++) {
      if (!(read32(kTransmitStatus) & kTransmitState))
         return true;
      IODelay(1000);
   }
   IOLog("OpenBCM43: transmit engine did not stop\n");
   return false;
}

bool OpenBCM43::coreInReset(void)
{
   UInt32 state = read32(kStateTargetLow);

   return state != 0xFFFFFFFF && (state & kStateTargetReset);
}

void OpenBCM43::freeDMA(void)
{
   freeBuffer(&fTransmitRing);
   freeBuffer(&fTransmitBuffers);
   freeBuffer(&fReceiveRing);
   freeBuffer(&fReceiveBuffers);
}

void OpenBCM43::tearDown(void)
{
   bool stopped = false;

   if (!fWirelessOn || !fRegisters)
      return;
   if (fScanTimer)
      fScanTimer->cancelTimeout();
   fScanChannel = 0;
   fTransmitReady = false;
   disableInterrupts();
   if (selectCore(kWirelessCore)) {
      write32(kMACControl, (read32(kMACControl) & ~(kMACMicrocodeRun | kMACOn)) | kMACMicrocodeJump0);
      stopped = stopTransmit();
      stopped = stopReceive() && stopped;
      if (suspendCore(0) && coreInReset())
         stopped = true;
   }
   fPCI->setBusMasterEnable(false);
   fPCI->configRead16(kIOPCIConfigCommand);
   if (stopped) {
      freeDMA();
   } else {
      IOLog("OpenBCM43: the chip's DMA did not stop, its buffers are kept and the chip stays off\n");
      fDMAStuck = true;
   }
   fWirelessOn = false;
}
