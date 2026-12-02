// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_TEARDOWN_TEST_H
#define _OPENBCM43_TEARDOWN_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;

#include "Backplane.h"
#include "MAC.h"
#include "DMA.h"
#include "Transmit.h"

inline void IOLog(const char *, ...) {}
inline void IODelay(unsigned) {}

enum { kIOPCIConfigCommand = 4, kIOPCICommandBusMaster = 4 };

struct Chip {
   bool gone, receiveRuns, transmitRuns, receiveStuck, transmitStuck, coreStuck, unselectable;
   bool inReset, busMaster;
   char events[256];

   void note(const char *event) { strncat(events, event, sizeof(events) - strlen(events) - 1); }
};

struct IOPCIDevice {
   Chip *chip;
   void setBusMasterEnable(bool on) { chip->busMaster = on; chip->note(on ? "master " : "unmaster "); }
   UInt16 configRead16(UInt8) { chip->note("flush "); return 0; }
};

struct IOTimerEventSource { void cancelTimeout(void) {} };

struct OpenBCM43Buffer {
   void *memory;
};

class OpenBCM43 {
public:
   Chip chip;
   IOPCIDevice pci;
   IOTimerEventSource timer;
   IOPCIDevice *fPCI;
   IOTimerEventSource *fScanTimer;
   volatile UInt8 *fRegisters;
   OpenBCM43Buffer fReceiveRing, fReceiveBuffers, fTransmitRing, fTransmitBuffers;
   bool fWirelessOn, fTransmitReady, fSwitchOff, fDMAStuck;
   UInt32 fScanChannel;
   UInt32 freed;
   bool freedWhileLive;

   OpenBCM43(void) {
      memset((void *)this, 0, sizeof(*this));
      pci.chip = &chip;
      fPCI = &pci;
      fScanTimer = &timer;
      fRegisters = (volatile UInt8 *)this;
      fReceiveRing.memory = fReceiveBuffers.memory = fTransmitRing.memory = fTransmitBuffers.memory = this;
      fWirelessOn = fTransmitReady = fSwitchOff = true;
      chip.busMaster = chip.receiveRuns = chip.transmitRuns = true;
   }

   bool selectCore(UInt32) { return !chip.unselectable; }
   void disableInterrupts(void) {}
   void haltMicrocode(void) { chip.note("halt "); }
   UInt32 read32(UInt32 reg) {
      if (chip.gone)
         return 0xFFFFFFFF;
      if (reg == kDMAReceiveStatus)
         return chip.receiveRuns && !chip.inReset ? 0x1000 : 0;
      if (reg == kTransmitStatus)
         return chip.transmitRuns && !chip.inReset ? 0x1000 : 0;
      if (reg == kStateTargetLow)
         return chip.inReset ? kStateTargetReset : kStateTargetClock;
      return 0;
   }
   void write32(UInt32 reg, UInt32 value) {
      if (reg == kDMAReceiveControl && !value && !chip.receiveStuck)
         chip.receiveRuns = false;
      if (reg == kTransmitControl && !value && !chip.transmitStuck)
         chip.transmitRuns = false;
   }
   bool suspendCore(UInt32) {
      if (chip.gone)
         return true;
      if (chip.coreStuck)
         return false;
      chip.inReset = true;
      chip.note("reset ");
      return true;
   }
   bool resetReceiveEngine(void) {
      write32(kDMAReceiveControl, 0);
      return !(read32(kDMAReceiveStatus) & kDMAReceiveState);
   }
   void freeBuffer(OpenBCM43Buffer *buffer) {
      bool engineLive = (chip.receiveRuns || chip.transmitRuns) && !chip.inReset;
      if (buffer->memory && (engineLive || chip.gone || chip.unselectable || chip.busMaster))
         freedWhileLive = true;
      if (buffer->memory)
         freed++;
      buffer->memory = 0;
      chip.note("free ");
   }

   bool stopTransmit(void);
   bool stopReceive(void);
   bool coreInReset(void);
   void freeDMA(void);
   void tearDown(void);
};

#endif
