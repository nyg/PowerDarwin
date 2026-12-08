// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"

static int sFailures, sChecks;

static void expect(const char *name, bool condition)
{
   sChecks++;
   if (!condition) {
      sFailures++;
      printf("FAIL %s\n", name);
   }
}

static const UInt16 sKept[] = { kPHYCRS0, kPHYCCKBasebandConfig, kPHYRFOver, kPHYRFOverValue, kPHYAnalogOver, kPHYAnalogOverValue,
   0x5A, 0x59, 0x58, 0x0A, 0x03, kPHYPGAControl, kPHYClassControl, 0x3E, 0x2A, kPHYSyncControl };

static void prepare(OpenBCM43 &driver)
{
   for (UInt32 n = 0; n < sizeof(sKept) / sizeof(sKept[0]); n++)
      if (sKept[n] != kPHYPGAControl)
         driver.phy[sKept[n]] = 0xE996 ^ n;
   driver.phy[kPHYDACControl] = 0x8001;
   driver.phy[0x2B] = 0x0042;
   driver.phy[0x36] = 0x0ABC;
   driver.radio[0x7A] = 0x00A5;
   driver.mmio[kPHYAntennaDiversity] = 0x0123;
   driver.mmio[kPHYChannelExtension] = 0x0456;
   driver.tuned = driver.fChannel;
}

static bool kept(OpenBCM43 &driver)
{
   for (UInt32 n = 0; n < sizeof(sKept) / sizeof(sKept[0]); n++)
      if (driver.phy[sKept[n]] != (sKept[n] == kPHYPGAControl ? 0x00C0 : 0xE996 ^ n))
         return false;
   return driver.radio[0x7A] == 0x00A5 && driver.mmio[kPHYAntennaDiversity] == 0x0123 && driver.mmio[kPHYChannelExtension] == 0x0456;
}

static SInt32 spread(SInt32 i, SInt32 q, UInt32 baseband, UInt32 radio)
{
   SInt32 di = i - OpenBCM43::targetI(baseband, radio), dq = q - OpenBCM43::targetQ(baseband, radio);
   return di * di + dq * dq;
}

static bool near(OpenBCM43 &driver, UInt32 baseband, UInt32 radio)
{
   SInt32 i = (SInt8)(driver.phy[kPHYLOControl] >> 8), q = (SInt8)(driver.phy[kPHYLOControl] & 0xFF);
   return abs(i - OpenBCM43::targetI(baseband, radio)) <= 1 && abs(q - OpenBCM43::targetQ(baseband, radio)) <= 1 &&
      i == driver.fLOI && q == driver.fLOQ;
}

static void testCalibrationAtJoin(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.phy[kPHYLOControl] = 0x0303;
   driver.burstTSSI[2] = 61;
   // When
   bool ready = driver.calibrateTransmit();
   // Then
   expect("transmission is ready", ready && driver.fLOReady && driver.fPowerTableValid);
   expect("the first burst goes out without an LO", driver.burstLO[0] == 0);
   expect("the idle level is read on the last burst, with the LO found and the bias in place, as bwn does",
      driver.fIdleTSSI == 61 && driver.burstLO[2] == driver.phy[kPHYLOControl] && driver.burstLO[2] != 0);
   expect("the loopback gain is where the leakage is first reached", driver.fLoopbackGain == 5 * 6 - 11 && driver.fSwitchGain == 0x18 * 2);
   expect("bias and magnitude are those with the least feedthrough", driver.fBias == 5 && driver.fMagnitude == 0x40 && driver.radio[0x52] == 0x45);
   expect("bias goes to the CCK register too", driver.phy[0x36] == 0x5ABC);
   expect("every bias and magnitude is tried once", driver.biasFeeds.count == 18);
   expect("bias is measured at baseband 2 and bwn's radio attenuation, on channel 6, without the mixer",
      !driver.biasFeeds.odd && driver.biasFeeds.baseband == 2 && driver.biasFeeds.radio == 1 && driver.biasFeeds.pga == 0 &&
      driver.biasFeeds.channel == 6 && !driver.biasFeeds.mixed);
   expect("the LO is searched at the strongest attenuation on channel 6, without the mixer",
      driver.searchFeeds.count > 0 && !driver.searchFeeds.odd && driver.searchFeeds.baseband == kStrongestBaseband &&
      driver.searchFeeds.radio == kStrongestRadio && driver.searchFeeds.channel == 6 && !driver.searchFeeds.mixed);
   expect("the LO found is next to the least leakage", near(driver, kStrongestBaseband, kStrongestRadio));
   static const SInt8 sFirstI[9] = { 0, 3, 3, 3, 0, -3, -3, -3, 0 }, sFirstQ[9] = { 0, 3, 0, -3, -3, -3, 0, 3, 3 };
   bool first = true;
   for (UInt32 n = 0; n < 9; n++)
      first = first && driver.searchFeeds.i[n] == sFirstI[n] && driver.searchFeeds.q[n] == sFirstQ[n];
   expect("the search starts at no LO and tries the 8 neighbours 3 steps away in bwn's order", first);
   expect("the search starts at the receive gain for the attenuation and the loopback gain",
      driver.searchFeeds.lna == 2 && driver.searchFeeds.pga == 2);
   expect("three bursts, all on the network's channel at the strongest attenuation",
      driver.bursts == 3 && driver.burstChannel == 5 && driver.burstBaseband == kStrongestBaseband && driver.burstRadio == kStrongestRadio);
   expect("the radio goes to channel 6 and back", driver.tunes == 2 && driver.tuned == 5 && driver.fChannel == 5);
   expect("saved registers are restored", kept(driver));
   expect("attenuation is back at the strongest", ((driver.phy[kPHYDACControl] >> 2) & 0xF) == kStrongestBaseband &&
      (driver.phy[kPHYDACControl] & ~0x3C) == 0x8001 && driver.radio[0x43] == kStrongestRadio);
   expect("bwn's registers after the LO", driver.phy[0x2B] == 0x1003 && driver.phy[0x2E] == 0xC078 && driver.phy[0x2F] == 0x0202 &&
      driver.phy[kPHYLOMask] == 0x8078);
   expect("one calibration, at second 0", driver.fLOCalibrations == 1 && driver.fLO[kStrongestBaseband][kStrongestRadio].valid &&
      driver.fLO[kStrongestBaseband][kStrongestRadio].second == 0);
   expect("the MAC is left alone at bring-up", driver.suspends == 0 && driver.resumes == 0);
   expect("the first bias differs from the default, so the power readings start again at the same step",
      driver.restarts == 1 && driver.strongestRestarts == 0);
   expect("the climb starts again from the strongest attenuation at each bring-up", driver.powerResets == 1);
}

static void testBiasAtAnotherAttenuation(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.calibrateTransmit();
   driver.running = true;
   for (UInt32 s = 0; s < 177; s++)
      driver.refreshLO();
   UInt32 biasFeeds = driver.biasFeeds.count;
   driver.radio[0x43] |= 0x10;
   // When
   driver.setTransmitAttenuation(3, 7);
   // Then
   expect("a calibration that measures bias again at another attenuation", driver.biasFeeds.count == biasFeeds + 18 &&
      driver.biasFeeds.baseband == 2 && driver.biasFeeds.radio == 1);
   expect("leaves the pair's attenuation, without the mixer, when the MAC resumes", driver.radio[0x43] == 7 &&
      driver.phy[kPHYDACControl] == (0x8001 | (3 << 2)) && driver.fBaseband == 3 && driver.fRadio == 7 && driver.running);
   expect("with the pair's LO and the measured bias and magnitude", near(driver, 3, 7) && driver.radio[0x52] == 0x45 && driver.tuned == 5);
}

static void testBiasStopsAtZero(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.bestBias = 0;
   // When
   driver.calibrateTransmit();
   // Then
   expect("bias 0 ends each magnitude's tries", driver.fBias == 0 && driver.fMagnitude == 0x70 && driver.biasFeeds.count == 6 &&
      driver.radio[0x52] == 0x70);
}

static void testReceiveGain(void)
{
   static const struct { SInt32 trsw, gain; UInt16 lna, pga; bool load; } sCases[] = {
      { 48, 54, 2, 2, true }, { 48, 10, 2, 0, true }, { 48, 30, 0, 2, false }, { 48, -5, 2, 0, true },
      { 6, 3, 0, 0, false }, { 6, 200, 2, 10, true }
   };

   for (UInt32 n = 0; n < sizeof(sCases) / sizeof(sCases[0]); n++) {
      // Given
      OpenBCM43 driver;
      driver.fSwitchGain = sCases[n].trsw;
      driver.radio[0x7A] = sCases[n].load ? 0x00F0 : 0x00F8;
      // When
      driver.selectReceiveGain(sCases[n].gain);
      // Then
      expect("receive gains follow bwn's split", driver.fLNAGain == sCases[n].lna && driver.fPGAGain == sCases[n].pga &&
         driver.radio[0x7A] == (sCases[n].load ? 0x00F8 : 0x00F0));
   }
}

static void testSearchGain(void)
{
   // Given
   OpenBCM43 quiet, loud;
   quiet.fixed = loud.fixed = true;
   loud.fixedQ = -30;
   quiet.phy[kPHYLOMask] = loud.phy[kPHYLOMask] = 0xC078;
   SInt32 quietGain = 10, loudGain = 10, i = 0, q = 0;
   // When
   quiet.searchLO(&i, &q, &quietGain);
   // Then
   expect("a quiet LO raises the gain by 3 twice in each of 3 rounds", quietGain == 28 && i == 0 && q == 0);
   // When
   i = q = 0;
   loud.searchLO(&i, &q, &loudGain);
   // Then
   expect("toward lower Q only a round's first probe moves, so a far LO ends 3 + 2 + 2 + 1 steps out, the gain 6 lower each round",
      loudGain == -14 && i == 0 && q == -8);
}

static void testLoopbackGains(void)
{
   static const struct { UInt32 at, from, boost; SInt32 loopback, trsw; UInt32 radio, pga; } sCases[] = {
      { 66, 0, 18, 66 - 11, 2 * (0x1B - 3 * 6), 0, 2 },
      { 500, 0, 18, 16 * 6 - 15 * 4 - 11, 2 * (0x1B - 3 * 8), 0, 0 },
      { 10, 3, 0, 4 * 6 - 3 * 4 - 11, 2 * 0x18, 3, 0 }
   };

   for (UInt32 n = 0; n < sizeof(sCases) / sizeof(sCases[0]); n++) {
      // Given
      OpenBCM43 driver;
      prepare(driver);
      driver.reachAt = sCases[n].at;
      driver.reachFrom = sCases[n].from;
      driver.switchBoost = sCases[n].boost;
      // When
      bool ready = driver.calibrateTransmit();
      // Then
      expect("the loopback and TR switch gains follow the leakage", ready && driver.fLoopbackGain == sCases[n].loopback &&
         driver.fSwitchGain == sCases[n].trsw);
      expect("bias is measured where bwn puts it", driver.biasFeeds.radio == sCases[n].radio && driver.biasFeeds.pga == sCases[n].pga &&
         driver.biasFeeds.baseband == 2 && !driver.biasFeeds.odd);
      expect("registers come back after any loopback gain", kept(driver) && driver.tuned == 5);
      expect("the LO is found whatever the loopback gain", near(driver, kStrongestBaseband, kStrongestRadio));
   }
}

static void testEveryAttenuation(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.calibrateTransmit();
   driver.running = true;
   UInt32 found = 0, close = 0, lowered = 0, bursts = 0, tunes = 0, calibrations = 0, elsewhere = 0;
   // When
   for (UInt32 bb = 0; bb <= kStrongestBaseband; bb++)
      for (UInt32 rf = 0; rf <= kStrongestRadio; rf++) {
         if (bb == kStrongestBaseband && rf == kStrongestRadio)
            continue;
         UInt32 before = driver.fLOCalibrations, burstsBefore = driver.bursts, tunesBefore = driver.tunes;
         driver.searchFeeds.count = driver.searchFeeds.odd = 0;
         driver.setTransmitAttenuation(bb, rf);
         calibrations += driver.fLOCalibrations - before;
         bursts += driver.bursts - burstsBefore;
         tunes += driver.tunes - tunesBefore;
         if (driver.burstChannel != 5 || driver.burstBaseband != bb || driver.burstRadio != rf || driver.searchFeeds.odd ||
               driver.searchFeeds.baseband != bb || driver.searchFeeds.radio != rf || driver.searchFeeds.channel != 6)
            elsewhere++;
         if (abs(OpenBCM43::targetI(bb, rf)) <= 6 && abs(OpenBCM43::targetQ(bb, rf)) <= 6) {
            close++;
            found += near(driver, bb, rf);
         }
         lowered += spread(driver.fLOI, driver.fLOQ, bb, rf) < spread(0, 0, bb, rf);
      }
   // Then
   expect("each new attenuation is calibrated once, with one burst and one trip to channel 6",
      calibrations == 191 && bursts == 191 && tunes == 382);
   expect("each burst is at its own attenuation on the network's channel, each search at it on channel 6", elsewhere == 0);
   expect("every LO found leaks less than none", lowered == 191);
   expect("every least leakage within 6 steps of none is found or next to it", close == 29 && found == close);
   expect("the MAC is suspended for each and the radio never tuned while it runs",
      driver.suspends == 191 && driver.resumes == 191 && driver.tunedRunning == 0 && driver.running);
   expect("bias is measured once", driver.biasFeeds.count == 18);
   expect("registers come back after all of them", driver.tuned == 5 && driver.radio[0x7A] == 0x00A5 && driver.phy[kPHYPGAControl] == 0x00C0);
}

static void testCache(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.calibrateTransmit();
   driver.running = true;
   UInt32 tunes = driver.tunes;
   // When
   driver.setTransmitAttenuation(kStrongestBaseband, kStrongestRadio);
   // Then
   expect("the same attenuation again needs no calibration", driver.tunes == tunes && driver.fLOCalibrations == 1 &&
      near(driver, kStrongestBaseband, kStrongestRadio));
   // When
   driver.setTransmitAttenuation(2, 10);
   UInt16 at210 = driver.phy[kPHYLOControl];
   driver.setTransmitAttenuation(kStrongestBaseband, kStrongestRadio);
   // Then
   expect("going back takes the kept LO", driver.fLOCalibrations == 2 && driver.tunes == tunes + 2 &&
      near(driver, kStrongestBaseband, kStrongestRadio));
   // When
   driver.setTransmitAttenuation(2, 10);
   // Then
   expect("and so does going forward again", driver.fLOCalibrations == 2 && driver.phy[kPHYLOControl] == at210);
   // When
   driver.running = false;
   tunes = driver.tunes;
   bool ready = driver.calibrateTransmit();
   driver.running = true;
   driver.setTransmitAttenuation(2, 10);
   // Then
   expect("a new bring-up forgets every LO and the bias", ready && driver.fLOCalibrations == 4 && driver.tunes == tunes + 4 &&
      driver.biasFeeds.count == 36 && driver.fLOSeconds == 0);
   expect("and starts the power's climb again", driver.powerResets == 2);
}

static void testNotReady(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   // When
   driver.setTransmitAttenuation(3, 4);
   for (UInt32 s = 0; s < 60; s++)
      driver.refreshLO();
   // Then
   expect("no LO before transmission is calibrated", driver.tunes == 0 && driver.bursts == 0 && driver.fLOCalibrations == 0 &&
      driver.phy[kPHYLOControl] == 0);

   // Given
   OpenBCM43 idle;
   prepare(idle);
   idle.phy[kPHYTSSI] = 30;
   // When
   bool ready = idle.calibrateTransmit();
   // Then
   expect("a burst above the idle level stops before the LO", !ready && !idle.fLOReady && idle.tunes == 0 && idle.bursts == 1 &&
      idle.biasFeeds.count == 0 && idle.searchFeeds.count == 0);

   // Given
   OpenBCM43 shifted;
   prepare(shifted);
   shifted.burstTSSI[2] = 30;
   // When
   ready = shifted.calibrateTransmit();
   // Then
   expect("a burst above the idle level after the LO stops the bring-up and the LO", !ready && !shifted.fLOReady &&
      shifted.bursts == 3 && shifted.fIdleTSSI == 30);

   // Given
   OpenBCM43 noTable;
   prepare(noTable);
   noTable.fSPROM.pa0[1] = 0xFFFF;
   // When
   ready = noTable.calibrateTransmit();
   // Then
   expect("no power table, no burst and no LO", !ready && noTable.bursts == 0 && noTable.tunes == 0);
}

static void testRefresh(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.calibrateTransmit();
   driver.running = true;
   UInt32 tunes = driver.tunes;
   // When
   for (UInt32 s = 0; s < 10; s++)
      driver.refreshLO();
   driver.setTransmitAttenuation(10, 15);
   driver.setTransmitAttenuation(kStrongestBaseband, kStrongestRadio);
   for (UInt32 s = 10; s < 29; s++)
      driver.refreshLO();
   // Then
   expect("nothing is refreshed before 28 s", driver.fLOCalibrations == 2 && driver.tunes == tunes + 2 && driver.fLOSeconds == 29);
   // When
   driver.refreshLO();
   // Then
   expect("at 30 s the LO in use is calibrated again", driver.fLOCalibrations == 3 && driver.tunes == tunes + 4 &&
      driver.fLO[kStrongestBaseband][kStrongestRadio].second == 30 && driver.fLO[10][15].valid &&
      driver.suspends == 3 && driver.resumes == 3 && driver.tunedRunning == 0 && driver.running);
   expect("with its LO written again", near(driver, kStrongestBaseband, kStrongestRadio) && driver.tuned == 5);
   // When
   for (UInt32 s = 30; s < 45; s++)
      driver.refreshLO();
   // Then
   expect("at 45 s an old LO not in use is dropped, without a calibration", !driver.fLO[10][15].valid && driver.fLOCalibrations == 3);
   // When
   driver.setTransmitAttenuation(10, 15);
   driver.setTransmitAttenuation(kStrongestBaseband, kStrongestRadio);
   // Then
   expect("a dropped LO is calibrated again when it is used", driver.fLOCalibrations == 4 && driver.fLO[10][15].valid);
   // When
   UInt32 biasFeeds = driver.biasFeeds.count, calibrations = driver.fLOCalibrations;
   for (UInt32 s = 45; s < 176; s++)
      driver.refreshLO();
   // Then
   expect("the LO in use is calibrated again every 30 s", driver.fLOCalibrations == calibrations + 4);
   expect("bias is not measured again within 176 s", driver.biasFeeds.count == biasFeeds);
   expect("calibrations that keep bias and magnitude leave the power readings alone", driver.restarts == 1);
   // When
   driver.bestMagnitude = 0x70;
   driver.bestBias = 1;
   for (UInt32 s = 176; s < 180; s++)
      driver.refreshLO();
   // Then
   expect("bias is measured again after 176 s", driver.fLOCalibrations == calibrations + 5 && driver.biasFeeds.count == biasFeeds + 18 &&
      driver.fBias == 1 && driver.fMagnitude == 0x70 && driver.radio[0x52] == 0x71);
   expect("a new magnitude sends the power back to the strongest attenuation", driver.restarts == 2 && driver.strongestRestarts == 1);
   // When
   driver.bestBias = 2;
   for (UInt32 s = 180; s < 360; s++)
      driver.refreshLO();
   // Then
   expect("a new bias alone starts the readings again without going back", driver.fBias == 2 && driver.fMagnitude == 0x70 &&
      driver.restarts == 3 && driver.strongestRestarts == 1);
}

static void testExternalLNA(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.fSPROM.boardFlags = kBoardFlagExternalLNA;
   // When
   bool ready = driver.calibrateTransmit();
   // Then
   expect("an external LNA is overridden on in every measurement", ready && driver.biasFeeds.externalLNA == driver.biasFeeds.count &&
      driver.searchFeeds.externalLNA == driver.searchFeeds.count && kept(driver));
}

int main(void)
{
   testCalibrationAtJoin();
   testBiasStopsAtZero();
   testBiasAtAnotherAttenuation();
   testReceiveGain();
   testSearchGain();
   testLoopbackGains();
   testEveryAttenuation();
   testCache();
   testNotReady();
   testRefresh();
   testExternalLNA();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
