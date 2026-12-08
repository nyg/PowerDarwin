// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

enum {
   kDummyCCKHeader = 0x000B846E,
   kDummyLoops = 0xFA,
   kDefaultMagnitude = 0x40,
   kIdleTSSITolerance = 10,
   kLOChannel = 6,
   kLOBaseband = 2,
   kLOReach = 16,
   kLOMoves = 24,
   kLORounds = 4,
   kLeakageReached = 0xDFC,
   kFeedLow = 0x12C,
   kFeedHigh = 0x258,
   kFeedQuiet = 0x5DC,
   kFeedLoud = 0x1194,
   kTransmitMix = 0x10,
   kLOCheckSeconds = 15,
   kLOExpirySeconds = 28,
   kBiasExpirySeconds = 176
};

static const UInt8 sBiasValues[9] = { 0x09, 0x08, 0x0A, 0x01, 0x00, 0x02, 0x05, 0x04, 0x06 };
static const UInt8 sMagnitudeValues[2] = { 0x70, 0x40 };
static const SInt8 sLOSteps[8][2] = { { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, 1 } };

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

void OpenBCM43::setBaseband(UInt32 baseband)
{
   setMaskPHY(kPHYDACControl, 0xFFC3, baseband << 2);
}

void OpenBCM43::setAttenuation(UInt32 baseband, UInt32 radio)
{
   setBaseband(baseband);
   writeMemory16(kMemoryShared, kSharedRadioAttenuation, radio);
   writeRadio(0x43, radio & 0xF);
   writeRadio(0x52, fMagnitude | fBias);
   fBaseband = baseband;
   fRadio = radio;
   adjustLO();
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
   resetLO();
   setAttenuation(kStrongestBaseband, kStrongestRadio);
   writePHY(0x28, 0x8018);
   write16(kPHYAnalog, read16(kPHYAnalog) & 0xFFDF);
   writePHY(kPHYOFDM | 0x7A, 0xC111);
   writePHY(kPHYLOControl, 0);
   dummyTransmission();
   fIdleTSSI = readPHY(kPHYTSSI) & 0xFF;
   IOLog("OpenBCM43: %u burst on channel %u at baseband %u, radio %u: TSSI %u, idle %u in the SPROM, power table %d at 0, %d at 31, %d at 62\n",
      (unsigned)fBursts, (unsigned)fChannel, (unsigned)fBaseband, (unsigned)fRadio, fIdleTSSI, fSPROM.idleTSSI,
      (int)fPowerTable[0], (int)fPowerTable[31], (int)fPowerTable[62]);
   if (!idleBurst())
      return false;
   measureLoopbackGain();
   fLOReady = true;
   adjustLO();
   setMaskPHY(0x36, 0x0FFF, fBias << 12);
   writePHY(kPHYLOMask, 0x8078);
   dummyTransmission();
   fIdleTSSI = readPHY(kPHYTSSI) & 0xFF;
   for (UInt32 reg = kSharedTSSICCK; reg <= kSharedTSSICCK + 2; reg += 2)
      writeMemory16(kMemoryShared, reg, 0x7F7F);
   for (UInt32 reg = kSharedTSSIOFDM; reg <= kSharedTSSIOFDM + 2; reg += 2)
      writeMemory16(kMemoryShared, reg, 0x7F7F);
   fUnmeasuredCCK = fUnmeasuredOFDM = 0;
   IOLog("OpenBCM43: loopback gain %d, TR switch gain %d, bias %u, magnitude 0x%02x, LO at baseband %u, radio %u: I %d, Q %d, idle TSSI %u\n",
      (int)fLoopbackGain, (int)fSwitchGain, (unsigned)fBias, (unsigned)fMagnitude, (unsigned)fBaseband, (unsigned)fRadio, (int)fLOI, (int)fLOQ,
      fIdleTSSI);
   if (idleBurst())
      return true;
   fLOReady = false;
   return false;
}

bool OpenBCM43::idleBurst(void)
{
   if (magnitude((SInt32)fIdleTSSI - (SInt32)fSPROM.idleTSSI) <= kIdleTSSITolerance)
      return true;
   IOLog("OpenBCM43: the burst is not at the idle level, no transmission\n");
   return false;
}

bool OpenBCM43::loopbackReaches(UInt32 gain)
{
   setMaskPHY(kPHYRFOverValue, 0xF0FF, gain << 8);
   setMaskPHY(kPHYPGAControl, 0x0FFF, 0xA000);
   setPHY(kPHYPGAControl, 0xF000);
   IODelay(20);
   return readPHY(kPHYLOLeakage) >= kLeakageReached;
}

void OpenBCM43::measureLoopbackGain(void)
{
   static const UInt16 sSaved[15] = { kPHYCRS0, kPHYCCKBasebandConfig, kPHYRFOver, kPHYRFOverValue, kPHYAnalogOver, kPHYAnalogOverValue,
      0x5A, 0x59, 0x58, 0x0A, 0x03, kPHYLOMask, kPHYLOControl, 0x2B, kPHYPGAControl };
   UInt16 saved[15], radio52 = readRadio(0x52), radio43 = readRadio(0x43), radio7A = readRadio(0x7A);
   UInt32 outer, inner = 0, trsw;
   bool externalLNA = fSPROM.boardFlags & kBoardFlagExternalLNA;

   for (UInt32 n = 0; n < 15; n++)
      saved[n] = readPHY(sSaved[n]);
   maskPHY(kPHYCRS0, 0x3FFF);
   setPHY(kPHYCCKBasebandConfig, 0x8000);
   setPHY(kPHYRFOver, 0x0002);
   maskPHY(kPHYRFOverValue, 0xFFFD);
   setPHY(kPHYRFOver, 0x0001);
   maskPHY(kPHYRFOverValue, 0xFFFE);
   setPHY(kPHYAnalogOver, 0x0001);
   maskPHY(kPHYAnalogOverValue, 0xFFFE);
   setPHY(kPHYAnalogOver, 0x0002);
   maskPHY(kPHYAnalogOverValue, 0xFFFD);
   setPHY(kPHYRFOver, 0x000C);
   setPHY(kPHYRFOverValue, 0x000C);
   setPHY(kPHYRFOver, 0x0030);
   setMaskPHY(kPHYRFOverValue, 0xFFCF, 0x0010);
   writePHY(0x5A, 0x0780);
   writePHY(0x59, 0xC810);
   writePHY(0x58, 0x000D);
   setPHY(0x0A, 0x2000);
   setPHY(kPHYAnalogOver, 0x0004);
   maskPHY(kPHYAnalogOverValue, 0xFFFB);
   setMaskPHY(0x03, 0xFF9F, 0x0040);
   writeRadio(0x43, 0x000F);
   setBaseband(kStrongestBaseband);
   writePHY(kPHYLOMask, 0xC020);
   writePHY(kPHYLOControl, 0);
   setMaskPHY(0x2B, 0xFFC0, 0x0001);
   setMaskPHY(0x2B, 0xC0FF, 0x0800);
   setPHY(kPHYRFOver, 0x0100);
   maskPHY(kPHYRFOverValue, 0xCFFF);
   if (externalLNA) {
      setPHY(kPHYRFOver, 0x0800);
      setPHY(kPHYRFOverValue, 0x8000);
   }
   setMaskRadio(0x7A, 0x00F7, 0);
   for (outer = 0; outer < 15; outer++) {
      for (inner = 0; inner < 16; inner++) {
         writeRadio(0x43, outer);
         if (loopbackReaches(inner))
            break;
      }
      if (inner < 16)
         break;
   }
   if (inner >= 8) {
      setPHY(kPHYRFOverValue, 0x0030);
      trsw = 0x1B;
      for (UInt32 gain = inner - 8; gain < 16; gain++) {
         bool reached = loopbackReaches(gain);
         trsw -= 3;
         if (reached)
            break;
      }
   } else
      trsw = 0x18;
   for (UInt32 n = 4; n < 15; n++)
      writePHY(sSaved[n], saved[n]);
   setBaseband(fBaseband);
   writeRadio(0x52, radio52);
   writeRadio(0x43, radio43);
   writeRadio(0x7A, radio7A);
   writePHY(kPHYRFOver, saved[2] | 0x0003);
   IODelay(10);
   writePHY(kPHYRFOver, saved[2]);
   writePHY(kPHYRFOverValue, saved[3]);
   writePHY(kPHYCRS0, saved[0]);
   writePHY(kPHYCCKBasebandConfig, saved[1]);
   fLoopbackGain = (SInt32)inner * 6 - (SInt32)outer * 4 - 11;
   fSwitchGain = trsw * 2;
}

UInt16 OpenBCM43::measureFeed(UInt16 lna, UInt16 pga, UInt16 trsw)
{
   UInt16 over = 0x0010 | (lna << 12) | (pga << 8) | (trsw & 0x00E3);

   if (fSPROM.boardFlags & kBoardFlagExternalLNA)
      over |= 0x8000;
   writePHY(kPHYPGAControl, 0xE300);
   writePHY(kPHYRFOverValue, over);
   IODelay(10);
   over |= 0x0002;
   writePHY(kPHYRFOverValue, over);
   IODelay(10);
   over |= 0x0001;
   writePHY(kPHYRFOverValue, over);
   IODelay(10);
   writePHY(kPHYPGAControl, 0xF300);
   IODelay(21);
   return readPHY(kPHYLOLeakage);
}

void OpenBCM43::measureTransmitControl(void)
{
   SInt32 gain = fLoopbackGain / 2;
   UInt16 radio, pga = 0, least = 0xFFFF;
   UInt8 oldBias = fBias, oldMagnitude = fMagnitude;

   if (gain > 10) {
      radio = 0;
      pga = limit(magnitude(10 - gain) / 6, 0, 15);
   } else {
      SInt32 ceiling = 0x3C, value = gain;
      if (10 - gain < ceiling)
         value = 10 - gain;
      value += value < 0 ? 6 : 3;
      ceiling /= 4;
      value /= 4;
      radio = value >= ceiling ? ceiling : value;
   }
   setMaskRadio(0x43, 0xFFF0, radio);
   setBaseband(kLOBaseband);
   setMaskRadio(0x43, (UInt16)~kTransmitMix, 0);
   for (UInt32 m = 0; m < 2; m++) {
      setMaskRadio(0x52, 0xFF0F, sMagnitudeValues[m]);
      for (UInt32 b = 0; b < 9; b++) {
         setMaskRadio(0x52, 0xFFF0, sBiasValues[b]);
         UInt16 feed = measureFeed(0, pga, 0);
         if (feed < least) {
            fBias = sBiasValues[b];
            fMagnitude = sMagnitudeValues[m];
            least = feed;
         }
         if (fBias == 0)
            break;
      }
      writeRadio(0x52, (readRadio(0x52) & 0xFF00) | fBias | fMagnitude);
   }
   fBiasMeasured = true;
   fBiasSecond = fLOSeconds;
   fGainChanged = fGainChanged || fBias != oldBias || fMagnitude != oldMagnitude;
   fMagnitudeChanged = fMagnitudeChanged || fMagnitude != oldMagnitude;
}

void OpenBCM43::selectReceiveGain(SInt32 gain)
{
   SInt32 trsw = fSwitchGain / 2;
   bool load;

   if (gain < 0)
      gain = 0;
   if (gain >= trsw)
      trsw = gain - trsw;
   load = trsw >= 9;
   if (load)
      trsw -= 8;
   trsw = limit(trsw, 0, 0x2D);
   fPGAGain = trsw / 3;
   fLNAGain = 0;
   if (fPGAGain >= 5) {
      fPGAGain -= 5;
      fLNAGain = 2;
   }
   setMaskRadio(0x7A, 0xFFF7, load ? 0x0008 : 0);
}

void OpenBCM43::writeLO(SInt32 i, SInt32 q)
{
   writePHY(kPHYLOControl, (UInt16)(((UInt8)i << 8) | (UInt8)q));
}

bool OpenBCM43::probeLO(OpenBCM43LOSearch *search, SInt32 *i, SInt32 *q)
{
   SInt32 startI = *i, startQ = *q, previousI = -100, previousQ = -100, begin, end;
   bool lower = false;

   if (search->position == 0) {
      begin = 1;
      end = 8;
   } else if (search->position % 2 == 0) {
      begin = search->position - 1;
      end = search->position + 1;
   } else {
      begin = search->position - 2;
      end = search->position + 2;
   }
   if (begin < 1)
      begin += 8;
   if (end > 8)
      end -= 8;
   search->position = begin;
   for (;;) {
      SInt32 testI = startI + sLOSteps[search->position - 1][0] * search->multiplier;
      SInt32 testQ = startQ + sLOSteps[search->position - 1][1] * search->multiplier;
      if ((testI != previousI || testQ != previousQ) && magnitude(testI) <= kLOReach && magnitude(testQ) <= kLOReach) {
         writeLO(testI, testQ);
         UInt16 feed = measureFeed(fLNAGain, fPGAGain, fSwitchGain);
         if (feed < search->feed) {
            *i = testI;
            *q = testQ;
            lower = true;
            search->feed = feed;
         }
      }
      previousI = testI;
      previousQ = testQ;
      if (search->position == end)
         break;
      search->position = search->position == 8 ? 1 : search->position + 1;
   }
   return lower;
}

void OpenBCM43::searchLO(SInt32 *i, SInt32 *q, SInt32 *gain)
{
   OpenBCM43LOSearch search;
   UInt32 round = 0;

   search.i = *i;
   search.q = *q;
   search.multiplier = 3;
   search.measured = 0;
   do {
      writeLO(search.i, search.q);
      UInt16 feed = measureFeed(fLNAGain, fPGAGain, fSwitchGain);
      if (feed < kFeedHigh) {
         *gain += feed >= kFeedLow ? 6 : 3;
         feed = measureFeed(fLNAGain, fPGAGain, fSwitchGain);
      }
      search.feed = feed;
      search.position = 0;
      do {
         SInt32 testI = search.i, testQ = search.q;
         if (!probeLO(&search, &testI, &testQ) || (testI == search.i && testQ == search.q))
            break;
         search.i = testI;
         search.q = testQ;
         search.measured++;
      } while (search.measured < kLOMoves);
      if (search.feed > kFeedLoud)
         *gain -= 6;
      else if (search.feed < kFeedQuiet)
         *gain += 3;
      if (round == 0) {
         if (search.feed <= kFeedQuiet) {
            search.multiplier = 1;
            round++;
         } else
            search.multiplier = 2;
      } else if (round == 2)
         search.multiplier = 1;
      selectReceiveGain(*gain);
   } while (++round < kLORounds);
   *i = search.i;
   *q = search.q;
}

void OpenBCM43::calibrateLO(UInt32 baseband, UInt32 radio)
{
   UInt16 analogOver = readPHY(kPHYAnalogOver), analogValue = readPHY(kPHYAnalogOverValue), rfOver = readPHY(kPHYRFOver),
      rfValue = readPHY(kPHYRFOverValue), classControl = readPHY(kPHYClassControl), cck3E = readPHY(0x3E), crs0 = readPHY(kPHYCRS0);
   UInt16 channelExtension, diversity, radio43, radio7A, pga, cck2A, sync, dac;
   SInt32 i = 0, q = 0, gain;
   OpenBCM43LO *entry = &fLO[baseband][radio];

   maskPHY(kPHYClassControl, 0xFFFC);
   maskPHY(kPHYCRS0, 0x7FFF);
   setPHY(kPHYAnalogOver, 0x0003);
   maskPHY(kPHYAnalogOverValue, 0xFFFC);
   writePHY(kPHYRFOver, (fSPROM.boardFlags & kBoardFlagExternalLNA) ? 0x0933 : 0x0133);
   writePHY(0x3E, 0);
   channelExtension = read16(kPHYChannelExtension);
   diversity = read16(kPHYAntennaDiversity);
   radio43 = readRadio(0x43);
   radio7A = readRadio(0x7A);
   pga = readPHY(kPHYPGAControl);
   cck2A = readPHY(0x2A);
   sync = readPHY(kPHYSyncControl);
   dac = readPHY(kPHYDACControl);
   write16(kPHYAntennaDiversity, diversity | 0x8000);
   write16(kPHYChannelExtension, channelExtension & 0xF000);
   writePHY(kPHYLOMask, 0x007F);
   writePHY(kPHYSyncControl, sync & 0xFF7F);
   writeRadio(0x7A, radio7A & 0xFFF0);
   writePHY(0x2A, 0x08A3);
   writePHY(0x2B, 0x1003);
   dummyTransmission();
   tuneRadio(kLOChannel);
   readRadio(0x51);
   writePHY(0x2F, 0);
   if (!fBiasMeasured || fLOSeconds - fBiasSecond > kBiasExpirySeconds)
      measureTransmitControl();
   writePHY(kPHYLOMask, 0xC078);

   setMaskRadio(0x43, 0xFFF0, radio & 0xF);
   setMaskRadio(0x43, (UInt16)~kTransmitMix, 0);
   gain = (SInt32)radio * 2 + (SInt32)baseband / 2 + fLoopbackGain;
   selectReceiveGain(gain);
   setBaseband(baseband);
   searchLO(&i, &q, &gain);

   writePHY(kPHYPGAControl, 0xE300);
   writePHY(kPHYRFOverValue, (fPGAGain << 8) | 0xA0);
   IODelay(5);
   writePHY(kPHYRFOverValue, (fPGAGain << 8) | 0xA2);
   IODelay(2);
   writePHY(kPHYRFOverValue, (fPGAGain << 8) | 0xA3);
   writePHY(0x2E, 0xC078);
   writePHY(0x2F, 0x0202);
   write16(kPHYChannelExtension, channelExtension);
   writePHY(kPHYPGAControl, pga);
   writePHY(0x2A, cck2A);
   writePHY(kPHYSyncControl, sync);
   writePHY(kPHYDACControl, dac);
   writeRadio(0x43, radio43);
   writeRadio(0x7A, radio7A);
   write16(kPHYAntennaDiversity, diversity);
   writePHY(kPHYAnalogOver, analogOver);
   writePHY(kPHYAnalogOverValue, analogValue);
   writePHY(kPHYClassControl, classControl);
   writePHY(kPHYRFOver, rfOver);
   writePHY(kPHYRFOverValue, rfValue);
   writePHY(0x3E, cck3E);
   writePHY(kPHYCRS0, crs0);
   tuneRadio(fChannel);
   entry->valid = true;
   entry->i = i;
   entry->q = q;
   entry->second = fLOSeconds;
   fLOCalibrations++;
}

void OpenBCM43::resetLO(void)
{
   bzero(fLO, sizeof(fLO));
   fLOReady = false;
   fBiasMeasured = false;
   fGainChanged = fMagnitudeChanged = false;
   fLOSeconds = 0;
   fLOI = fLOQ = 0;
}

void OpenBCM43::adjustLO(void)
{
   OpenBCM43LO *entry;

   if (!fLOReady || fBaseband > kStrongestBaseband || fRadio > kStrongestRadio)
      return;
   entry = &fLO[fBaseband][fRadio];
   if (!entry->valid)
      calibrateLO(fBaseband, fRadio);
   writeLO(entry->i, entry->q);
   fLOI = entry->i;
   fLOQ = entry->q;
   if (fGainChanged) {
      bool strongest = fMagnitudeChanged;
      fGainChanged = fMagnitudeChanged = false;
      restartPower(strongest);
   }
}

void OpenBCM43::refreshLO(void)
{
   bool current = false, kept = false;
   bool suspended;

   ++fLOSeconds;
   if (!fLOReady || fLOSeconds % kLOCheckSeconds)
      return;
   for (UInt32 b = 0; b <= kStrongestBaseband; b++)
      for (UInt32 r = 0; r <= kStrongestRadio; r++) {
         OpenBCM43LO *entry = &fLO[b][r];
         if (!entry->valid)
            continue;
         if (fLOSeconds - entry->second <= kLOExpirySeconds) {
            kept = true;
            continue;
         }
         entry->valid = false;
         if (b == fBaseband && r == fRadio)
            current = true;
      }
   if (kept && !current)
      return;
   suspended = suspendMAC();
   adjustLO();
   if (suspended)
      resumeMAC();
}
