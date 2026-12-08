// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

enum {
   kDummyCCKHeader = 0x000B846E,
   kDummyLoops = 0xFA,
   kDefaultMagnitude = 0x40,
   kIdleTSSITolerance = 10
};

static inline SInt32 limit(SInt32 value, SInt32 low, SInt32 high)
{
   return value < low ? low : (value > high ? high : value);
}

static inline SInt32 magnitude(SInt32 value)
{
   return value < 0 ? -value : value;
}

void OpenBCM43::writeRAM(UInt32 offset, UInt32 value)
{
   write32(kRAMControl, offset);
   OSSynchronizeIO();
   write32(kRAMData, value);
}

void OpenBCM43::setAttenuation(UInt32 baseband, UInt32 radio)
{
   setMaskPHY(kPHYDACControl, 0xFFC3, baseband << 2);
   writeMemory16(kMemoryShared, kSharedRadioAttenuation, radio);
   writeRadio(0x43, radio & 0xF);
   writeRadio(0x52, fMagnitude | fBias);
   fBaseband = baseband;
   fRadio = radio;
}

void OpenBCM43::setTransmitAttenuation(UInt32 baseband, UInt32 radio)
{
   bool suspended = suspendMAC();

   setAttenuation(baseband, radio);
   if (suspended)
      resumeMAC();
}

void OpenBCM43::dummyTransmission(void)
{
   static const UInt32 sFrame[5] = { kDummyCCKHeader, 0x00D40000, 0x00000000, 0x01000000, 0x00000000 };

   for (UInt32 i = 0; i < 5; i++)
      writeRAM(i * 4, sFrame[i]);
   write16(0x568, 0x0000);
   write16(0x7C0, 0x0000);
   write16(0x50C, 0x0040);
   write16(0x508, 0x0000);
   write16(0x50A, 0x0000);
   write16(0x54C, 0x0000);
   write16(0x56A, 0x0014);
   write16(0x568, 0x0826);
   write16(0x500, 0x0000);
   write16(0x502, 0x0030);
   read16(0x502);
   for (UInt32 i = 0; i < kDummyLoops && !(read16(0x50E) & 0x0080); i++)
      IODelay(10);
   for (UInt32 i = 0; i < 10 && !(read16(0x50E) & 0x0400); i++)
      IODelay(10);
   for (UInt32 i = 0; i < 0x19 && (read16(0x690) & 0x0100); i++)
      IODelay(10);
   fBursts++;
}

void OpenBCM43::buildPowerTable(void)
{
   SInt32 b0 = (SInt16)fSPROM.pa0[0], b1 = (SInt16)fSPROM.pa0[1], b2 = (SInt16)fSPROM.pa0[2];
   #define DIV(num, den) (((num) < 0) ? (num) / (den) : ((num) + (den) / 2) / (den))

   fPowerTableValid = b0 != 0 && b1 != 0 && b2 != 0 && b0 != -1 && b1 != -1 && b2 != -1;
   for (SInt32 n = 0; fPowerTableValid && n < 64; n++) {
      SInt32 m1 = DIV(16 * b0 + n * b1, 32);
      SInt32 m2 = DIV(32768 + n * b2, 256);
      SInt32 f = 256, delta;
      UInt32 tries = 0;

      if (m2 < 1)
         m2 = 1;
      do {
         if (++tries > 16) {
            fPowerTableValid = false;
            return;
         }
         SInt32 q = DIV(f * 4096 - DIV(m2 * f, 16) * f, 2048);
         delta = magnitude(q - f);
         f = q;
      } while (delta >= 2);
      fPowerTable[n] = limit(DIV(m1 * f, 8192), -127, 127);
   }
   #undef DIV
}

bool OpenBCM43::calibrateTransmit(void)
{
   if (fChannel < 1 || fChannel > kLastPassiveChannel) {
      IOLog("OpenBCM43: no transmission on channel %u\n", (unsigned)fChannel);
      return false;
   }
   buildPowerTable();
   if (!fPowerTableValid) {
      IOLog("OpenBCM43: no power table, no transmission\n");
      return false;
   }
   fBursts = 0;
   fBias = 0;
   fMagnitude = kDefaultMagnitude;
   resetPower();
   setAttenuation(kStrongestBaseband, kStrongestRadio);
   writePHY(0x28, 0x8018);
   write16(kPHYAnalog, read16(kPHYAnalog) & 0xFFDF);
   writePHY(kPHYOFDM | 0x7A, 0xC111);
   dummyTransmission();
   fIdleTSSI = readPHY(kPHYTSSI) & 0xFF;
   writePHY(kPHYLOControl, 0);
   for (UInt32 reg = kSharedTSSICCK; reg <= kSharedTSSICCK + 2; reg += 2)
      writeMemory16(kMemoryShared, reg, 0x7F7F);
   for (UInt32 reg = kSharedTSSIOFDM; reg <= kSharedTSSIOFDM + 2; reg += 2)
      writeMemory16(kMemoryShared, reg, 0x7F7F);
   fUnmeasuredCCK = fUnmeasuredOFDM = 0;
   IOLog("OpenBCM43: %u burst on channel %u at baseband %u, radio %u: TSSI %u, idle %u in the SPROM, power table %d at 0, %d at 31, %d at 62\n",
      (unsigned)fBursts, (unsigned)fChannel, (unsigned)fBaseband, (unsigned)fRadio, fIdleTSSI, fSPROM.idleTSSI,
      (int)fPowerTable[0], (int)fPowerTable[31], (int)fPowerTable[62]);
   if (magnitude((SInt32)fIdleTSSI - (SInt32)fSPROM.idleTSSI) > kIdleTSSITolerance) {
      IOLog("OpenBCM43: the burst is not at the idle level, no transmission\n");
      return false;
   }
   return true;
}
