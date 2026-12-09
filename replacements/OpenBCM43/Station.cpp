// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

const UInt32 sRSNBytes = 22;
const UInt8 sRSNElement[22] = { kElementRSN, 20, 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 4,
   1, 0, 0x00, 0x0F, 0xAC, 2, 0, 0 };
static const UInt8 sRates[10] = { kElementRates, 8, 0x82, 0x84, 0x8B, 0x96, 12, 18, 24, 36 };
static const UInt8 sExtendedRates[6] = { kElementExtendedRates, 4, 48, 72, 96, 108 };
static const char *sStates[] = { "idle", "waiting", "scanning", "authenticating", "associating", "handshake", "joined" };

bool OpenBCM43::waitsLong(void)
{
   return fKeep && fWaitSeconds >= kLongestWaitSeconds;
}

void OpenBCM43::setState(UInt32 state)
{
   fStation = state;
   setProperty("State", sStates[state]);
   if (!waitsLong() || (state != kStationWaiting && state != kStationScanning))
      IOLog("OpenBCM43: %s\n", sStates[state]);
}

void OpenBCM43::parseRSN(const UInt8 *element, UInt32 length, OpenBCM43Beacon *beacon)
{
   static const UInt8 sSuite[3] = { 0x00, 0x0F, 0xAC };

   if (length < 8 || OSReadLittleInt16(element, 0) != 1 || memcmp(element + 2, sSuite, 3) || length > sizeof(beacon->rsn))
      return;
   bcopy(element, beacon->rsn, length);
   beacon->rsnBytes = length;
   beacon->group = element[5];
   UInt32 offset = 6;
   for (UInt32 list = 0; list < 2 && offset + 2 <= length; list++) {
      UInt32 count = OSReadLittleInt16(element, offset);
      offset += 2;
      for (UInt32 i = 0; i < count && offset + 4 <= length; i++, offset += 4) {
         if (memcmp(element + offset, sSuite, 3))
            continue;
         if (list == 0 && element[offset + 3] == 4)
            beacon->ccmp = true;
         if (list == 1 && element[offset + 3] == 2)
            beacon->psk = true;
      }
   }
}

void OpenBCM43::parseCountry(const UInt8 *element, UInt32 length, OpenBCM43Beacon *beacon)
{
   bool refused = false;

   beacon->country = length >= 6;
   for (UInt32 offset = 3; offset + 3 <= length; offset += 3) {
      UInt32 first = element[offset], channels = element[offset + 1];
      SInt32 limit = (SInt8)element[offset + 2] * 4;
      if (beacon->channel < first || beacon->channel >= first + channels)
         continue;
      if (limit < 0)
         refused = true;
      if (!beacon->allowed || limit < beacon->powerLimit)
         beacon->powerLimit = limit;
      beacon->allowed = true;
   }
   if (refused)
      beacon->allowed = false;
}

void OpenBCM43::clearCounters(void)
{
   fTransmitQueued = fTransmitReports = fTransmitAcked = fTransmitTries = fTransmitRefused = fTransmitStrange = fPowerSamples = 0;
   fOFDMFrames = fOFDMSent = fOFDMSamples = fFragments = 0;
   fRekeys = fDataSent = fDataReceived = fDecryptErrors = fReplays = fPlaintextDropped = 0;
   fDuplicates = fRetryDuplicates = fOutOfOrder = fGroupReplays = fMissing = 0;
   fJoins = fLosses = fReceiveErrors = fTransmitStalls = 0;
}

IOReturn OpenBCM43::join(const UInt8 *name, UInt32 length, const UInt8 *key, bool keep)
{
   if (!fEnabled || !fMicrocode)
      return kIOReturnNotReady;
   if (fStation != kStationIdle || fScanChannel)
      return kIOReturnBusy;
   if (length < 1 || length > 32 || !key)
      return kIOReturnBadArgument;
   bcopy(name, fName, length);
   fNameLength = length;
   clearCounters();
   forgetKeys();
   bcopy(key, fPMK, sizeof(fPMK));
   fHasPMK = true;
   fKeep = keep;
   fWaitSeconds = kFirstWaitSeconds;
   fTransmitBarred = false;
   publishStatistics();
   if (startJoin())
      return kIOReturnSuccess;
   leave("the chip does not start");
   return kIOReturnIOError;
}

bool OpenBCM43::startJoin(void)
{
   forgetSession();
   resetRates();
   fMessages = 0;
   fSignal = 0;
   tearDown();
   fTransmitWanted = false;
   setState(kStationScanning);
   return powerUp() && startScan() == kIOReturnSuccess;
}

void OpenBCM43::leave(const char *why)
{
   if (fStation == kStationIdle)
      return;
   endAssociation(why);
   fKeep = false;
   forgetKeys();
   setState(kStationIdle);
}

void OpenBCM43::lose(const char *why)
{
   if (fStation == kStationIdle)
      return;
   if (!fKeep || fTransmitBarred) {
      leave(fTransmitBarred ? "transmission is off" : why);
      return;
   }
   if (fStation == kStationJoined)
      fLosses++;
   endAssociation(why);
   forgetSession();
   waitToJoin();
}

void OpenBCM43::waitToJoin(void)
{
   setState(kStationWaiting);
   if (!fEnabled)
      return;
   if (!waitsLong())
      IOLog("OpenBCM43: joining again in %u s\n", (unsigned)fWaitSeconds);
   fStationTimer->setTimeoutMS(fWaitSeconds * 1000);
   fWaitSeconds *= 2;
   if (fWaitSeconds > kLongestWaitSeconds)
      fWaitSeconds = kLongestWaitSeconds;
}

void OpenBCM43::endAssociation(const char *why)
{
   if (fStation >= kStationAssociating && mayTransmit()) {
      UInt8 frame[kManagementHeaderBytes + 2];
      buildHeader(frame, kManagementDeauthentication);
      OSWriteLittleInt16(frame, kManagementHeaderBytes, kReasonLeaving);
      sendFrame(frame, sizeof(frame), kRateManagement);
      IOSleep(50);
      drainTransmitStatus();
   }
   if (fStation >= kStationAuthenticating) {
      IOLog("OpenBCM43: left (%s): %u frames queued, %u reported, %u acknowledged, %u tries, %u refused, %u strange, %u power samples, last estimate %d quarter dBm at TSSI %d, OFDM %u frames, %u sent, %u samples, %d quarter dBm at TSSI %d\n",
         why, (unsigned)fTransmitQueued, (unsigned)fTransmitReports, (unsigned)fTransmitAcked, (unsigned)fTransmitTries,
         (unsigned)fTransmitRefused, (unsigned)fTransmitStrange, (unsigned)fPowerSamples, (int)fLastPower, (int)fLastTSSI,
         (unsigned)fOFDMFrames, (unsigned)fOFDMSent, (unsigned)fOFDMSamples, (int)fOFDMPower, (int)fOFDMTSSI);
      IOLog("OpenBCM43: %u sent, %u received, %u decryption errors, %u replays, %u in clear dropped, %u group rekeys\n",
         (unsigned)fDataSent, (unsigned)fDataReceived, (unsigned)fDecryptErrors, (unsigned)fReplays,
         (unsigned)fPlaintextDropped, (unsigned)fRekeys);
   } else if (!waitsLong()) {
      IOLog("OpenBCM43: left (%s)\n", why);
   }
   publishStatistics();
   fStationTimer->cancelTimeout();
   if (fStation == kStationJoined)
      setLinkStatus(kIONetworkLinkValid, IONetworkMedium::getMediumWithType(fMediumDictionary, kIOMediumEthernetAuto));
   tearDown();
   fTransmitWanted = false;
}

void OpenBCM43::monitor(void)
{
   if (!fTransmitReady) {
      leave("transmission is off");
      return;
   }
   if (fTargetBeacons != fTargetBeaconsSeen) {
      fTargetBeaconsSeen = fTargetBeacons;
      fSilentSeconds = 0;
   } else if (++fSilentSeconds >= kBeaconLossSeconds) {
      lose("no beacon");
      return;
   }
   if (!fTransmitOutstanding || fTransmitReports != fTransmitReportsSeen) {
      fTransmitReportsSeen = fTransmitReports;
      fReportSilentSeconds = 0;
   } else if (++fReportSilentSeconds >= kReportLossSeconds) {
      fTransmitStalls++;
      lose("transmission stalled");
      return;
   }
   adjustPower();
   if (++fJoinedSeconds >= kSettledSeconds)
      fWaitSeconds = kFirstWaitSeconds;
   if (fJoinedSeconds % kTransmitErrorSeconds == 0)
      fTransmitErrors = fStrayInterrupts = 0;
   publishStatistics();
   fStationTimer->setTimeoutMS(kMonitorMilliseconds);
}

void OpenBCM43::setSlot(bool shortSlot)
{
   if (shortSlot == fShortSlot || !fWirelessOn)
      return;
   fShortSlot = shortSlot;
   write16(kMACSlotTime, kMACSlotTimeBase + (shortSlot ? kShortSlot : kLongSlot));
   IOLog("OpenBCM43: slot time %u us\n", shortSlot ? kShortSlot : kLongSlot);
}

void OpenBCM43::buildHeader(UInt8 *frame, UInt8 type)
{
   bzero(frame, kManagementHeaderBytes);
   frame[0] = type;
   OSWriteLittleInt16(frame, 2, kACKDuration);
   bcopy(fTarget.bssid, frame + 4, 6);
   bcopy(fSPROM.address, frame + 10, 6);
   bcopy(fTarget.bssid, frame + 16, 6);
}

void OpenBCM43::chooseTarget(void)
{
   OpenBCM43Beacon *best = 0;
   bool seen = false;

   for (UInt32 i = 0; i < kRecordedBeacons && fRecorded[i].used; i++) {
      OpenBCM43Beacon *beacon = &fRecorded[i];
      if (beacon->nameLength != fNameLength || memcmp(beacon->name, fName, fNameLength))
         continue;
      seen = true;
      if (beacon->channel > kLastPassiveChannel || !beacon->ccmp || !beacon->psk || beacon->group != 4)
         continue;
      if (beacon->country && !beacon->allowed)
         continue;
      if (!best || beacon->signal > best->signal)
         best = beacon;
   }
   if (!best) {
      if (!waitsLong())
         IOLog("OpenBCM43: %s\n", seen ? "the network is not WPA2-PSK with CCMP on a channel from 1 to 11 that its country allows" : "the network was not heard");
      lose("no network");
      return;
   }
   fTarget = *best;
   resetRates();
   fPowerLimit = kPowerTargetQuarterDBm;
   if (fPowerLimit > (SInt32)fSPROM.maxPower)
      fPowerLimit = fSPROM.maxPower;
   if (fTarget.country && fPowerLimit > fTarget.powerLimit)
      fPowerLimit = fTarget.powerLimit;
   tearDown();
   fTransmitWanted = true;
   fStartChannel = fTarget.channel;
   if (!powerUp()) {
      lose("no transmission");
      return;
   }
   IOLog("OpenBCM43: network found on channel %u, %u beacons, %d dBm, %s, limit %d quarter dBm\n", fTarget.channel,
      (unsigned)fTarget.beacons, (int)fTarget.signal, fTarget.country ? "with a country" : "without a country", (int)fPowerLimit);
   fSignal = fTarget.signal * 16;
   fTargetBeacons = fTargetBeaconsSeen = fSilentSeconds = fJoinedSeconds = fReportSilentSeconds = 0;
   fShortSlot = false;
   setAddressFilter(kMACFilterSelf, fSPROM.address);
   setAddressFilter(kMACFilterBSSID, fTarget.bssid);
   for (UInt32 i = 0; i < 12; i += 4) {
      UInt8 both[12];
      bcopy(fSPROM.address, both, 6);
      bcopy(fTarget.bssid, both + 6, 6);
      writeRAM(0x20 + i, OSReadLittleInt32(both, i));
   }
   write32(kMACControl, read32(kMACControl) & ~(kMACPromiscuous | kMACBeaconPromiscuous));
   fTries = 0;
   setState(kStationAuthenticating);
   stationStep();
}

void OpenBCM43::stationStep(void)
{
   UInt8 frame[128];

   if (fStation == kStationIdle || fStation == kStationScanning)
      return;
   if (fStation == kStationWaiting) {
      if (fEnabled && !startJoin())
         lose("the chip does not start");
      return;
   }
   if (fStation == kStationJoined) {
      monitor();
      return;
   }
   if (fStation == kStationHandshake) {
      lose(fMessages ? "the handshake did not finish" : "no message 1");
      return;
   }
   if (fTries++ >= kStationTries) {
      lose("no answer");
      return;
   }
   if (fStation == kStationAuthenticating) {
      buildHeader(frame, kManagementAuthentication);
      bzero(frame + kManagementHeaderBytes, 6);
      OSWriteLittleInt16(frame, kManagementHeaderBytes + 2, 1);
      sendFrame(frame, kManagementHeaderBytes + 6, kRateManagement);
   } else {
      UInt32 offset = kManagementHeaderBytes;
      buildHeader(frame, kManagementAssociationRequest);
      OSWriteLittleInt16(frame, offset, kCapabilityESS | kCapabilityPrivacy | (fTarget.capabilities & kCapabilityShortSlot));
      OSWriteLittleInt16(frame, offset + 2, 10);
      offset += 4;
      frame[offset++] = kElementName;
      frame[offset++] = fNameLength;
      bcopy(fName, frame + offset, fNameLength);
      offset += fNameLength;
      bcopy(sRates, frame + offset, sizeof(sRates));
      offset += sizeof(sRates);
      bcopy(sRSNElement, frame + offset, sRSNBytes);
      offset += sRSNBytes;
      bcopy(sExtendedRates, frame + offset, sizeof(sExtendedRates));
      offset += sizeof(sExtendedRates);
      sendFrame(frame, offset, kRateManagement);
   }
   fStationTimer->setTimeoutMS(kStationTimeoutMilliseconds);
}

void OpenBCM43::stationAction(OSObject *owner, IOTimerEventSource *timer)
{
   OpenBCM43 *self = OSDynamicCast(OpenBCM43, owner);

   if (self)
      self->stationStep();
}

void OpenBCM43::stationFrame(const UInt8 *frame, UInt32 length)
{
   if (fStation < kStationAuthenticating || length < kManagementHeaderBytes)
      return;
   bool mine = !memcmp(frame + 4, fSPROM.address, 6);
   if ((frame[0] & kFrameTypeMask) == 0 && !mine)
      return;
   const UInt8 *body = frame + kManagementHeaderBytes;
   UInt32 bytes = length - kManagementHeaderBytes;

   if ((frame[0] & kFrameTypeMask) == 0) {
      if (memcmp(frame + 10, fTarget.bssid, 6))
         return;
      UInt8 type = frame[0];
      if (type == kManagementAuthentication && bytes >= 6 && fStation == kStationAuthenticating) {
         UInt16 status = OSReadLittleInt16(body, 4);
         if (OSReadLittleInt16(body, 0) != 0 || OSReadLittleInt16(body, 2) != 2)
            return;
         IOLog("OpenBCM43: authentication answered, status %u\n", status);
         if (status) {
            lose("authentication refused");
            return;
         }
         fTries = 0;
         setState(kStationAssociating);
         stationStep();
      } else if (type == kManagementAssociationResponse && bytes >= 6 && fStation == kStationAssociating) {
         UInt16 status = OSReadLittleInt16(body, 2);
         IOLog("OpenBCM43: association answered, status %u, AID %u\n", status, OSReadLittleInt16(body, 4) & 0x3FFF);
         if (status) {
            lose("association refused");
            return;
         }
         setSlot(OSReadLittleInt16(body, 0) & kCapabilityShortSlot);
         setState(kStationHandshake);
         fStationTimer->setTimeoutMS(kHandshakeTimeoutMilliseconds);
      } else if ((type == kManagementDeauthentication || type == kManagementDisassociation) && bytes >= 2) {
         IOLog("OpenBCM43: the access point ended it, reason %u\n", OSReadLittleInt16(body, 0));
         fTransmitReady = false;
         lose("ended by the access point");
      }
      return;
   }
   if ((frame[0] & 0x7F) == kDataFrame && fStation >= kStationHandshake && !memcmp(frame + 10, fTarget.bssid, 6))
      takeData((UInt8 *)frame, length);
}
