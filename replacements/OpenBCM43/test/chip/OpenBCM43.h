// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_CHIP_TEST_H
#define _OPENBCM43_CHIP_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <libkern/OSByteOrder.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef uint64_t UInt64;
typedef int32_t SInt32;
typedef int8_t SInt8;

#include "Backplane.h"
#include "MAC.h"
#include "DMA.h"
#include "Transmit.h"
#include "PHY.h"
#include "Station.h"

inline void IOLog(const char *, ...) {}
inline void IODelay(unsigned) {}
inline void IOSleep(unsigned) {}
inline void OSSynchronizeIO(void) {}

enum { kIOReturnSuccess = 0, kIODirectionInOut = 3, kIOMemoryPhysicallyContiguous = 16, kIODMACommandOutputHost32 = 1, PAGE_SIZE = 4096,
   kLastPassiveChannel = 11, kTestRingAddress = 0x100000, kTestStatusDepth = 16 };

struct OSObject {};
struct IOInterruptEventSource {
   void enable(void) {}
   void disable(void) {}
};

struct IOBufferMemoryDescriptor {
   UInt8 *bytes;
   static IOBufferMemoryDescriptor *withOptions(int, UInt32 size, int) {
      IOBufferMemoryDescriptor *memory = new IOBufferMemoryDescriptor;
      memory->bytes = (UInt8 *)calloc(1, size);
      return memory;
   }
   void *getBytesNoCopy(void) { return bytes; }
   void release(void) { free(bytes); delete this; }
};

struct IODMACommand {
   enum { kMapped = 0 };
   struct Segment32 { UInt32 fIOVMAddr, fLength; };
   UInt32 size;
   static IODMACommand *withSpecification(int, int, UInt32 size, int, UInt32, int) {
      IODMACommand *command = new IODMACommand;
      command->size = size;
      return command;
   }
   int setMemoryDescriptor(IOBufferMemoryDescriptor *) { return kIOReturnSuccess; }
   int gen32IOVMSegments(UInt64 *, Segment32 *segment, UInt32 *) {
      segment->fIOVMAddr = kTestRingAddress;
      segment->fLength = size;
      return kIOReturnSuccess;
   }
   void clearMemoryDescriptor(void) {}
   void release(void) { delete this; }
};

struct IOPCIDevice {
   UInt32 mask;
   UInt32 configRead32(UInt8) { return mask; }
   void configWrite32(UInt8, UInt32 value) { mask = value; }
   void setBusMasterEnable(bool) {}
};

struct IONetworkStats { UInt32 inputErrors, outputErrors, collisions; };
struct IOBasicOutputQueue { enum { kServiceAsync = 1 }; };
struct IOGatedOutputQueue { void service(int) {} };

struct OpenBCM43Buffer {
   IOBufferMemoryDescriptor *memory;
   IODMACommand *dma;
   UInt8 *bytes;
   UInt32 address, size;
};

struct OpenBCM43SPROM { UInt8 address[6]; UInt8 maxPower; UInt8 idleTSSI; };
struct OpenBCM43Beacon { UInt8 channel; };

struct Chip {
   UInt32 control, reason, dmaReason, receiveIndex, receiveSlot, statuses, taken, touchedOff;
   UInt32 fifo[kTestStatusDepth], transmitIndex, done, pending, mostPending;
   bool gone, deaf, on, samplesCCK;
   UInt16 shared[0x100];
};

class OpenBCM43 {
public:
   Chip chip;
   IOPCIDevice pci;
   IOInterruptEventSource source;
   IONetworkStats stats;
   IOGatedOutputQueue queue;
   UInt32 handled, left, tornDown, learned, learnedStep, learnedFallback, learnedTries, replies;
   bool replyToFrames;
   char why[64];

   IOPCIDevice *fPCI;
   IOInterruptEventSource *fInterruptSource;
   IONetworkStats *fNetworkStats;
   IOGatedOutputQueue *fQueue;
   volatile UInt8 *fRegisters;
   OpenBCM43SPROM fSPROM;
   OpenBCM43Beacon fTarget;
   OpenBCM43Buffer fReceiveRing, fReceiveBuffers, fTransmitRing, fTransmitBuffers;
   UInt32 fReceiveSlot, fReceived, fReceiveErrors, fInterrupts, fStrayInterrupts, fTransmitErrors;
   UInt32 fTransmitNext, fTransmitQueued, fTransmitReports, fTransmitAcked, fTransmitTries, fTransmitRefused, fTransmitStrange, fTransmitOutstanding;
   bool fTransmitBusy[kTransmitFrames], fTransmitUnicast[kTransmitFrames];
   UInt8 fTransmitStep[kTransmitFrames];
   bool fTransmitOFDM[kTransmitFrames];
   UInt8 fTransmitFallback[kTransmitFrames];
   bool fTransmitFallbackOFDM[kTransmitFrames];
   bool fWirelessOn, fTransmitReady, fTransmitBarred, fSwitchOff, fOutputStalled, fPowerTableValid;
   UInt32 fStation, fChannel, fOFDMFrames, fOFDMSent, fUnmeasuredCCK, fUnmeasuredOFDM, fPowerSamples, fOFDMSamples;
   SInt32 fPowerLimit, fLastPower, fLastTSSI, fOFDMPower, fOFDMTSSI, fPowerTable[64];
   UInt16 fIdleTSSI;
   UInt32 fPowerStep, fStepSamplesCCK, fStepSamplesOFDM, attenuations;
   bool fPowerHeld;
   SInt32 fStepCCK, fStepOFDM;
   UInt32 fStepCCKAt, fStepOFDMAt;
   SInt32 fHighestCCK, fHighestOFDM;
   SInt32 fPeakCCK[kPowerSteps], fPeakOFDM[kPowerSteps];
   UInt32 fStrongestAllowed;

   OpenBCM43(void) {
      memset((void *)this, 0, sizeof(*this));
      fPCI = &pci;
      fInterruptSource = &source;
      fNetworkStats = &stats;
      fQueue = &queue;
      fRegisters = (volatile UInt8 *)this;
      fSPROM.address[0] = 2;
      fChannel = fTarget.channel = 2;
      fPowerLimit = 40;
      fStation = kStationJoined;
      fWirelessOn = fTransmitReady = true;
      chip.on = chip.samplesCCK = true;
      chip.control = kMACMicrocodeRun | kMACOn;
      memset(chip.shared, 0x7F, sizeof(chip.shared));
   }
   ~OpenBCM43(void) {
      freeBuffer(&fReceiveRing);
      freeBuffer(&fReceiveBuffers);
      freeBuffer(&fTransmitRing);
      freeBuffer(&fTransmitBuffers);
   }

   bool receiveOne(bool mine, bool ofdm);
   void finish(bool known);
   void report(bool known);
   void push(UInt32 index, UInt32 tries = 1);
   void complete(UInt32 frames);

   UInt32 read32(UInt32 reg) {
      if (!chip.on)
         chip.touchedOff++;
      if (chip.gone)
         return 0xFFFFFFFF;
      if (reg == kMACControl)
         return chip.control;
      if (reg == kInterruptReason)
         return chip.reason | (!(chip.control & kMACOn) && !chip.deaf ? kInterruptMACSuspended : 0);
      if (reg == kDMAReason0)
         return chip.dmaReason;
      if (reg == kDMAReceiveStatus)
         return chip.receiveSlot * kDMADescriptorBytes;
      if (reg == kTransmitStatus0)
         return chip.taken < chip.statuses ? chip.fifo[chip.taken % kTestStatusDepth] : 0;
      if (reg == kTransmitStatus1)
         chip.taken++;
      return 0;
   }
   void write32(UInt32 reg, UInt32 value) {
      if (!chip.on)
         chip.touchedOff++;
      if (reg == kMACControl)
         chip.control = value;
      else if (reg == kInterruptReason)
         chip.reason &= ~value;
      else if (reg == kDMAReason0)
         chip.dmaReason &= ~value;
      else if (reg == kDMAReceiveIndex)
         chip.receiveIndex = value;
      else if (reg == kTransmitIndex) {
         UInt32 slots = kTransmitFrames * 2 * kDMADescriptorBytes;
         chip.pending += (value + slots - chip.transmitIndex) % slots / (2 * kDMADescriptorBytes);
         chip.transmitIndex = value;
         if (chip.pending > chip.mostPending)
            chip.mostPending = chip.pending;
      }
   }
   UInt16 readMemory16(UInt32, UInt32 offset) { return chip.shared[offset / 2]; }
   void writeMemory16(UInt32, UInt32 offset, UInt16 value) { chip.shared[offset / 2] = value; }
   bool selectCore(UInt32) { return true; }
   void setProperty(const char *, UInt64, int) {}
   void learnReport(UInt32 step, UInt32 fallback, bool, UInt32 tries) { learned++; learnedStep = step; learnedFallback = fallback; learnedTries = tries; }
   void flushInput(void) {}
   static SInt32 signalOf(const UInt8 *) { return -50; }
   void handleFrame(const UInt8 *, UInt32, SInt32) {
      handled++;
      if (replyToFrames) {
         UInt8 reply[64];
         memset(reply, 0, sizeof(reply));
         replies += sendFrame(reply, sizeof(reply), 2);
      }
   }
   void leave(const char *reason) {
      if (fStation == kStationIdle)
         return;
      left++;
      strncpy(why, reason, sizeof(why) - 1);
      tearDown();
      fStation = kStationIdle;
   }
   void tearDown(void) {
      if (!fWirelessOn)
         return;
      tornDown++;
      fWirelessOn = fTransmitReady = fSwitchOff = chip.on = false;
   }

   void haltMicrocode(void);
   bool suspendMAC(void);
   void resumeMAC(void);
   void enableInterrupts(void);
   void disableInterrupts(void);
   static void interruptAction(OSObject *owner, IOInterruptEventSource *source, int count);
   void switchOff(const char *why);
   void handleInterrupt(void);
   bool allocateBuffer(OpenBCM43Buffer *buffer, UInt32 size);
   void freeBuffer(OpenBCM43Buffer *buffer);
   void writeReceiveDescriptor(UInt32 slot);
   bool resetReceiveEngine(void);
   bool startReceive(void);
   void offerReceiveSlots(void);
   UInt32 receivePending(void);
   void drainReceive(void);
   void receiveFrame(const UInt8 *buffer);
   void initTransmit(void);
   bool startTransmit(void);
   void writeTransmitDescriptor(UInt32 slot, UInt32 address, UInt32 bytes, UInt32 flags);
   bool mayTransmit(void);
   bool sendFrame(const UInt8 *frame, UInt32 bytes, UInt8 rate, UInt8 step = kRateNone, UInt8 fallbackRate = 0, UInt8 fallbackStep = kRateNone);
   void drainTransmitStatus(void);
   void write16(UInt32, UInt16) {}
   void barTransmission(void);
   bool estimatePower(UInt32 where, SInt32 *quarterDBm, SInt32 *tssi);
   bool takePower(UInt32 where, SInt32 *power, SInt32 *tssi, UInt32 *samples);
   void checkPower(void);
   void barUnmeasured(void);
   void countSent(bool ofdm);
   void countReport(bool ofdm, bool fallbackOFDM, UInt32 tries);
   void countReceived(const UInt8 *buffer, const UInt8 *frame);
   void resetPower(void);
   void holdPower(const char *why);
   void adjustPower(void);
   void setTransmitAttenuation(UInt32, UInt32) { attenuations++; }
};

#define OSDynamicCast(type, object) ((type *)(object))

#endif
