// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kScanDwellMilliseconds = 130,
   kWeakestSignal = -127
};

SInt32 OpenBCM43::signalOf(const UInt8 *buffer)
{
   SInt32 raw = buffer[6];
   bool ofdm = OSReadLittleInt16(buffer, 4) & kReceiveOFDM, gained = OSReadLittleInt16(buffer, 10) & kReceiveGained;

   if (ofdm)
      return (SInt8)raw * 73 / 64 + (gained ? 25 : -3);
   if (raw > 63)
      raw = 63;
   return (31 - raw) * -131 / 128 - 57 + (gained ? 25 : 0);
}

void OpenBCM43::handleFrame(const UInt8 *frame, UInt32 length, SInt32 signal)
{
   UInt8 channel = 0, nameLength = 0xFF;

   if (frame[0] != kFrameBeacon) {
      fOtherFrames++;
      stationFrame(frame, length);
      return;
   }
   if (fStation >= kStationAuthenticating && length >= kBeaconElementsOffset && !memcmp(frame + 16, fTarget.bssid, 6)) {
      fTargetBeacons++;
      fSignal += signal - fSignal / 16;
      if (fStation >= kStationHandshake)
         setSlot(OSReadLittleInt16(frame, 34) & kCapabilityShortSlot);
   }
   const UInt8 *name = 0, *rsn = 0, *country = 0;
   UInt32 rsnLength = 0, countryLength = 0, rateCount = 0;
   UInt8 rates[16];
   bool protection = false;
   UInt32 offset = kBeaconElementsOffset;
   while (offset + 2 <= length && offset + 2 + frame[offset + 1] <= length) {
      if (frame[offset] == kElementName && frame[offset + 1] <= 32) {
         nameLength = frame[offset + 1];
         name = frame + offset + 2;
      }
      if (frame[offset] == kElementRSN) {
         rsn = frame + offset + 2;
         rsnLength = frame[offset + 1];
      }
      if (frame[offset] == kElementCountry) {
         country = frame + offset + 2;
         countryLength = frame[offset + 1];
      }
      if (frame[offset] == kElementChannel && frame[offset + 1] == 1)
         channel = frame[offset + 2];
      if (frame[offset] == kElementRates || frame[offset] == kElementExtendedRates) {
         for (UInt32 i = 0; i < frame[offset + 1] && rateCount < sizeof(rates); i++)
            rates[rateCount++] = frame[offset + 2 + i];
      }
      if (frame[offset] == kElementERP && frame[offset + 1] >= 1)
         protection = (frame[offset + 2] & kERPUseProtection) != 0;
      offset += 2 + frame[offset + 1];
   }
   if (length < kBeaconElementsOffset || offset != length || nameLength == 0xFF || channel < 1 || channel > 14) {
      fMalformed++;
      return;
   }
   fBeacons++;
   if (fStation >= kStationAuthenticating && !memcmp(frame + 16, fTarget.bssid, 6) && protection != fTarget.protection) {
      fTarget.protection = protection;
      resetRates();
   }
   if (fStation == kStationScanning && (nameLength != fNameLength || memcmp(name, fName, fNameLength)))
      return;
   for (UInt32 i = 0; i < kRecordedBeacons; i++) {
      OpenBCM43Beacon *beacon = &fRecorded[i];
      if (beacon->used && memcmp(beacon->bssid, frame + 16, 6))
         continue;
      if (!beacon->used) {
         beacon->used = true;
         bcopy(frame + 16, beacon->bssid, 6);
         beacon->channel = channel;
         beacon->nameLength = nameLength;
         bcopy(name, beacon->name, nameLength);
         if (rsn)
            parseRSN(rsn, rsnLength, beacon);
         if (country)
            parseCountry(country, countryLength, beacon);
         beacon->signal = kWeakestSignal;
         beacon->interval = OSReadLittleInt16(frame, 32);
         beacon->capabilities = OSReadLittleInt16(frame, 34);
         bcopy(rates, beacon->rates, rateCount);
         beacon->rateCount = rateCount;
         beacon->protection = protection;
         fNetworks++;
      }
      beacon->beacons++;
      if (signal > beacon->signal)
         beacon->signal = signal;
      return;
   }
}

IOReturn OpenBCM43::startScan(void)
{
   if (fScanChannel)
      return kIOReturnBusy;
   if (!fWirelessOn && !(fEnabled && powerUp()))
      return kIOReturnNotReady;
   bzero(fRecorded, sizeof(fRecorded));
   fBeacons = fNetworks = fMalformed = fOtherFrames = 0;
   fReceived = 0;
   fErrorsBefore = fReceiveErrors;
   fReportsBefore = fTransmitReports;
   removeProperty("Networks");
   setProperty("Scanning", kOSBooleanTrue);
   fScanChannel = 1;
   suspendMAC();
   switchChannel(fScanChannel);
   resumeMAC();
   fScanTimer->setTimeoutMS(kScanDwellMilliseconds);
   return kIOReturnSuccess;
}

void OpenBCM43::scanAction(OSObject *owner, IOTimerEventSource *timer)
{
   OpenBCM43 *self = OSDynamicCast(OpenBCM43, owner);

   if (self)
      self->scanStep();
}

void OpenBCM43::scanStep(void)
{
   if (!fWirelessOn || !fScanChannel)
      return;
   if (fScanChannel == kLastPassiveChannel) {
      fScanChannel = 0;
      reportScan();
      if (fStation == kStationScanning)
         chooseTarget();
      return;
   }
   fScanChannel++;
   suspendMAC();
   switchChannel(fScanChannel);
   resumeMAC();
   fScanTimer->setTimeoutMS(kScanDwellMilliseconds);
}

void OpenBCM43::reportScan(void)
{
   setProperty("Scan Frames", fReceived, 32);
   setProperty("Scan Beacons", fBeacons, 32);
   setProperty("Scan Networks", fNetworks, 32);
   publishNetworks();
   setProperty("Scanning", kOSBooleanFalse);
   if (fStation != kStationIdle)
      return;
   IOLog("OpenBCM43: passive scan: %u frames, %u bad, %u beacons, %u malformed beacons, %u other, %u networks\n",
      (unsigned)fReceived, (unsigned)(fReceiveErrors - fErrorsBefore), (unsigned)fBeacons, (unsigned)fMalformed,
      (unsigned)fOtherFrames, (unsigned)fNetworks);
   IOLog("OpenBCM43: %u interrupts, %u stray, %u transmit reports, %u packets dropped\n",
      (unsigned)fInterrupts, (unsigned)fStrayInterrupts, (unsigned)(fTransmitReports - fReportsBefore), (unsigned)fOutputDropped);
}
