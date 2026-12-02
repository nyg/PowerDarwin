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

static void testStops(void)
{
   // Given
   OpenBCM43 driver;

   // When
   driver.tearDown();

   // Then
   expect("all buffers freed", driver.freed == 4);
   expect("nothing freed while the chip could use it", !driver.freedWhileLive);
   expect("halted, reset, then bus mastering off, then freed", !strcmp(driver.chip.events, "halt reset unmaster flush free free free free "));
   expect("bus mastering off", !driver.chip.busMaster);
   expect("not stuck", !driver.fDMAStuck);
   expect("off", !driver.fWirelessOn && !driver.fTransmitReady && !driver.fSwitchOff);
}

static void testEngineStuckCoreResets(void)
{
   // Given
   OpenBCM43 receive, transmit;
   receive.chip.receiveStuck = true;
   transmit.chip.transmitStuck = true;

   // When
   receive.tearDown();
   transmit.tearDown();

   // Then
   expect("receive engine stuck, core in reset: freed", receive.freed == 4 && !receive.freedWhileLive && !receive.fDMAStuck);
   expect("transmit engine stuck, core in reset: freed", transmit.freed == 4 && !transmit.freedWhileLive && !transmit.fDMAStuck);
}

static void testCoreStuckEnginesStop(void)
{
   // Given
   OpenBCM43 driver;
   driver.chip.coreStuck = true;

   // When
   driver.tearDown();

   // Then
   expect("engines stopped, core stuck: freed", driver.freed == 4 && !driver.freedWhileLive && !driver.fDMAStuck);
   expect("engines stopped, core stuck: bus mastering off", !driver.chip.busMaster);
}

static void expectKept(const char *name, OpenBCM43 &driver)
{
   char text[128];

   driver.tearDown();
   snprintf(text, sizeof(text), "%s: buffers kept", name);
   expect(text, driver.freed == 0 && driver.fReceiveBuffers.memory && driver.fTransmitBuffers.memory);
   snprintf(text, sizeof(text), "%s: stuck", name);
   expect(text, driver.fDMAStuck);
   snprintf(text, sizeof(text), "%s: bus mastering off", name);
   expect(text, !driver.chip.busMaster);
   snprintf(text, sizeof(text), "%s: off", name);
   expect(text, !driver.fWirelessOn && !driver.fTransmitReady);
}

static void testKept(void)
{
   // Given
   OpenBCM43 receive, transmit, unselectable, gone;
   receive.chip.receiveStuck = receive.chip.coreStuck = true;
   transmit.chip.transmitStuck = transmit.chip.coreStuck = true;
   unselectable.chip.unselectable = true;
   gone.chip.gone = true;

   // When, Then
   expectKept("receive engine and core stuck", receive);
   expectKept("transmit engine and core stuck", transmit);
   expectKept("core not selectable", unselectable);
   expectKept("chip reads all ones", gone);
}

static void testOnce(void)
{
   // Given
   OpenBCM43 driver, off;
   driver.chip.unselectable = true;
   off.fWirelessOn = false;

   // When
   driver.tearDown();
   driver.chip.unselectable = false;
   driver.tearDown();
   off.tearDown();

   // Then
   expect("a second teardown frees nothing", driver.freed == 0);
   expect("a chip that is off is left alone", off.freed == 0 && off.chip.events[0] == 0);
}

static void testReceiveOnly(void)
{
   // Given
   OpenBCM43 driver;
   driver.fTransmitRing.memory = driver.fTransmitBuffers.memory = 0;
   driver.chip.transmitStuck = driver.chip.coreStuck = true;

   // When
   driver.tearDown();

   // Then
   expect("no transmit ring: its engine is not asked", driver.freed == 2 && !driver.fDMAStuck);
}

int main(void)
{
   testStops();
   testEngineStuckCoreResets();
   testCoreStuckEnginesStop();
   testKept();
   testOnce();
   testReceiveOnly();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
