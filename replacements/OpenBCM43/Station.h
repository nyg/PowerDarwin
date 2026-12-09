// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_STATION_H
#define _OPENBCM43_STATION_H

enum {
   kStationIdle,
   kStationWaiting,
   kStationScanning,
   kStationAuthenticating,
   kStationAssociating,
   kStationHandshake,
   kStationJoined
};

enum {
   kStationTries = 4,
   kStationTimeoutMilliseconds = 300,
   kHandshakeTimeoutMilliseconds = 5000,
   kMonitorMilliseconds = 1000,
   kBeaconLossSeconds = 6,
   kReportLossSeconds = 5,
   kFirstWaitSeconds = 2,
   kLongestWaitSeconds = 60,
   kSettledSeconds = 10,
   kLongSlot = 20,
   kShortSlot = 9,
   kTransmitErrorSeconds = 15
};

enum {
   kManagementAssociationRequest = 0x00,
   kManagementAssociationResponse = 0x10,
   kManagementDisassociation = 0xA0,
   kManagementAuthentication = 0xB0,
   kManagementDeauthentication = 0xC0,
   kDataFrame = 0x08,
   kFrameTypeMask = 0x0C,
   kFrameFromAP = 0x02,
   kFrameMoreFragments = 0x04,
   kFrameRetry = 0x08,
   kFrameProtected = 0x40,
   kFrameFragment = 0x0F,
   kManagementHeaderBytes = 24,
   kACKDuration = 314,
   kOFDMACKDuration = 60,
   kCapabilityESS = 0x0001,
   kCapabilityPrivacy = 0x0010,
   kCapabilityShortSlot = 0x0400,
   kElementRates = 1,
   kElementCountry = 7,
   kElementERP = 42,
   kERPUseProtection = 0x02,
   kElementRSN = 48,
   kElementExtendedRates = 50,
   kReasonLeaving = 3,
   kRateManagement = 2
};

#endif
