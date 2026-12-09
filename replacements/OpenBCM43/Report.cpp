// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

static void putNumber(OSDictionary *dictionary, const char *key, UInt32 value)
{
   OSNumber *number = OSNumber::withNumber((UInt64)value, 32);

   if (!number)
      return;
   dictionary->setObject(key, number);
   number->release();
}

void OpenBCM43::publishStatistics(void)
{
   OSDictionary *dictionary = OSDictionary::withCapacity(32);

   if (!dictionary)
      return;
   putNumber(dictionary, "Channel", fTarget.channel);
   putNumber(dictionary, "Signal", (UInt32)(fSignal / 16));
   putNumber(dictionary, "Rate", fRateStep < fRateCount ? fRateLadder[fRateStep] : kRateManagement);
   putNumber(dictionary, "Power Estimate", (UInt32)fLastPower);
   putNumber(dictionary, "Power Limit", (UInt32)fPowerLimit);
   putNumber(dictionary, "Baseband Attenuation", fBaseband);
   putNumber(dictionary, "Radio Attenuation", fRadio);
   putNumber(dictionary, "Power Samples", fPowerSamples);
   putNumber(dictionary, "OFDM Frames", fOFDMFrames);
   putNumber(dictionary, "OFDM Frames Sent", fOFDMSent);
   putNumber(dictionary, "OFDM Power Samples", fOFDMSamples);
   putNumber(dictionary, "OFDM Power Estimate", (UInt32)fOFDMPower);
   if (fHighestCCK != kPowerUnknown)
      putNumber(dictionary, "Highest Estimate", (UInt32)fHighestCCK);
   if (fHighestOFDM != kPowerUnknown)
      putNumber(dictionary, "Highest OFDM Estimate", (UInt32)fHighestOFDM);
   putNumber(dictionary, "Joins", fJoins);
   putNumber(dictionary, "Losses", fLosses);
   putNumber(dictionary, "Transmit Stalls", fTransmitStalls);
   putNumber(dictionary, "Slot Time", fShortSlot ? kShortSlot : kLongSlot);
   putNumber(dictionary, "Seconds", fJoinedSeconds);
   putNumber(dictionary, "Beacons", fTargetBeacons);
   putNumber(dictionary, "Frames Queued", fTransmitQueued);
   putNumber(dictionary, "Frames Reported", fTransmitReports);
   putNumber(dictionary, "Frames Acknowledged", fTransmitAcked);
   putNumber(dictionary, "Frame Tries", fTransmitTries);
   putNumber(dictionary, "Frames Refused", fTransmitRefused);
   putNumber(dictionary, "Transmit Errors", fTransmitErrors);
   putNumber(dictionary, "Packets Dropped", fOutputDropped);
   putNumber(dictionary, "Data Sent", fDataSent);
   putNumber(dictionary, "Data Received", fDataReceived);
   putNumber(dictionary, "Receive Errors", fReceiveErrors);
   putNumber(dictionary, "Decryption Errors", fDecryptErrors);
   putNumber(dictionary, "Replays", fReplays);
   putNumber(dictionary, "Duplicates", fDuplicates);
   putNumber(dictionary, "Duplicates With Retry", fRetryDuplicates);
   putNumber(dictionary, "Out Of Order", fOutOfOrder);
   putNumber(dictionary, "Group Replays", fGroupReplays);
   putNumber(dictionary, "Missing", fMissing);
   putNumber(dictionary, "Plaintext Dropped", fPlaintextDropped);
   putNumber(dictionary, "Fragments Dropped", fFragments);
   putNumber(dictionary, "Group Rekeys", fRekeys);
   setProperty("Statistics", dictionary);
   dictionary->release();
}

void OpenBCM43::publishNetworks(void)
{
   OSArray *networks = OSArray::withCapacity(kRecordedBeacons);

   if (!networks)
      return;
   for (UInt32 i = 0; i < kRecordedBeacons && fRecorded[i].used; i++) {
      OpenBCM43Beacon *beacon = &fRecorded[i];
      OSDictionary *dictionary = OSDictionary::withCapacity(8);
      OSData *name = OSData::withBytes(beacon->name, beacon->nameLength);
      if (dictionary && name) {
         dictionary->setObject("Name", name);
         putNumber(dictionary, "Channel", beacon->channel);
         putNumber(dictionary, "Signal", (UInt32)beacon->signal);
         putNumber(dictionary, "Beacons", beacon->beacons);
         putNumber(dictionary, "Privacy", (beacon->capabilities & kCapabilityPrivacy) != 0);
         putNumber(dictionary, "CCMP", beacon->ccmp && beacon->psk && beacon->group == 4);
         putNumber(dictionary, "Power Limit", beacon->country ? (beacon->allowed ? (UInt32)beacon->powerLimit : 0) : 0xFFFFFFFF);
         networks->setObject(dictionary);
      }
      if (name)
         name->release();
      if (dictionary)
         dictionary->release();
   }
   setProperty("Networks", networks);
   networks->release();
}
