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
   kMACCommand = 0x124,
   kInterruptReason = 0x128,
   kInterruptMask = 0x12C,
   kSharedMemoryControl = 0x160,
   kSharedMemoryData = 0x164,
   kSharedMemoryDataHigh = 0x166,
   kPHYVersion = 0x3E0,
   kRadioControl = 0x3F6,
   kRadioDataHigh = 0x3F8,
   kRadioDataLow = 0x3FA,
   kRadioControlID = 0x01,
   kGPIOMask = 0x49E
};

enum {
   kInterruptMACSuspended = 0x1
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
   kSharedCapabilities = 0x42
};

enum {
   kFirmwareHeaderBytes = 8,
   kFirmwareTypeMicrocode = 'u',
   kFirmwareTypeInitialValues = 'i',
   kMicrocodeDateOpen = 0xFFFF
};

#endif
