// SPDX-License-Identifier: MIT AND BSD-2-Clause AND ISC

#ifndef _OPENBCM43_BACKPLANE_H
#define _OPENBCM43_BACKPLANE_H

enum {
   kPCIIdentity = 0x431814E4,
   kConfigPowerCapability = 0x40,
   kConfigPowerControl = 0x44,
   kPowerCapabilityID = 1,
   kPowerStateMask = 3,
   kConfigCoreWindow = 0x80,
   kConfigInterruptMask = 0x94,
   kConfigInterruptCoreShift = 8,
   kConfigGPIOIn = 0xB0,
   kConfigGPIOOut = 0xB4,
   kConfigGPIOOutEnable = 0xB8,
   kGPIOCrystalOn = 0x40,
   kGPIOPLLOff = 0x80
};

enum {
   kBackplaneBase = 0x18000000,
   kCoreBytes = 0x1000,
   kMaxCores = 16,
   kWirelessCore = 1,
   kSPROMOffset = 0x1000,
   kRegisterBytes = 0x2000
};

enum {
   kCoreChipCommon = 0x800,
   kCorePCI = 0x804,
   kCore80211 = 0x812
};

enum {
   kStateInitiator = 0xF90,
   kStateInitiatorErrors = 0x60000,
   kStateInitiatorBusy = 0x01800000,
   kStateInitiatorReject = 0x02000000,
   kStateTargetLow = 0xF98,
   kStateTargetReset = 0x1,
   kStateTargetReject = 0x2,
   kStateTargetClock = 0x10000,
   kStateTargetForceClock = 0x20000,
   kStateTargetPHYClock = 0x40000,
   kStateTargetPHYReset = 0x80000,
   kStateTargetGMode = 0x20000000,
   kStateTargetFlags = 0xFFFF0000,
   kStateTargetHigh = 0xF9C,
   kStateTargetBusy = 0x4,
   kStateTargetError = 0x1,
   kStateIDLow = 0xFF8,
   kStateIDLowInitiator = 0x80,
   kStateIDHigh = 0xFFC
};

enum {
   kChipCommonID = 0x00,
   kChipCommonSystemClock = 0xC0,
   kChipCommonGPIOControl = 0x6C,
   kSystemClockILP1MHz = 4 << 16
};

enum {
   kPCICoreClockRun = 0x14,
   kPCICoreClockRunDisable = 0x8000,
   kPCICoreTranslation2 = 0x108,
   kPCICorePrefetch = 0x4,
   kPCICoreBurst = 0x8,
   kPCICoreReadMultiple = 0x20
};

enum {
   kVendorBroadcom = 0x4243,
   kIDHighRevision = 0x000F,
   kIDHighDevice = 0x8FF0,
   kIDHighRevisionExtension = 0x7000,
   kChipCommonCountsCores = 6,
   kChipIDChip = 0x0000FFFF,
   kChipIDRevision = 0x000F0000,
   kChipIDPackage = 0x00F00000,
   kChipIDCores = 0x0F000000,
   kChipIDBus = 0xF0000000,
   kChipBCM4318 = 0x4318
};

enum {
   kSPROMBytes = 0x80,
   kSPROMBoardFlagsHigh = 0x38,
   kSPROMAddress = 0x48,
   kSPROMBoardRevision = 0x5C,
   kSPROMAntennas = 0x5D,
   kSPROMPA0B0 = 0x5E,
   kSPROMMaxPower = 0x68,
   kSPROMIdleTSSI = 0x70,
   kSPROMBoardFlags = 0x72,
   kSPROMAntennaGain = 0x74,
   kSPROMRevision = 0x7E
};

#endif
