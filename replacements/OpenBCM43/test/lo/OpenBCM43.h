// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_LO_TEST_H
#define _OPENBCM43_LO_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef uint64_t UInt64;
typedef int32_t SInt32;
typedef int16_t SInt16;
typedef int8_t SInt8;

#include "MAC.h"
#include "PHY.h"

inline void IOLog(const char *, ...) {}
inline void IODelay(unsigned) {}
inline void OSSynchronizeIO(void) {}

enum { kLastPassiveChannel = 11 };

struct OpenBCM43SPROM { UInt16 pa0[3]; UInt8 maxPower; UInt8 idleTSSI; UInt32 boardFlags; };

@LO@

struct Feeds {
   UInt32 count, baseband, radio, pga, lna, channel, mixed, odd, externalLNA;
   SInt8 i[16], q[16];
};

class OpenBCM43 {
public:
   UInt16 phy[0x1000];
   UInt16 radio[0x80];
   UInt16 mmio[0x800];
   UInt16 shm[0x800];
   UInt32 tuned, tunes, bursts, burstChannel, burstBaseband, burstRadio, suspends, resumes, powerResets, tunedRunning, restarts, strongestRestarts;
   UInt16 burstTSSI[8], burstLO[8];
   bool running;
   UInt32 reachAt, reachFrom, switchBoost;
   bool fixed;
   SInt32 fixedI, fixedQ;
   UInt8 bestBias, bestMagnitude;
   Feeds biasFeeds, searchFeeds;

   OpenBCM43SPROM fSPROM;
   UInt32 fChannel, fBaseband, fRadio, fBursts, fUnmeasuredCCK, fUnmeasuredOFDM;
   UInt8 fBias, fMagnitude;
   UInt16 fIdleTSSI;
   SInt32 fPowerTable[64];
   bool fPowerTableValid;
   bool fLOReady;
   SInt32 fLoopbackGain, fSwitchGain;
   UInt16 fLNAGain, fPGAGain;
   bool fBiasMeasured, fGainChanged, fMagnitudeChanged;
   UInt32 fBiasSecond, fLOSeconds, fLOCalibrations;
   SInt32 fLOI, fLOQ;
   OpenBCM43LO fLO[kStrongestBaseband + 1][kStrongestRadio + 1];

   OpenBCM43(void) {
      memset((void *)this, 0, sizeof(*this));
      fSPROM.pa0[0] = 0x1A3B;
      fSPROM.pa0[1] = 0xFA86;
      fSPROM.pa0[2] = 0xFE6C;
      fSPROM.idleTSSI = 62;
      fChannel = 5;
      phy[kPHYTSSI] = 62;
      phy[kPHYPGAControl] = 0x00C0;
      phy[kPHYLOMask] = 0x8078;
      reachAt = 30;
      bestBias = 5;
      bestMagnitude = 0x40;
   }

   static SInt32 targetI(UInt32 baseband, UInt32 radio) { return (SInt32)((baseband * 3 + radio * 5) % 33) - 16; }
   static SInt32 targetQ(UInt32 baseband, UInt32 radio) { return (SInt32)((baseband * 7 + radio * 2 + 11) % 33) - 16; }

   void note(Feeds *feeds) {
      UInt32 baseband = (phy[kPHYDACControl] >> 2) & 0xF, att = radio[0x43] & 0xF, pga = (phy[kPHYRFOverValue] >> 8) & 0xF;
      if (feeds->count < 16) {
         feeds->i[feeds->count] = (SInt8)(phy[kPHYLOControl] >> 8);
         feeds->q[feeds->count] = (SInt8)(phy[kPHYLOControl] & 0xFF);
      }
      if (!feeds->count) {
         feeds->baseband = baseband;
         feeds->radio = att;
         feeds->pga = pga;
         feeds->lna = (phy[kPHYRFOverValue] >> 12) & 0x7;
         feeds->channel = tuned;
      } else if (feeds->baseband != baseband || feeds->radio != att || feeds->channel != tuned)
         feeds->odd++;
      if (feeds == &biasFeeds && feeds->pga != pga)
         feeds->odd++;
      if (radio[0x43] & 0x10)
         feeds->mixed++;
      if (phy[kPHYRFOverValue] & 0x8000)
         feeds->externalLNA++;
      feeds->count++;
   }

   UInt16 leakage(void) {
      UInt16 control = phy[kPHYPGAControl];
      if (control == 0xF300) {
         SInt32 i = (SInt8)(phy[kPHYLOControl] >> 8), q = (SInt8)(phy[kPHYLOControl] & 0xFF);
         SInt32 bb = (phy[kPHYDACControl] >> 2) & 0xF, rf = radio[0x43] & 0xF;
         SInt32 di = i - (fixed ? fixedI : targetI(bb, rf)), dq = q - (fixed ? fixedQ : targetQ(bb, rf));
         SInt32 bias = radio[0x52] & 0xF, magnitude = radio[0x52] & 0xF0;
         SInt32 feed = 0x100 + 0x30 * (di * di + dq * dq);
         if (phy[kPHYLOMask] == 0x007F) {
            note(&biasFeeds);
            feed = 0x100 + 0x40 * abs(bias - bestBias) + (magnitude != bestMagnitude ? 0x80 : 0);
         } else if (phy[kPHYLOMask] == 0xC078)
            note(&searchFeeds);
         return feed > 0xFFFF ? 0xFFFF : feed;
      }
      if ((control & 0xF000) == 0xF000) {
         SInt32 gain = ((phy[kPHYRFOverValue] >> 8) & 0xF) * 6 + ((phy[kPHYRFOverValue] & 0x20) ? switchBoost : 0);
         SInt32 att = radio[0x43] & 0xF;
         return att >= (SInt32)reachFrom && gain - att * 4 >= (SInt32)reachAt ? 0xE00 : 0x100;
      }
      return 0;
   }

   UInt16 readPHY(UInt32 reg) { return reg == kPHYLOLeakage ? leakage() : phy[reg & 0xFFF]; }
   void writePHY(UInt32 reg, UInt16 value) { phy[reg & 0xFFF] = value; }
   void setPHY(UInt32 reg, UInt16 set) { writePHY(reg, readPHY(reg) | set); }
   void maskPHY(UInt32 reg, UInt16 mask) { writePHY(reg, readPHY(reg) & mask); }
   void setMaskPHY(UInt32 reg, UInt16 mask, UInt16 set) { writePHY(reg, (readPHY(reg) & mask) | set); }
   UInt16 readRadio(UInt32 reg) { return radio[reg & 0x7F]; }
   void writeRadio(UInt32 reg, UInt16 value) { radio[reg & 0x7F] = value; }
   void setRadio(UInt32 reg, UInt16 set) { writeRadio(reg, readRadio(reg) | set); }
   void setMaskRadio(UInt32 reg, UInt16 mask, UInt16 set) { writeRadio(reg, (readRadio(reg) & mask) | set); }
   UInt16 read16(UInt32 offset) {
      if (offset == 0x50E)
         return 0x0480;
      return mmio[offset & 0x7FF];
   }
   void write16(UInt32 offset, UInt16 value) {
      mmio[offset & 0x7FF] = value;
      if (offset == 0x502 && value == 0x0030) {
         bursts++;
         burstChannel = tuned;
         burstBaseband = (phy[kPHYDACControl] >> 2) & 0xF;
         burstRadio = radio[0x43] & 0xF;
         if (bursts <= 8) {
            burstLO[bursts - 1] = phy[kPHYLOControl];
            if (burstTSSI[bursts - 1])
               phy[kPHYTSSI] = burstTSSI[bursts - 1];
         }
      }
   }
   UInt32 read32(UInt32) { return 0; }
   void write32(UInt32, UInt32) {}
   UInt16 readMemory16(UInt32, UInt32 offset) { return shm[(offset / 2) & 0x7FF]; }
   void writeMemory16(UInt32, UInt32 offset, UInt16 value) { shm[(offset / 2) & 0x7FF] = value; }
   bool suspendMAC(void) { suspends++; running = false; return true; }
   void resumeMAC(void) { resumes++; running = true; }
   void resetPower(void) { powerResets++; }
   void restartPower(bool strongest) { restarts++; strongestRestarts += strongest; }
   void tuneRadio(UInt32 channel) {
      tuned = channel;
      tunes++;
      if (running)
         tunedRunning++;
   }

@METHODS@
};

#endif
