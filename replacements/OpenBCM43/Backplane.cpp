// SPDX-License-Identifier: MIT AND BSD-2-Clause AND ISC

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kWindowTries = 50,
   kStatePollMicroseconds = 10,
   kStateWaitMicroseconds = 100000,
   kCRCPolynomial = 0xAB,
   kCRCInitial = 0xFF,
   kCRCValid = 0x9F
};

static UInt8 imageCRC(const UInt8 *image, UInt32 bytes)
{
   UInt8 crc = kCRCInitial;

   while (bytes--) {
      crc ^= *image++;
      for (UInt32 bit = 0; bit < 8; bit++)
         crc = (crc >> 1) ^ ((crc & 1) ? kCRCPolynomial : 0);
   }
   return crc;
}

UInt32 OpenBCM43::read32(UInt32 offset)
{
   return OSReadLittleInt32((void *)fRegisters, offset);
}

UInt16 OpenBCM43::read16(UInt32 offset)
{
   return OSReadLittleInt16((void *)fRegisters, offset);
}

void OpenBCM43::write32(UInt32 offset, UInt32 value)
{
   OSWriteLittleInt32((void *)fRegisters, offset, value);
   OSSynchronizeIO();
}

void OpenBCM43::write16(UInt32 offset, UInt16 value)
{
   OSWriteLittleInt16((void *)fRegisters, offset, value);
   OSSynchronizeIO();
}

void OpenBCM43::saveConfig(void)
{
   fSavedCommand = fPCI->configRead16(kIOPCIConfigCommand);
   fSavedWindow = fPCI->configRead32(kConfigCoreWindow);
   fSavedInterruptMask = fPCI->configRead32(kConfigInterruptMask);
   fSavedGPIOOut = fPCI->configRead32(kConfigGPIOOut);
   fSavedGPIOOutEnable = fPCI->configRead32(kConfigGPIOOutEnable);
   fConfigSaved = true;
}

void OpenBCM43::restoreConfig(void)
{
   if (!fConfigSaved)
      return;
   fPCI->configWrite32(kConfigInterruptMask, fSavedInterruptMask);
   fPCI->configWrite32(kConfigCoreWindow, fSavedWindow);
   fPCI->configWrite32(kConfigGPIOOut, fSavedGPIOOut);
   fPCI->configWrite32(kConfigGPIOOutEnable, fSavedGPIOOutEnable);
   fPCI->configWrite16(kIOPCIConfigCommand, fDMAStuck ? fSavedCommand & ~kIOPCICommandBusMaster : fSavedCommand);
   fConfigSaved = false;
}

void OpenBCM43::enablePCIClocks(void)
{
   UInt32 pins = kGPIOCrystalOn | kGPIOPLLOff;

   if (fPCI->configRead32(kConfigGPIOIn) & kGPIOCrystalOn)
      return;
   UInt32 out = fPCI->configRead32(kConfigGPIOOut) | pins;
   fPCI->configWrite32(kConfigGPIOOut, out);
   fPCI->configWrite32(kConfigGPIOOutEnable, fPCI->configRead32(kConfigGPIOOutEnable) | pins);
   IODelay(1000);
   fPCI->configWrite32(kConfigGPIOOut, out & ~kGPIOPLLOff);
   IODelay(5000);
}

bool OpenBCM43::selectCore(UInt32 core)
{
   UInt32 address = kBackplaneBase + core * kCoreBytes;

   for (UInt32 i = 0; i < kWindowTries; i++) {
      fPCI->configWrite32(kConfigCoreWindow, address);
      if (fPCI->configRead32(kConfigCoreWindow) == address)
         return true;
      IODelay(10);
   }
   IOLog("OpenBCM43: cannot select core %u\n", (unsigned)core);
   return false;
}

void OpenBCM43::modifyState(UInt32 reg, UInt32 value, UInt32 mask)
{
   UInt32 state = (read32(reg) & ~mask) | (value & mask);

   write32(reg, state);
   read32(reg);
   IODelay(1);
}

bool OpenBCM43::waitState(UInt32 reg, UInt32 value, UInt32 mask)
{
   for (UInt32 waited = 0; waited < kStateWaitMicroseconds; waited += kStatePollMicroseconds) {
      if ((read32(reg) & mask) == value)
         return true;
      IODelay(kStatePollMicroseconds);
   }
   IOLog("OpenBCM43: core state 0x%03x did not settle\n", (unsigned)reg);
   return false;
}

bool OpenBCM43::suspendCore(UInt32 flags)
{
   UInt32 state = read32(kStateTargetLow);
   bool initiator = read32(kStateIDLow) & kStateIDLowInitiator;

   if (state & kStateTargetReset)
      return true;
   if (!(state & kStateTargetClock)) {
      modifyState(kStateTargetLow, kStateTargetReset | kStateTargetReject | flags,
         kStateTargetReset | kStateTargetReject | kStateTargetFlags);
      return true;
   }
   modifyState(kStateTargetLow, kStateTargetReject, kStateTargetReject);
   if (!waitState(kStateTargetHigh, 0, kStateTargetBusy))
      return false;
   if (initiator) {
      modifyState(kStateInitiator, kStateInitiatorReject, kStateInitiatorReject);
      if (!waitState(kStateInitiator, 0, kStateInitiatorBusy))
         return false;
   }
   modifyState(kStateTargetLow,
      kStateTargetReset | kStateTargetClock | kStateTargetForceClock | flags,
      kStateTargetReset | kStateTargetFlags);
   IODelay(10);
   if (initiator)
      modifyState(kStateInitiator, 0, kStateInitiatorReject);
   modifyState(kStateTargetLow, 0, kStateTargetClock | kStateTargetForceClock);
   return true;
}

bool OpenBCM43::resetCore(UInt32 flags, UInt32 resetFlags)
{
   if (!suspendCore(resetFlags))
      return false;
   modifyState(kStateTargetLow,
      kStateTargetReset | flags | kStateTargetClock | kStateTargetForceClock, 0xFFFFFFFF);
   if (read32(kStateTargetHigh) & kStateTargetError)
      modifyState(kStateTargetHigh, 0, kStateTargetError);
   if (read32(kStateInitiator) & kStateInitiatorErrors)
      modifyState(kStateInitiator, 0, kStateInitiatorErrors);
   modifyState(kStateTargetLow, 0, kStateTargetReset);
   modifyState(kStateTargetLow, 0, kStateTargetForceClock);
   return true;
}

void OpenBCM43::identifyCore(OpenBCM43Core *core)
{
   UInt32 id = read32(kStateIDHigh);

   core->vendor = id >> 16;
   core->code = (id & kIDHighDevice) >> 4;
   core->revision = (id & kIDHighRevision) | ((id & kIDHighRevisionExtension) >> 8);
}

bool OpenBCM43::scanCores(void)
{
   if (!selectCore(0))
      return false;
   identifyCore(&fCores[0]);
   if (fCores[0].vendor != kVendorBroadcom || fCores[0].code != kCoreChipCommon ||
         fCores[0].revision < kChipCommonCountsCores) {
      IOLog("OpenBCM43: the first core is 0x%04x:0x%03x revision %u\n",
         fCores[0].vendor, fCores[0].code, fCores[0].revision);
      return false;
   }
   UInt32 id = read32(kChipCommonID);
   fChip = id & kChipIDChip;
   fChipRevision = (id & kChipIDRevision) >> 16;
   fChipPackage = (id & kChipIDPackage) >> 20;
   fCoreCount = (id & kChipIDCores) >> 24;
   if ((id & kChipIDBus) || fChip != kChipBCM4318 || fCoreCount <= kWirelessCore) {
      IOLog("OpenBCM43: chip 0x%08x is not handled\n", (unsigned)id);
      return false;
   }
   for (UInt32 core = 1; core < fCoreCount; core++) {
      if (!selectCore(core))
         return false;
      identifyCore(&fCores[core]);
   }
   if (fCores[kWirelessCore].code != kCore80211) {
      IOLog("OpenBCM43: core %u is not an 802.11 core\n", kWirelessCore);
      return false;
   }
   return true;
}

bool OpenBCM43::readSPROM(void)
{
   UInt8 image[kSPROMBytes];

   for (UInt32 offset = 0; offset < kSPROMBytes; offset += 2) {
      UInt16 word = read16(kSPROMOffset + offset);
      image[offset] = word & 0xFF;
      image[offset + 1] = word >> 8;
   }
   if (imageCRC(image, kSPROMBytes) != kCRCValid) {
      IOLog("OpenBCM43: the SPROM's checksum is wrong\n");
      return false;
   }
   fSPROM.revision = image[kSPROMRevision];
   if (fSPROM.revision != 2) {
      IOLog("OpenBCM43: SPROM revision %u is not handled\n", fSPROM.revision);
      return false;
   }
   for (UInt32 i = 0; i < 6; i++)
      fSPROM.address[i] = image[kSPROMAddress + (i ^ 1)];
   for (UInt32 i = 0; i < 3; i++)
      fSPROM.pa0[i] = OSReadLittleInt16(image, kSPROMPA0B0 + i * 2);
   fSPROM.boardRevision = image[kSPROMBoardRevision];
   fSPROM.antennas = (image[kSPROMAntennas] & 0x30) >> 4;
   fSPROM.maxPower = image[kSPROMMaxPower];
   fSPROM.idleTSSI = image[kSPROMIdleTSSI];
   fSPROM.antennaGain = image[kSPROMAntennaGain];
   fSPROM.boardFlags = OSReadLittleInt16(image, kSPROMBoardFlags) |
      ((UInt32)OSReadLittleInt16(image, kSPROMBoardFlagsHigh) << 16);
   return true;
}
