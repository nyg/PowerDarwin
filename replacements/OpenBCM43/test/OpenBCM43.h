// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_TEST_H
#define _OPENBCM43_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libkern/OSByteOrder.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef uint64_t UInt64;
typedef int32_t SInt32;
typedef int8_t SInt8;

#include "Crypto.h"
#include "MAC.h"
#include "DMA.h"
#include "PHY.h"
#include "Transmit.h"
#include "Station.h"
#include "Supplicant.h"

typedef int IOReturn;
enum { kIOReturnSuccess = 0, kIOReturnOutputSuccess = 0, kIOReturnOutputDropped = 1, kIOReturnOutputStall = 2,
   kIOReturnNotReady = 3, kIOReturnBusy = 4, kIOReturnBadArgument = 5, kIOReturnIOError = 6, kIOReturnNoMemory = 7 };
enum { kIONetworkLinkValid = 1, kIONetworkLinkActive = 2, kIOMediumEthernetAuto = 3 };
enum { MBUF_DONTWAIT = 0 };
enum { kRecordedBeacons = 64, kLastPassiveChannel = 11 };

struct OSObject { int kind; };
template <class T> T *stubCast(OSObject *object) { return object && object->kind == T::kKind ? (T *)object : 0; }
#define OSDynamicCast(type, object) stubCast<type>(object)

struct OSBoolean : OSObject { enum { kKind = 1 }; };
extern OSBoolean gTrue, gFalse;
#define kOSBooleanTrue (&gTrue)
#define kOSBooleanFalse (&gFalse)

struct OSData : OSObject {
   enum { kKind = 2 };
   static int live, failAt;
   UInt8 *bytes;
   UInt32 length;
   OSData(void) : bytes(0), length(0) { kind = kKind; }
   OSData(const void *data, UInt32 size) : bytes(size ? new UInt8[size] : 0), length(size) { kind = kKind; if (size) memcpy(bytes, data, size); }
   ~OSData(void) { delete[] bytes; }
   void set(const void *data, UInt32 size) { UInt8 *old = bytes; bytes = size ? new UInt8[size] : 0; if (size) memcpy(bytes, data, size); delete[] old; length = size; }
   void cut(UInt32 size) { set(bytes, size); }
   static OSData *withData(OSData *other) {
      if (failAt && --failAt == 0)
         return 0;
      live++;
      return new OSData(other->bytes, other->length);
   }
   UInt32 getLength(void) { return length; }
   const void *getBytesNoCopy(void) { return bytes; }
   void release(void) { live--; delete this; }
private:
   OSData(const OSData &);
   OSData &operator=(const OSData &);
};

struct OSDictionary : OSObject {
   enum { kKind = 3 };
   const char *keys[8];
   OSObject *values[8];
   int used;
   OSDictionary(void) { kind = kKind; used = 0; }
   OSDictionary &set(const char *key, OSObject *value) { keys[used] = key; values[used++] = value; return *this; }
   OSObject *getObject(const char *key) {
      for (int i = 0; i < used; i++) {
         if (!strcmp(keys[i], key))
            return values[i];
      }
      return 0;
   }
};

struct mbuf_stub {
   UInt8 bytes[4096];
   UInt32 length;
};
typedef mbuf_stub *mbuf_t;

inline UInt32 mbuf_pkthdr_len(mbuf_t m) { return m->length; }
inline int mbuf_copydata(mbuf_t m, UInt32 offset, UInt32 bytes, void *out) { memcpy(out, m->bytes + offset, bytes); return 0; }
inline int mbuf_copyback(mbuf_t m, UInt32 offset, UInt32 bytes, const void *in, int) { memcpy(m->bytes + offset, in, bytes); m->length = offset + bytes > m->length ? offset + bytes : m->length; return 0; }

inline void read_random(void *out, unsigned bytes) { static UInt8 n = 1; UInt8 *p = (UInt8 *)out; while (bytes--) *p++ = n += 7; }
extern unsigned gLogLines;
inline void IOLog(const char *, ...) { gLogLines++; }
inline void IOSleep(unsigned) {}
inline void IODelay(unsigned) {}

struct IOTimerEventSource {
   bool armed;
   UInt32 timeout;
   void setTimeoutMS(UInt32 ms) { timeout = ms; armed = true; }
   void cancelTimeout(void) { armed = false; }
};

struct IONetworkStats {
   UInt32 inputPackets, inputErrors, outputPackets, outputErrors, collisions;
};

struct IONetworkInterface {
   enum { kInputOptionQueuePacket = 1 };
   UInt8 last[4096];
   UInt32 lastBytes, packets;
   int inputPacket(mbuf_t m, UInt32 bytes, int) { memcpy(last, m->bytes, bytes); lastBytes = bytes; packets++; return 0; }
   void flushInputQueue(void) {}
};

struct IONetworkMedium {
   static IONetworkMedium *getMediumWithType(void *, int) { return 0; }
};

extern const UInt8 sRSNElement[22];
extern const UInt32 sRSNBytes;

@BEACON@
struct OpenBCM43SPROM { UInt8 address[6]; UInt8 maxPower; UInt8 idleTSSI; };

class OpenBCM43 : public OSObject {
public:
   enum { kKind = 0 };
   OpenBCM43(void) { memset((void *)this, 0, sizeof(*this)); }

   UInt8 sent[16][2400];
   UInt8 lastRate, lastStep, lastFallbackRate, lastFallback;
   UInt32 sentBytes[16], sentCount, linkActive, linkChanges, powerUps, tearDowns, channelSwitches, published;
   bool powerFails, transmitFails, suspendFails, firmwareLoaded;
   UInt32 suspends, halts, writes32, writes16, lastRegister, lastValue, attenuations, lastBaseband, lastRadio, slotValue, slotWrites;
   UInt8 stubFirmware[sizeof(OSData)];
   UInt16 shared[0x80];
   IOTimerEventSource stubTimer, stubScanTimer;
   IONetworkInterface stubInterface;
   IONetworkStats stubStats;
   char lastState[32];

   OpenBCM43SPROM fSPROM;
   OpenBCM43Beacon fTarget, fRecorded[kRecordedBeacons];
   IOTimerEventSource *fStationTimer, *fScanTimer;
   IONetworkInterface *fInterface;
   IONetworkStats *fNetworkStats;
   void *fMediumDictionary;
   OSData *fMicrocode, *fValues, *fBandValues;
   UInt32 fStation, fTries, fMessages, fWaitSeconds, fJoinedSeconds, fSilentSeconds, fTargetBeacons, fTargetBeaconsSeen, fJoins, fLosses;
   SInt32 fSignal, fPowerLimit, fLastPower, fLastTSSI, fOFDMPower, fOFDMTSSI, fPowerTable[64];
   UInt16 fIdleTSSI;
   UInt32 fPowerStep, fStepSamplesCCK, fStepSamplesOFDM;
   bool fPowerHeld;
   SInt32 fStepCCK, fStepOFDM;
   UInt32 fStepCCKAt, fStepOFDMAt;
   SInt32 fHighestCCK, fHighestOFDM;
   SInt32 fPeakCCK[kPowerSteps], fPeakOFDM[kPowerSteps];
   UInt32 fStrongestAllowed;
   UInt32 fOFDMFrames, fOFDMSent, fUnmeasuredCCK, fUnmeasuredOFDM, fOFDMSamples, fFragments;
   bool fRunning, fKeep, fEnabled, fWirelessOn, fTransmitWanted, fTransmitReady, fTransmitBarred, fSwitchOff, fShortSlot;
   UInt32 fStartChannel, fChannel, fScanChannel, fNameLength, fBeacons, fNetworks, fMalformed, fOtherFrames, fReceived, fReceiveErrors, fErrorsBefore, fReportsBefore;
   UInt32 fInterrupts, fStrayInterrupts, fTransmitReports, fTransmitErrors;
   UInt8 fName[32];
   UInt32 fTransmitQueued, fTransmitAcked, fTransmitTries, fTransmitRefused, fTransmitStrange, fPowerSamples;
   UInt32 fTransmitOutstanding, fTransmitStalls, fTransmitReportsSeen, fReportSilentSeconds;
   UInt32 fRekeys, fDataSent, fDataReceived, fDecryptErrors, fReplays, fPlaintextDropped, fOutputDropped;
   UInt32 fDuplicates, fRetryDuplicates, fOutOfOrder, fGroupReplays, fMissing;
   bool fHasPMK, fPTKReady, fPairwiseInstalled, fReplayValid, fOutputStalled, fInputQueued;
   UInt8 fPMK[32], fPTK[48], fANonce[32], fSNonce[32], fEAPOLVersion;
   UInt64 fReplay, fTransmitPN, fReceivePN, fReceiveWindow, fGroupPN[4];
   CryptoAES fPairwise, fGroup[4];
   UInt8 fGroupBytes[4][16], fPendingGTK[16], fPendingGTKIndex;
   bool fGroupValid[4];
   UInt32 fRateStep, fRateCount, fRateChance[kRateSteps], fRateTries[kRateSteps], fRateAcks[kRateSteps], fRateMeasured[kRateSteps], fRateClock, fRateFrames, fRateProbeEvery, fTransmitNext;
   bool fTransmitBusy[kTransmitFrames];
   UInt8 fRateLadder[kRateSteps];
   UInt8 fKeyFrame[kEAPOLHeaderBytes + kEAPOLKeyBytes + kMaxKeyData];
   UInt8 fFrame[kTransmitMaxBody];

   bool mayTransmit(void) { return fWirelessOn && fTransmitReady && fChannel == fTarget.channel; }
   bool sendFrame(const UInt8 *frame, UInt32 bytes, UInt8 rate, UInt8 step = kRateNone, UInt8 fallbackRate = 0, UInt8 fallbackStep = kRateNone) {
      if (!mayTransmit() || fTransmitOutstanding >= kTransmitOutstanding)
         return false;
      lastRate = rate;
      lastStep = step;
      lastFallbackRate = fallbackRate ? fallbackRate : rate;
      lastFallback = fallbackStep;
      memcpy(sent[sentCount % 16], frame, bytes);
      sentBytes[sentCount % 16] = bytes;
      sentCount++;
      return true;
   }
   bool powerUp(void) {
      if (fWirelessOn)
         return true;
      powerUps++;
      if (powerFails || (fTransmitWanted && transmitFails))
         return false;
      fWirelessOn = true;
      fChannel = fTransmitWanted ? fStartChannel : 1;
      fTransmitReady = fTransmitWanted;
      fTransmitOutstanding = 0;
      return true;
   }
   void tearDown(void) {
      if (!fWirelessOn)
         return;
      tearDowns++;
      fScanTimer->cancelTimeout();
      fScanChannel = 0;
      fTransmitReady = fWirelessOn = fSwitchOff = false;
   }
   bool suspendMAC(void) { suspends++; return !suspendFails; }
   void haltMicrocode(void) { halts++; }
   void setTransmitAttenuation(UInt32 baseband, UInt32 radio) { attenuations++; lastBaseband = baseband; lastRadio = radio; }
   UInt16 readMemory16(UInt32, UInt32 offset) { return shared[offset / 2]; }
   void writeMemory16(UInt32, UInt32 offset, UInt16 value) { shared[offset / 2] = value; }
   void resumeMAC(void) {}
   void switchChannel(UInt32 channel) { fChannel = channel; channelSwitches++; }
   void setAddressFilter(UInt32, const UInt8 *) {}
   void writeRAM(UInt32, UInt32) {}
   UInt32 read32(UInt32) { return 0; }
   void write32(UInt32 reg, UInt32 value) { writes32++; lastRegister = reg; lastValue = value; }
   void write16(UInt32 reg, UInt16 value) {
      writes16++;
      lastRegister = reg;
      lastValue = value;
      if (reg == kMACSlotTime) {
         slotValue = value;
         slotWrites++;
      }
   }
   void drainTransmitStatus(void) {}
   void publishStatistics(void) { published++; }
   void publishNetworks(void) {}
   void setProperty(const char *, const char *value) { strncpy(lastState, value, sizeof(lastState) - 1); }
   void setProperty(const char *, UInt32, int) {}
   void setProperty(const char *name, OSBoolean *value) { if (!strcmp(name, "Firmware Loaded")) firmwareLoaded = value == kOSBooleanTrue; }
   void removeProperty(const char *name) { if (!strcmp(name, "Firmware Loaded")) firmwareLoaded = false; }
   void setLinkStatus(int s, IONetworkMedium *, UInt64 = 0) { linkActive = (s & kIONetworkLinkActive) != 0; linkChanges++; }
   mbuf_t allocatePacket(UInt32) { static mbuf_stub m; m.length = 0; return &m; }
   void freePacket(mbuf_t) {}

@METHODS@
};

#endif
