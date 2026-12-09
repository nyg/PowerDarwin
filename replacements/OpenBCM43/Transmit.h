// SPDX-License-Identifier: MIT AND BSD-2-Clause

#ifndef _OPENBCM43_TRANSMIT_H
#define _OPENBCM43_TRANSMIT_H

enum {
   kTransmitEngine = 1,
   kTransmitBase = 0x220,
   kTransmitControl = kTransmitBase + 0x00,
   kTransmitRing = kTransmitBase + 0x04,
   kTransmitIndex = kTransmitBase + 0x08,
   kTransmitStatus = kTransmitBase + 0x0C,
   kTransmitEnable = 0x1,
   kTransmitState = 0xF000,
   kTransmitStateIdle = 0x2000,
   kTransmitStateStopped = 0x3000,
   kTransmitFrameStart = 0x80000000,
   kTransmitFrameEnd = 0x40000000,
   kTransmitInterrupt = 0x20000000,
   kTransmitFrames = 32,
   // The chip keeps 16 transmit reports; a 17th written before the host reads overwrites the oldest (measured on a BCM4318 with OpenFWWF 5.2).
   kTransmitOutstanding = 16,
   kTransmitReserved = 2,
   kTransmitSlots = kTransmitFrames * 2,
   kTransmitFrameBytes = 4096,
   kTransmitHeaderBytes = 110,
   kTransmitBodyOffset = 128,
   kTransmitMaxBody = 2304,
   kRateSteps = 10,
   kRateNone = 0xFF,
   kFallbackAfterTries = 3
};

enum {
   kHeaderMACControl = 0,
   kHeaderFrameControl = 4,
   kHeaderPHYControl = 8,
   kHeaderPHYRate = 18,
   kHeaderFrameTypes = 20,
   kHeaderChannel = 21,
   kHeaderReceiver = 38,
   kHeaderFallbackPLCP = 54,
   kHeaderFallbackDuration = 60,
   kHeaderCookie = 76,
   kHeaderPLCP = 104
};

enum {
   kTransmitMACAck = 0x1,
   kTransmitMACStart = 0x8,
   kTransmitMACSequence = 0x10,
   kTransmitPHYOFDM = 0x1,
   kTransmitPHYAntennaAuto = 0xC0,
   kTransmitStatusAcked = 0x2,
   kPowerTargetQuarterDBm = 40,
   kSampleFrames = 4,
   kMaxUnmeasured = 32,
   kPowerUnknown = -1000
};

enum {
   kSharedACKPHYControl = 0x22,
   kSharedBeaconPHYControl = 0x54,
   kSharedProbePHYControl = 0x188,
   kSharedOFDMRates = 0x480,
   kSharedCCKRates = 0x4C0,
   kScratchMinimumWindow = 3,
   kScratchMaximumWindow = 4,
   kScratchShortRetry = 6,
   kScratchLongRetry = 7,
   kMACKeyCount = 0x43C
};

#endif
