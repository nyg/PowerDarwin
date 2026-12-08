// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kTSSIUnset = 0x7F,
   kTSSICCKBoost = 13,
   kStrongestStep = 4 * kStrongestRadio + kStrongestBaseband,
   kQuarterDBPerStep = 2,
   kStepSamples = 4,
   kJumpMargin = 10,
   kModulationGap = 4,
   kPowerMargin = 4,
   kPowerHysteresis = 4
};

static void attenuationAt(UInt32 step, UInt32 *baseband, UInt32 *radio)
{
   UInt32 r = step >= 2 ? (step - 2) / 4 : 0;

   *radio = r > kStrongestRadio ? (UInt32)kStrongestRadio : r;
   *baseband = step - 4 * *radio;
}

void OpenBCM43::barTransmission(void)
{
   if (fTransmitReady && !suspendMAC())
      haltMicrocode();
   fTransmitReady = false;
   fTransmitBarred = true;
   fSwitchOff = true;
}

bool OpenBCM43::estimatePower(UInt32 where, SInt32 *quarterDBm, SInt32 *tssi)
{
   UInt16 low = readMemory16(kMemoryShared, where), high = readMemory16(kMemoryShared, where + 2);
   UInt8 samples[4] = { (UInt8)(low & 0xFF), (UInt8)(low >> 8), (UInt8)(high & 0xFF), (UInt8)(high >> 8) };
   bool ofdm = where == kSharedTSSIOFDM;
   SInt32 sum = 2;

   for (UInt32 i = 0; i < 4; i++) {
      if (samples[i] == 0 || samples[i] == kTSSIUnset)
         return false;
      sum += ofdm ? (samples[i] + 32) & 0x3F : samples[i];
   }
   *tssi = sum / 4;
   if (ofdm && (readMemory16(kMemoryShared, kSharedHostFlagsLow) & kHostFlagCCKBoost))
      *tssi = *tssi > kTSSICCKBoost ? *tssi - kTSSICCKBoost : 0;
   SInt32 index = (SInt32)fSPROM.idleTSSI - (SInt32)fIdleTSSI + *tssi;
   if (index < 0)
      index = 0;
   if (index > 63)
      index = 63;
   *quarterDBm = fPowerTable[index];
   return true;
}

bool OpenBCM43::takePower(UInt32 where, SInt32 *power, SInt32 *tssi, UInt32 *samples)
{
   if (!estimatePower(where, power, tssi))
      return false;
   writeMemory16(kMemoryShared, where, 0x7F7F);
   writeMemory16(kMemoryShared, where + 2, 0x7F7F);
   (*samples)++;
   if (*power > fPowerLimit) {
      IOLog("OpenBCM43: estimated %s power %d quarter dBm is above the limit, transmission off\n",
         where == kSharedTSSIOFDM ? "OFDM" : "CCK", (int)*power);
      barTransmission();
   }
   return true;
}

void OpenBCM43::checkPower(void)
{
   if (takePower(kSharedTSSICCK, &fLastPower, &fLastTSSI, &fPowerSamples)) {
      fUnmeasuredCCK = 0;
      fStepSamplesCCK++;
      if (fLastPower > fHighestCCK)
         fHighestCCK = fLastPower;
      if (fLastPower > fPeakCCK[fPowerStep])
         fPeakCCK[fPowerStep] = fLastPower;
      setProperty("Transmit Power Estimate", (UInt64)(UInt32)fLastPower, 32);
   }
   if (takePower(kSharedTSSIOFDM, &fOFDMPower, &fOFDMTSSI, &fOFDMSamples)) {
      fUnmeasuredOFDM = 0;
      fStepSamplesOFDM++;
      if (fOFDMPower > fHighestOFDM)
         fHighestOFDM = fOFDMPower;
      if (fOFDMPower > fPeakOFDM[fPowerStep])
         fPeakOFDM[fPowerStep] = fOFDMPower;
      setProperty("OFDM Power Estimate", (UInt64)(UInt32)fOFDMPower, 32);
   }
}

void OpenBCM43::barUnmeasured(void)
{
   if (fUnmeasuredCCK < kMaxUnmeasured && fUnmeasuredOFDM < kMaxUnmeasured)
      return;
   IOLog("OpenBCM43: %u CCK and %u OFDM frames without a power estimate, transmission off\n",
      (unsigned)fUnmeasuredCCK, (unsigned)fUnmeasuredOFDM);
   barTransmission();
}

void OpenBCM43::countSent(bool ofdm)
{
   if (!fTransmitReady)
      return;
   if (ofdm)
      fOFDMSent++;
   ++(ofdm ? fUnmeasuredOFDM : fUnmeasuredCCK);
   checkPower();
   barUnmeasured();
}

void OpenBCM43::countReport(bool ofdm, bool fallbackOFDM, UInt32 tries)
{
   countSent(ofdm);
   if (tries > kFallbackAfterTries && fallbackOFDM != ofdm)
      countSent(fallbackOFDM);
}

void OpenBCM43::countReceived(const UInt8 *buffer, const UInt8 *frame)
{
   if (!fTransmitReady || memcmp(frame + 4, fSPROM.address, 6))
      return;
   bool ofdm = OSReadLittleInt16(buffer, 4) & kReceiveOFDM;
   if (ofdm)
      fOFDMFrames++;
   if (++(ofdm ? fUnmeasuredOFDM : fUnmeasuredCCK) % kSampleFrames == 0)
      checkPower();
   barUnmeasured();
}

static SInt32 riseSince(UInt32 from, UInt32 to)
{
   return from > to ? kQuarterDBPerStep * (SInt32)(from - to) : 0;
}

void OpenBCM43::resetPower(void)
{
   fPowerStep = kStrongestStep;
   fPowerHeld = false;
   fStepSamplesCCK = fStepSamplesOFDM = 0;
   fStepCCK = fStepOFDM = kPowerUnknown;
   fHighestCCK = fHighestOFDM = kPowerUnknown;
   for (UInt32 i = 0; i < kPowerSteps; i++)
      fPeakCCK[i] = fPeakOFDM[i] = kPowerUnknown;
   fStrongestAllowed = 0;
}

void OpenBCM43::holdPower(const char *why)
{
   IOLog("OpenBCM43: %s, transmit power back to the strongest attenuation and held\n", why);
   fPowerHeld = true;
   fPowerStep = kStrongestStep;
   setTransmitAttenuation(kStrongestBaseband, kStrongestRadio);
}

void OpenBCM43::adjustPower(void)
{
   bool cck = fStepSamplesCCK > 0, ofdm = fStepSamplesOFDM > 0;
   SInt32 target = fPowerLimit - kPowerMargin;
   SInt32 idle = fPowerTable[fSPROM.idleTSSI > 63 ? 63 : fSPROM.idleTSSI];
   SInt32 blind = (SInt32)kStrongestStep - (fPowerLimit - idle) / kQuarterDBPerStep;
   UInt32 step = fPowerStep, baseband, radio;
   SInt32 peakCCK = fPeakCCK[step], peakOFDM = fPeakOFDM[step];
   SInt32 highest = peakCCK > peakOFDM ? peakCCK : peakOFDM;

   if (!fTransmitReady || fPowerHeld || fStepSamplesCCK + fStepSamplesOFDM < (highest > target ? 1 : kStepSamples))
      return;
   if ((cck && fStepCCK != kPowerUnknown && fLastPower > fStepCCK + kJumpMargin + riseSince(fStepCCKAt, step)) ||
         (ofdm && fStepOFDM != kPowerUnknown && fOFDMPower > fStepOFDM + kJumpMargin + riseSince(fStepOFDMAt, step))) {
      holdPower("an estimate rose more than 2.5 dB beyond 0.5 dB a step");
      return;
   }
   if (peakCCK != kPowerUnknown) {
      fStepCCK = peakCCK;
      fStepCCKAt = step;
   }
   if (peakOFDM != kPowerUnknown) {
      fStepOFDM = peakOFDM;
      fStepOFDMAt = step;
   }
   fStepSamplesCCK = fStepSamplesOFDM = 0;
   SInt32 cckBound = fStepCCK + riseSince(fStepCCKAt, step), ofdmBound = fStepOFDM + riseSince(fStepOFDMAt, step);
   if (peakCCK == kPowerUnknown && (fStepCCK == kPowerUnknown || ofdmBound + kModulationGap < cckBound))
      cckBound = ofdmBound + kModulationGap;
   if (peakOFDM == kPowerUnknown && (fStepOFDM == kPowerUnknown || cckBound + kModulationGap < ofdmBound))
      ofdmBound = cckBound + kModulationGap;
   if (highest > target && step < kStrongestStep) {
      step++;
      if (step > fStrongestAllowed)
         fStrongestAllowed = step;
   } else if (cckBound < target - kPowerHysteresis && ofdmBound < target - kPowerHysteresis && step > fStrongestAllowed) {
      if ((SInt32)step <= blind && highest <= idle) {
         holdPower("the power detector still reads its idle level where the limit could be reached");
         return;
      }
      step--;
   }
   if (step == fPowerStep)
      return;
   fPowerStep = step;
   attenuationAt(step, &baseband, &radio);
   setTransmitAttenuation(baseband, radio);
   for (UInt32 where = kSharedTSSICCK; where <= kSharedTSSICCK + 2; where += 2)
      writeMemory16(kMemoryShared, where, 0x7F7F);
   for (UInt32 where = kSharedTSSIOFDM; where <= kSharedTSSIOFDM + 2; where += 2)
      writeMemory16(kMemoryShared, where, 0x7F7F);
}
