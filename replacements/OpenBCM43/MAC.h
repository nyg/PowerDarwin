// SPDX-License-Identifier: MIT AND BSD-2-Clause

#ifndef _OPENBCM43_MAC_H
#define _OPENBCM43_MAC_H

enum {
   kMACControl = 0x120,
   kMACOn = 0x1,
   kMACMicrocodeRun = 0x2,
   kMACMicrocodeJump0 = 0x4,
   kMACSharedMemoryOn = 0x100,
   kMACIHROn = 0x400,
   kMACGPIOMask = 0xC000,
   kMACStation = 0x20000,
   kMACAccessPoint = 0x40000,
   kMACBeaconPromiscuous = 0x100000,
   kMACPassBadPLCP = 0x200000,
   kMACPassControl = 0x400000,
   kMACPassBadFCS = 0x800000,
   kMACPromiscuous = 0x1000000,
   kMACHardwarePowerSave = 0x2000000,
   kMACAwake = 0x4000000,
   kMACGMode = 0x80000000,
   kMACReceiveLazy = 0x100,
   kMACTimeLow = 0x180,
   kMACTimeHigh = 0x188,
   kMACTimeConfigStart = 0x18C,
   kMACCFPPreTBTT = 0x612,
   kMACSlotTime = 0x684,
   kMACSlotTimeBase = 510,
   kMACPowerUpDelay = 0x6A8,
   kMACCommand = 0x124,
   kRAMControl = 0x130,
   kRAMData = 0x134,
   kInterruptReason = 0x128,
   kInterruptMask = 0x12C,
   kSharedMemoryControl = 0x160,
   kSharedMemoryData = 0x164,
   kSharedMemoryDataHigh = 0x166,
   kPHYVersion = 0x3E0,
   kPHYVersionKnown = 0x3207,
   kRadioKnown = 0x8205017F,
   kMACFilterControl = 0x420,
   kMACFilterData = 0x422,
   kMACFilterSelect = 0x20,
   kMACFilterSelf = 0,
   kMACFilterBSSID = 3,
   kAddressGroup = 0x01,
   kAddressLocal = 0x02,
   kRadioControl = 0x3F6,
   kRadioDataHigh = 0x3F8,
   kRadioDataLow = 0x3FA,
   kRadioControlID = 0x01,
   kGPIOMask = 0x49E
};

enum {
   kInterruptMACSuspended = 0x1,
   kInterruptMACTransmitError = 0x200,
   kInterruptPHYTransmitError = 0x800,
   kInterruptDMA = 0x8000,
   kInterruptTransmitted = 0x20000000,
   kInterruptsWanted = kInterruptMACTransmitError | kInterruptPHYTransmitError | kInterruptDMA | kInterruptTransmitted,
   kTransmitStatus0 = 0x170,
   kTransmitStatus1 = 0x174,
   kTransmitStatusValid = 0x1
};

enum {
   kDMAReason0 = 0x20,
   kDMAMask0 = 0x24,
   kDMAReasonStep = 8,
   kDMAEngines = 6,
   kDMAReasonErrors = 0xDC00,
   kDMAReasonReceived = 0x10000
};

enum {
   kMemoryMicrocode = 0,
   kMemoryShared = 1,
   kMemoryScratch = 2,
   kMemoryHardware = 3,
   kMemoryAutoIncrement = 0x100
};

enum {
   kSharedMicrocodeRevision = 0x00,
   kSharedMicrocodePatch = 0x02,
   kSharedMicrocodeDate = 0x04,
   kSharedMicrocodeTime = 0x06,
   kSharedCapabilities = 0x42,
   kSharedCoreRevision = 0x16,
   kSharedShortRetryFallback = 0x44,
   kSharedLongRetryFallback = 0x46,
   kSharedHostFlagsLow = 0x5E,
   kSharedHostFlagsMiddle = 0x60,
   kSharedHostFlagsHigh = 0x62,
   kSharedRadioAttenuation = 0x64,
   kSharedProbeResponseTime = 0x74,
   kSharedTSSICCK = 0x58,
   kSharedTSSIOFDM = 0x70,
   kSharedChannel = 0xA0
};

enum {
   kFirmwareHeaderBytes = 8,
   kFirmwareTypeMicrocode = 'u',
   kFirmwareTypeInitialValues = 'i',
   kMicrocodeDateOpen = 0xFFFF
};

#endif
