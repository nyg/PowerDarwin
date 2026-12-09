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

bool OpenBCM43::receiveOne(bool mine, bool ofdm)
{
   if (chip.receiveSlot * kDMADescriptorBytes == chip.receiveIndex)
      return false;
   UInt8 *buffer = fReceiveBuffers.bytes + chip.receiveSlot * kReceiveBufferBytes;
   OSWriteLittleInt16(buffer, 0, 200);
   OSWriteLittleInt16(buffer, 4, ofdm ? kReceiveOFDM : 0);
   memset(buffer + kReceiveHeaderOffset, 0, 64);
   if (mine)
      memcpy(buffer + kReceiveHeaderOffset + kPLCPBytes + 4, fSPROM.address, 6);
   chip.receiveSlot = (chip.receiveSlot + 1) % kReceiveSlots;
   chip.dmaReason |= kDMAReasonReceived;
   chip.reason |= kInterruptDMA;
   return true;
}

void OpenBCM43::finish(bool known)
{
   UInt8 frame[64];

   memset(frame, 0, sizeof(frame));
   UInt32 index = fTransmitNext;
   sendFrame(frame, sizeof(frame), 2);
   push(known ? index : 40);
   if (chip.samplesCCK)
      memset((UInt8 *)chip.shared + kSharedTSSICCK, 58, 4);
}

void OpenBCM43::push(UInt32 index, UInt32 tries)
{
   chip.fifo[chip.statuses % kTestStatusDepth] = ((kTransmitEngine + 1) << 28) | ((index * 2 + 1) << 16) | (tries << 12) | kTransmitStatusAcked | kTransmitStatusValid;
   chip.statuses++;
   chip.reason |= kInterruptTransmitted;
}

void OpenBCM43::complete(UInt32 frames)
{
   for (UInt32 i = 0; i < frames && chip.pending; i++) {
      push(chip.done);
      chip.done = (chip.done + 1) % kTransmitFrames;
      chip.pending--;
      if (chip.samplesCCK)
         memset((UInt8 *)chip.shared + kSharedTSSICCK, 58, 4);
   }
}

void OpenBCM43::report(bool known)
{
   finish(known);
   handleInterrupt();
}

static UInt32 fill(OpenBCM43 &driver, UInt32 frames)
{
   UInt32 taken = 0;

   while (taken < frames && driver.receiveOne(false, false))
      taken++;
   return taken;
}

static void testReceiveRing(void)
{
   for (UInt32 before = 0; before < kReceiveSlots; before += 7) {
      // Given
      OpenBCM43 driver;
      driver.startReceive();
      UInt32 drained = fill(driver, before);
      if (drained)
         driver.handleInterrupt();
      // When
      UInt32 taken = fill(driver, 100);
      driver.handleInterrupt();
      // Then
      expect("the chip never gets the last free slot", taken == kReceiveSlots - 1);
      expect("a full ring is drained", driver.handled == before + taken);
      // When
      UInt32 again = fill(driver, 100);
      driver.handleInterrupt();
      // Then
      expect("reception goes on after a full ring", again == kReceiveSlots - 1 && driver.handled == before + taken + again);
   }
}

static void testLongReception(void)
{
   // Given
   OpenBCM43 driver;
   driver.startReceive();
   UInt32 sent = 0;
   // When
   for (UInt32 i = 0; i < 1000; i++) {
      sent += fill(driver, 1 + i % 40);
      driver.handleInterrupt();
   }
   // Then
   expect("every frame the chip took arrives once", driver.handled == sent && driver.fReceived == sent && driver.fReceiveErrors == 0);
}

static void testStrayInterrupts(void)
{
   for (int kind = 0; kind < 2; kind++) {
      // Given
      OpenBCM43 driver;
      driver.chip.gone = kind == 1;
      // When
      for (int i = 0; i < 999; i++)
         driver.handleInterrupt();
      // Then
      expect("999 stray interrupts change nothing", driver.fWirelessOn && driver.fTransmitReady && driver.left == 0);
      // When
      driver.handleInterrupt();
      // Then
      expect("the 1,000th switches the chip off", !driver.fWirelessOn && driver.tornDown == 1 && driver.left == 1 && driver.fTransmitBarred);
      // When
      driver.handleInterrupt();
      // Then
      expect("nothing after it", driver.tornDown == 1 && driver.chip.touchedOff == 0);
   }
   // Given
   OpenBCM43 idle;
   idle.fStation = kStationIdle;
   // When
   for (int i = 0; i < 1000; i++)
      idle.handleInterrupt();
   // Then
   expect("without a network too", !idle.fWirelessOn && idle.tornDown == 1 && idle.left == 0);
}

static void testDMAError(void)
{
   // Given
   OpenBCM43 driver;
   driver.chip.reason = kInterruptDMA;
   driver.chip.dmaReason = 0x1000;
   // When
   driver.handleInterrupt();
   // Then
   expect("a DMA error switches the chip off", !driver.fWirelessOn && driver.fTransmitBarred && driver.left == 1 && driver.chip.touchedOff == 0);
}

static void testTransmitErrors(void)
{
   // Given
   OpenBCM43 driver;
   // When
   for (int i = 0; i < 7; i++) {
      driver.chip.reason = kInterruptPHYTransmitError;
      driver.handleInterrupt();
   }
   // Then
   expect("7 transmit errors are allowed", driver.fTransmitReady && driver.left == 0);
   // When
   driver.chip.reason = kInterruptPHYTransmitError;
   driver.handleInterrupt();
   // Then
   expect("the 8th switches the chip off", !driver.fWirelessOn && driver.fTransmitBarred && driver.left == 1);
}

static void testBar(void)
{
   for (int kind = 0; kind < 3; kind++) {
      // Given
      OpenBCM43 driver;
      driver.chip.deaf = kind == 1;
      driver.chip.gone = kind == 2;
      // When
      driver.barTransmission();
      // Then
      bool running = driver.chip.control & kMACMicrocodeRun;
      expect(kind == 0 ? "a MAC that suspends is left suspended" : "a MAC that does not suspend has its microcode halted", running == (kind == 0));
      expect("nothing may be sent", !driver.mayTransmit() && driver.fTransmitBarred && driver.fSwitchOff);
      expect("the chip is still on, for what is under way", driver.fWirelessOn && driver.tornDown == 0);
      // When
      driver.chip.control = kMACMicrocodeRun | kMACOn;
      driver.barTransmission();
      // Then
      expect("it is stopped once", driver.chip.control == (UInt32)(kMACMicrocodeRun | kMACOn));
   }
}

static void testBarWhileDraining(void)
{
   for (int kind = 0; kind < 2; kind++) {
      // Given
      OpenBCM43 driver;
      driver.startTransmit();
      driver.startReceive();
      driver.chip.deaf = kind == 1;
      driver.fPowerTable[58] = 41;
      fill(driver, 5);
      // When
      driver.finish(true);
      driver.finish(true);
      driver.handleInterrupt();
      // Then
      expect("a report above the limit switches the chip off in the same interrupt", !driver.fWirelessOn && driver.fTransmitBarred && driver.left == 1 &&
         driver.tornDown == 1 && !strcmp(driver.why, "transmission is off"));
      expect("no report and no frame is taken after it", driver.fTransmitReports == 1 && driver.fReceived == 0 && driver.handled == 0);
      expect("no register is touched after the chip is off", driver.chip.touchedOff == 0);
      expect("the chip could send nothing while it was switched off", !(driver.chip.control & kMACOn) && (kind == 0 || !(driver.chip.control & kMACMicrocodeRun)));
   }
}

static void testBarWhileReceiving(void)
{
   // Given
   OpenBCM43 driver;
   driver.startReceive();
   driver.chip.deaf = true;
   driver.fUnmeasuredOFDM = kMaxUnmeasured - 3;
   // When
   for (int i = 0; i < 10; i++)
      driver.receiveOne(true, true);
   driver.handleInterrupt();
   // Then
   expect("reception stops at the frame that bars", driver.handled == 2 && !driver.fWirelessOn && driver.left == 1);
   expect("and no register is touched after it", driver.chip.touchedOff == 0);
}

static void testUnmeasuredReports(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   // When
   for (int i = 0; i < 200; i++)
      driver.report(true);
   // Then
   expect("reports with estimates go on", driver.fTransmitReady && driver.fPowerSamples == 200 && driver.fUnmeasuredCCK == 0);
   // When
   driver.chip.samplesCCK = false;
   for (int i = 0; i < kMaxUnmeasured - 1; i++)
      driver.report(true);
   // Then
   expect("31 reports without an estimate are allowed", driver.fTransmitReady && driver.fUnmeasuredCCK == kMaxUnmeasured - 1);
   // When
   driver.report(true);
   // Then
   expect("the 32nd switches the chip off", !driver.fWirelessOn && driver.fTransmitBarred && driver.left == 1 && driver.chip.touchedOff == 0);

   // Given
   OpenBCM43 half;
   half.startTransmit();
   half.chip.samplesCCK = false;
   memset((UInt8 *)half.chip.shared + kSharedTSSICCK, 58, 3);
   // When
   for (int i = 0; i < kMaxUnmeasured; i++)
      half.report(true);
   // Then
   expect("one sample of four that stays unset is no estimate", !half.fWirelessOn && half.left == 1);
}

static void testStrangeReports(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   // When
   for (int i = 0; i < 100; i++)
      driver.report(false);
   // Then
   expect("reports of unknown frames leave as many frames out as the chip keeps reports for", driver.fTransmitStrange == 100 &&
      driver.fTransmitQueued == kTransmitOutstanding && driver.fTransmitOutstanding == kTransmitOutstanding);
}

static UInt32 queueFrames(OpenBCM43 &driver)
{
   UInt8 frame[64];
   UInt32 queued = 0;

   memset(frame, 0, sizeof(frame));
   while (driver.sendFrame(frame, sizeof(frame), 2))
      queued++;
   return queued;
}

static void testHeldDrains(void)
{
   static const UInt32 sHolds[] = { 1, 4, 15, 16, 17, 22, 32, 100 };

   for (UInt32 h = 0; h < sizeof(sHolds) / sizeof(sHolds[0]); h++) {
      // Given
      OpenBCM43 driver;
      driver.startTransmit();
      UInt32 queued = 0;
      // When
      for (int round = 0; round < 40; round++) {
         queued += queueFrames(driver);
         for (UInt32 i = 0; i < sHolds[h]; i++) {
            driver.complete(1);
            queued += queueFrames(driver);
         }
         driver.handleInterrupt();
      }
      driver.complete(kTransmitFrames);
      driver.handleInterrupt();
      // Then
      expect("a held drain of any length leaves no more frames out than the chip keeps reports for", driver.chip.mostPending == kTransmitOutstanding);
      expect("and loses no report", driver.fTransmitStrange == 0 && driver.fTransmitReports == queued && driver.fTransmitAcked == queued &&
         driver.fTransmitOutstanding == 0 &&
         queued >= 40 * (sHolds[h] < kTransmitOutstanding ? sHolds[h] : kTransmitOutstanding));
   }
}

static void testReplyAtTheCap(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   driver.startReceive();
   driver.replyToFrames = true;
   queueFrames(driver);
   UInt32 refused = driver.fTransmitRefused;
   driver.complete(1);
   driver.receiveOne(false, false);
   // When
   driver.handleInterrupt();
   // Then
   expect("an interrupt drains the reports before it takes the frames, so a reply to a frame finds the room a report freed",
      driver.handled == 1 && driver.replies == 1 && driver.fTransmitOutstanding == kTransmitOutstanding && driver.fTransmitRefused == refused);
   // When
   driver.receiveOne(false, false);
   driver.handleInterrupt();
   // Then
   expect("a frame that comes alone while the cap is reached gets no room for its reply", driver.handled == 2 && driver.replies == 1 &&
      driver.fTransmitRefused == refused + 1);
}

static void testOverflow(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   UInt32 first = 15;
   for (UInt32 i = 0; i <= kTestStatusDepth; i++) {
      UInt32 slot = (first + i) % kTransmitFrames;
      driver.fTransmitBusy[slot] = true;
      driver.push(slot);
   }
   driver.fTransmitOutstanding = kTestStatusDepth + 1;
   driver.fTransmitNext = (first + kTestStatusDepth + 1) % kTransmitFrames;
   // When
   driver.handleInterrupt();
   // Then
   expect("17 reports held lose the oldest and give the newest twice, as the chip does", driver.fTransmitReports == kTestStatusDepth + 1 &&
      driver.fTransmitAcked == kTestStatusDepth && driver.fTransmitStrange == 1 && driver.fTransmitBusy[first] && driver.fTransmitOutstanding == 1);
}

static void reportSlot(OpenBCM43 &driver, UInt32 index)
{
   driver.push(index);
   driver.handleInterrupt();
}

static void testReportsTeachTheirStep(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   UInt8 frame[64];
   memset(frame, 0, sizeof(frame));
   UInt32 first = driver.fTransmitNext;
   driver.sendFrame(frame, sizeof(frame), 22, 3);
   driver.sendFrame(frame, sizeof(frame), 2, 0);
   driver.sendFrame(frame, sizeof(frame), 2);
   // When
   reportSlot(driver, first + 1);
   // Then
   expect("a report teaches the step its frame was sent at", driver.learned == 1 && driver.learnedStep == 0);
   // When
   reportSlot(driver, first);
   // Then
   expect("whatever was sent after it", driver.learned == 2 && driver.learnedStep == 3);
   // When
   reportSlot(driver, first + 2);
   // Then
   expect("a frame sent outside the rate control is reported as such", driver.learned == 3 && driver.learnedStep == kRateNone);
}

static void testOFDMFrames(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   UInt8 frame[64];
   memset(frame, 0, sizeof(frame));
   UInt32 index = driver.fTransmitNext;
   UInt8 *header = driver.fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   // When
   driver.sendFrame(frame, sizeof(frame), 108, 9);
   // Then
   expect("a frame at 54 Mbit/s gets bwn's OFDM header: encoding, rate code and PLCP",
      (OSReadLittleInt16(header, kHeaderPHYControl) & kTransmitPHYOFDM) && header[kHeaderPHYRate] == 0xC && header[kHeaderFrameTypes] == 1 &&
      OSReadLittleInt32(header, kHeaderPLCP) == (0xCu | (68u << 5)) && OSReadLittleInt32(header, kHeaderFallbackPLCP) == (0xCu | (68u << 5)));
   // When
   memset((UInt8 *)driver.chip.shared + kSharedTSSIOFDM, 26, 4);
   driver.chip.samplesCCK = false;
   reportSlot(driver, index);
   // Then
   expect("its report counts as an OFDM frame sent, and the OFDM detector's estimate covers it",
      driver.learnedStep == 9 && driver.fOFDMSent == 1 && driver.fUnmeasuredOFDM == 0 && driver.fUnmeasuredCCK == 0 && driver.fOFDMSamples == 1 && driver.fTransmitReady);
   // Given
   OpenBCM43 unseen;
   unseen.startTransmit();
   unseen.chip.samplesCCK = false;
   // When
   for (int i = 0; i < kMaxUnmeasured; i++) {
      UInt32 slot = unseen.fTransmitNext;
      unseen.sendFrame(frame, sizeof(frame), 108, 9);
      reportSlot(unseen, slot);
   }
   // Then
   expect("32 OFDM frames sent with no OFDM estimate switch the chip off", !unseen.fWirelessOn && unseen.fTransmitBarred && unseen.fOFDMSent == kMaxUnmeasured);
}

static void testFallbackHeader(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   UInt8 frame[64];
   memset(frame, 0, sizeof(frame));
   UInt32 index = driver.fTransmitNext;
   UInt8 *header = driver.fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   // When
   driver.sendFrame(frame, sizeof(frame), 108, 9, 36, 5);
   // Then
   expect("a frame at 54 Mbit/s with 18 Mbit/s as fallback gets both PLCPs, and the OFDM fallback type",
      OSReadLittleInt32(header, kHeaderPLCP) == (0xCu | (68u << 5)) && OSReadLittleInt32(header, kHeaderFallbackPLCP) == (0xEu | (68u << 5)) &&
      header[kHeaderFrameTypes] == 1 && (OSReadLittleInt16(header, kHeaderPHYControl) & kTransmitPHYOFDM));
   expect("both durations cover an OFDM acknowledgement at 6 Mbit/s",
      OSReadLittleInt16(header, kTransmitBodyOffset + 2) == 60 && OSReadLittleInt16(header, kHeaderFallbackDuration) == 60);
   // When
   driver.push(index, 5);
   driver.handleInterrupt();
   // Then
   expect("its report gives the rate control both steps and the tries", driver.learnedStep == 9 && driver.learnedFallback == 5 && driver.learnedTries == 5);
   // When
   index = driver.fTransmitNext;
   header = driver.fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   driver.sendFrame(frame, sizeof(frame), 24, 4, 22, 3);
   // Then
   expect("a frame at 12 Mbit/s with 11 Mbit/s as fallback keeps OFDM for itself and gets a CCK fallback",
      (OSReadLittleInt16(header, kHeaderPHYControl) & kTransmitPHYOFDM) && header[kHeaderFrameTypes] == 0 && header[kHeaderFallbackPLCP] == 0x6E);
   expect("its own duration covers an OFDM acknowledgement, its fallback's a CCK one at 1 Mbit/s",
      OSReadLittleInt16(header, kTransmitBodyOffset + 2) == 60 && OSReadLittleInt16(header, kHeaderFallbackDuration) == 314);
   // When
   index = driver.fTransmitNext;
   header = driver.fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   driver.sendFrame(frame, sizeof(frame), 22, 3, 4, 1);
   // Then
   expect("a CCK frame keeps a CCK acknowledgement's duration for both", OSReadLittleInt16(header, kTransmitBodyOffset + 2) == 314 && OSReadLittleInt16(header, kHeaderFallbackDuration) == 314);
   // When
   UInt8 broadcast[64];
   memset(broadcast, 0, sizeof(broadcast));
   memset(broadcast + 4, 0xFF, 6);
   index = driver.fTransmitNext;
   header = driver.fTransmitBuffers.bytes + index * kTransmitFrameBytes;
   driver.sendFrame(broadcast, sizeof(broadcast), 108, 9);
   // Then
   expect("a frame nobody acknowledges keeps the duration it was given", OSReadLittleInt16(header, kTransmitBodyOffset + 2) == 0 && OSReadLittleInt16(header, kHeaderFallbackDuration) == 0);
}

static void reportTries(OpenBCM43 &driver, UInt32 index, UInt32 tries, bool ofdmSampled)
{
   if (ofdmSampled)
      memset((UInt8 *)driver.chip.shared + kSharedTSSIOFDM, 26, 4);
   driver.push(index, tries);
   driver.handleInterrupt();
}

static void testFallbackTriesCount(void)
{
   // Given
   OpenBCM43 driver;
   driver.startTransmit();
   driver.chip.samplesCCK = false;
   UInt8 frame[64];
   memset(frame, 0, sizeof(frame));
   UInt32 index = driver.fTransmitNext;
   driver.sendFrame(frame, sizeof(frame), 108, 9, 22, 3);
   // When
   reportTries(driver, index, 5, true);
   // Then
   expect("an OFDM frame that took tries at its CCK fallback counts for both detectors",
      driver.fOFDMSent == 1 && driver.fUnmeasuredOFDM == 0 && driver.fUnmeasuredCCK == 1 && driver.fTransmitReady);
   // When
   index = driver.fTransmitNext;
   driver.sendFrame(frame, sizeof(frame), 108, 9, 22, 3);
   reportTries(driver, index, 3, true);
   // Then
   expect("an OFDM frame through within three tries counts for the OFDM detector only",
      driver.fOFDMSent == 2 && driver.fUnmeasuredOFDM == 0 && driver.fUnmeasuredCCK == 1);
   // Given
   OpenBCM43 unseen;
   unseen.startTransmit();
   unseen.chip.samplesCCK = false;
   // When
   for (int i = 0; i < kMaxUnmeasured - 1; i++) {
      UInt32 slot = unseen.fTransmitNext;
      unseen.sendFrame(frame, sizeof(frame), 108, 9, 22, 3);
      reportTries(unseen, slot, 5, true);
   }
   // Then
   expect("31 of them with OFDM estimates but no CCK one leave the chip on", unseen.fWirelessOn && unseen.fUnmeasuredCCK == kMaxUnmeasured - 1);
   // When
   UInt32 slot = unseen.fTransmitNext;
   unseen.sendFrame(frame, sizeof(frame), 108, 9, 22, 3);
   reportTries(unseen, slot, 5, true);
   // Then
   expect("the 32nd switches the chip off", !unseen.fWirelessOn && unseen.fTransmitBarred);
}

int main(void)
{
   testReceiveRing();
   testLongReception();
   testStrayInterrupts();
   testDMAError();
   testTransmitErrors();
   testBar();
   testBarWhileDraining();
   testBarWhileReceiving();
   testUnmeasuredReports();
   testStrangeReports();
   testHeldDrains();
   testReplyAtTheCap();
   testOverflow();
   testReportsTeachTheirStep();
   testOFDMFrames();
   testFallbackHeader();
   testFallbackTriesCount();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
