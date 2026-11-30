// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

#define super IOService
OSDefineMetaClassAndStructors(OpenBCM43, IOService)

bool OpenBCM43::mapRegisters(void)
{
   fRegisterMap = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
   if (!fRegisterMap || fRegisterMap->getLength() < kRegisterBytes) {
      IOLog("OpenBCM43: cannot map the registers\n");
      return false;
   }
   fRegisters = (volatile UInt8 *)fRegisterMap->getVirtualAddress();
   return true;
}

bool OpenBCM43::checkConfig(void)
{
   UInt32 identity = fPCI->configRead32(kIOPCIConfigVendorID);
   UInt32 bar = fPCI->configRead32(kIOPCIConfigBaseAddress0);
   UInt32 capability = fPCI->configRead32(kConfigPowerCapability);
   UInt32 power = fPCI->configRead32(kConfigPowerControl);

   IOLog("OpenBCM43: PCI 0x%08x, command 0x%04x, BAR 0x%08x, power 0x%08x 0x%08x, window 0x%08x, GPIO 0x%02x 0x%02x 0x%02x\n",
      (unsigned)identity, fPCI->configRead16(kIOPCIConfigCommand), (unsigned)bar, (unsigned)capability, (unsigned)power,
      (unsigned)fPCI->configRead32(kConfigCoreWindow), (unsigned)fPCI->configRead32(kConfigGPIOIn) & 0xFF,
      (unsigned)fPCI->configRead32(kConfigGPIOOut) & 0xFF, (unsigned)fPCI->configRead32(kConfigGPIOOutEnable) & 0xFF);
   if (identity != kPCIIdentity || !(bar & ~0xF)) {
      IOLog("OpenBCM43: unexpected PCI configuration\n");
      return false;
   }
   if ((capability & 0xFF) != kPowerCapabilityID || (power & kPowerStateMask)) {
      IOLog("OpenBCM43: the chip is not in D0\n");
      return false;
   }
   return true;
}

void OpenBCM43::unmapRegisters(void)
{
   fRegisters = 0;
   if (fRegisterMap) {
      fRegisterMap->release();
      fRegisterMap = 0;
   }
}

void OpenBCM43::publishFacts(void)
{
   bool validAddress = !(fSPROM.address[0] & 1) && (fSPROM.address[0] | fSPROM.address[1] | fSPROM.address[2]);

   setProperty("Chip", fChip, 32);
   setProperty("Chip Revision", fChipRevision, 32);
   setProperty("Chip Package", fChipPackage, 32);
   setProperty("SPROM Revision", fSPROM.revision, 32);
   setProperty("Board Revision", fSPROM.boardRevision, 32);
   setProperty("Board Flags", fSPROM.boardFlags, 32);
   setProperty("Maximum Power", fSPROM.maxPower, 32);
   IOLog("OpenBCM43: BCM%04x revision %u package %u, %u cores\n",
      fChip, fChipRevision, fChipPackage, (unsigned)fCoreCount);
   for (UInt32 i = 0; i < fCoreCount; i++)
      IOLog("OpenBCM43: core %u: 0x%03x revision %u vendor 0x%04x\n",
         (unsigned)i, fCores[i].code, fCores[i].revision, fCores[i].vendor);
   IOLog("OpenBCM43: SPROM revision %u, board revision 0x%02x, flags 0x%08x, antennas %u, PA 0x%04x 0x%04x 0x%04x\n",
      fSPROM.revision, fSPROM.boardRevision, (unsigned)fSPROM.boardFlags, fSPROM.antennas,
      fSPROM.pa0[0], fSPROM.pa0[1], fSPROM.pa0[2]);
   IOLog("OpenBCM43: maximum power %u quarter dBm, idle TSSI %u, antenna gain 0x%02x, address %s\n",
      fSPROM.maxPower, fSPROM.idleTSSI, fSPROM.antennaGain, validAddress ? "valid" : "invalid");
}

bool OpenBCM43::start(IOService *provider)
{
   if (!super::start(provider))
      return false;
   fPCI = OSDynamicCast(IOPCIDevice, provider);
   if (!fPCI || !fPCI->open(this))
      return false;
   saveConfig();
   if (checkConfig() && mapRegisters()) {
      fPCI->setBusMasterEnable(false);
      fPCI->setMemoryEnable(true);
      enablePCIClocks();
      if (scanCores() && readSPROM()) {
         publishFacts();
         registerService();
         return true;
      }
   }
   restoreConfig();
   unmapRegisters();
   fPCI->close(this);
   super::stop(provider);
   return false;
}

void OpenBCM43::stop(IOService *provider)
{
   for (UInt32 i = 0; fBusy && i < 200; i++)
      IOSleep(50);
   tearDown();
   restoreConfig();
   unmapRegisters();
   fPCI->close(this);
   IOLog("OpenBCM43: stopped\n");
   super::stop(provider);
}

void OpenBCM43::free(void)
{
   unmapRegisters();
   super::free();
}
