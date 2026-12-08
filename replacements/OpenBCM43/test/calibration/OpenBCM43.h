// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_CALIBRATION_TEST_H
#define _OPENBCM43_CALIBRATION_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef int32_t SInt32;
typedef int16_t SInt16;

#include "MAC.h"
#include "PHY.h"

inline void IOLog(const char *, ...) {}
inline void IODelay(unsigned) {}
inline void OSSynchronizeIO(void) {}

enum { kLastPassiveChannel = 11 };

struct OpenBCM43SPROM { UInt16 pa0[3]; UInt8 idleTSSI; };

class OpenBCM43 {
public:
   UInt16 phy[0x1000];
   UInt16 radio[0x80];
   UInt16 mmio[0x800];
   UInt16 shm[0x800];
   UInt32 bursts, burstBaseband, burstRadio, suspends, resumes, powerResets, resetBaseband, resetRadio, writesRunning;
   bool running, suspendFails;

   OpenBCM43SPROM fSPROM;
   UInt32 fChannel, fBaseband, fRadio, fBursts, fUnmeasuredCCK, fUnmeasuredOFDM;
   UInt8 fBias, fMagnitude;
   UInt16 fIdleTSSI;
   SInt32 fPowerTable[64];
   bool fPowerTableValid;

   OpenBCM43(void) {
      memset((void *)this, 0, sizeof(*this));
      fSPROM.pa0[0] = 0x1735;
      fSPROM.pa0[1] = 0xFA40;
      fSPROM.pa0[2] = 0xFEB2;
      fSPROM.idleTSSI = 62;
      fChannel = 5;
      phy[kPHYTSSI] = 58;
   }

   UInt16 readPHY(UInt32 reg) { return phy[reg & 0xFFF]; }
   void writePHY(UInt32 reg, UInt16 value) {
      phy[reg & 0xFFF] = value;
      if ((reg & 0xFFF) == kPHYDACControl && running)
         writesRunning++;
   }
   void setMaskPHY(UInt32 reg, UInt16 mask, UInt16 set) { writePHY(reg, (readPHY(reg) & mask) | set); }
   void writeRadio(UInt32 reg, UInt16 value) {
      radio[reg & 0x7F] = value;
      if (running)
         writesRunning++;
   }
   UInt16 read16(UInt32 offset) { return offset == 0x50E ? 0x0480 : mmio[offset & 0x7FF]; }
   void write16(UInt32 offset, UInt16 value) {
      mmio[offset & 0x7FF] = value;
      if (offset == 0x502 && value == 0x0030) {
         bursts++;
         burstBaseband = (phy[kPHYDACControl] >> 2) & 0xF;
         burstRadio = radio[0x43] & 0xF;
      }
   }
   void write32(UInt32, UInt32) {}
   void writeMemory16(UInt32, UInt32 offset, UInt16 value) {
      shm[(offset / 2) & 0x7FF] = value;
      if (offset == kSharedRadioAttenuation && running)
         writesRunning++;
   }
   bool suspendMAC(void) {
      suspends++;
      if (suspendFails)
         return false;
      running = false;
      return true;
   }
   void resumeMAC(void) { resumes++; running = true; }
   void resetPower(void) {
      powerResets++;
      resetBaseband = (phy[kPHYDACControl] >> 2) & 0xF;
      resetRadio = radio[0x43];
   }

@METHODS@
};

#endif
