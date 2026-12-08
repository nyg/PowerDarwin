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

static void prepare(OpenBCM43 &driver)
{
   driver.phy[kPHYDACControl] = 0xFFC3 | (4 << 2);
   driver.radio[0x43] = 10;
   driver.shm[kSharedRadioAttenuation / 2] = 10;
   driver.shm[kSharedTSSICCK / 2] = 0x3A3A;
   driver.shm[kSharedTSSIOFDM / 2 + 1] = 0x1A1A;
   driver.fUnmeasuredCCK = 5;
   driver.fUnmeasuredOFDM = 3;
}

static void testBringUp(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   // When
   bool ready = driver.calibrateTransmit();
   // Then
   expect("transmission is ready, with the burst at the idle level", ready && driver.fPowerTableValid && driver.fIdleTSSI == 58);
   expect("the power is reset once, while the attenuation of before is still set", driver.powerResets == 1 &&
      driver.resetBaseband == 4 && driver.resetRadio == 10);
   expect("then the strongest attenuation is set in the PHY, the shared memory and the radio",
      driver.phy[kPHYDACControl] == (0xFFC3 | (kStrongestBaseband << 2)) && driver.shm[kSharedRadioAttenuation / 2] == kStrongestRadio &&
      driver.radio[0x43] == kStrongestRadio && driver.fBaseband == kStrongestBaseband && driver.fRadio == kStrongestRadio);
   expect("with the default magnitude and no bias", driver.radio[0x52] == 0x40);
   expect("the one burst goes out at it", driver.bursts == 1 && driver.fBursts == 1 &&
      driver.burstBaseband == kStrongestBaseband && driver.burstRadio == kStrongestRadio);
   expect("the detector's words and the counts of frames without a reading start again",
      driver.shm[kSharedTSSICCK / 2] == 0x7F7F && driver.shm[kSharedTSSICCK / 2 + 1] == 0x7F7F &&
      driver.shm[kSharedTSSIOFDM / 2] == 0x7F7F && driver.shm[kSharedTSSIOFDM / 2 + 1] == 0x7F7F &&
      driver.fUnmeasuredCCK == 0 && driver.fUnmeasuredOFDM == 0);
   expect("the MAC is left alone at bring-up", driver.suspends == 0 && driver.resumes == 0);
}

static void testBringUpRefused(void)
{
   // Given
   OpenBCM43 loud, channel, noTable;
   prepare(loud);
   prepare(channel);
   prepare(noTable);
   loud.phy[kPHYTSSI] = 30;
   channel.fChannel = 12;
   noTable.fSPROM.pa0[1] = 0xFFFF;
   // When
   bool loudReady = loud.calibrateTransmit(), channelReady = channel.calibrateTransmit(), tableReady = noTable.calibrateTransmit();
   // Then
   expect("a burst away from the idle level stops the bring-up", !loudReady && loud.bursts == 1);
   expect("a channel above 11 sends nothing", !channelReady && channel.bursts == 0 && channel.radio[0x43] == 10);
   expect("no power table sends nothing", !tableReady && noTable.bursts == 0 && noTable.radio[0x43] == 10);
}

static void testTransmitAttenuation(void)
{
   // Given
   OpenBCM43 driver;
   prepare(driver);
   driver.calibrateTransmit();
   driver.running = true;
   // When
   driver.setTransmitAttenuation(3, 7);
   // Then
   expect("a new attenuation is written with the MAC suspended, and the MAC resumes", driver.suspends == 1 && driver.resumes == 1 &&
      driver.writesRunning == 0 && driver.running);
   expect("into the baseband field, the shared radio attenuation and the radio",
      driver.phy[kPHYDACControl] == (0xFFC3 | (3 << 2)) && driver.shm[kSharedRadioAttenuation / 2] == 7 && driver.radio[0x43] == 7 &&
      driver.fBaseband == 3 && driver.fRadio == 7);

   // Given
   OpenBCM43 stuck;
   prepare(stuck);
   stuck.calibrateTransmit();
   stuck.running = true;
   stuck.suspendFails = true;
   // When
   stuck.setTransmitAttenuation(3, 7);
   // Then
   expect("a MAC that does not say it has stopped is not resumed", stuck.suspends == 1 && stuck.resumes == 0 && stuck.radio[0x43] == 7);
}

int main(void)
{
   testBringUp();
   testBringUpRefused();
   testTransmitAttenuation();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
