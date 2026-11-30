// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_STATION_H
#define _OPENBCM43_STATION_H

enum {
   kStationIdle,
   kStationScanning,
   kStationAuthenticating,
   kStationAssociating,
   kStationHandshake,
   kStationJoined
};

enum {
   kStationTries = 4,
   kStationTimeoutMilliseconds = 300,
   kHandshakeTimeoutMilliseconds = 5000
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
   kFrameProtected = 0x40,
   kManagementHeaderBytes = 24,
   kACKDuration = 314,
   kCapabilityESS = 0x0001,
   kCapabilityPrivacy = 0x0010,
   kCapabilityShortSlot = 0x0400,
   kElementRates = 1,
   kElementRSN = 48,
   kElementExtendedRates = 50,
   kReasonLeaving = 3,
   kRateManagement = 2
};

#endif
