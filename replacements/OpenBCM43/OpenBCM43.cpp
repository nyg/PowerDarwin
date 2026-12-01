// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOCommandGate.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/network/IOBasicOutputQueue.h>

#define super IOEthernetController
OSDefineMetaClassAndStructors(OpenBCM43, IOEthernetController)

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

bool OpenBCM43::createWorkLoop(void)
{
   fWorkLoop = IOWorkLoop::workLoop();
   return fWorkLoop != 0;
}

IOWorkLoop *OpenBCM43::getWorkLoop(void) const
{
   return fWorkLoop;
}

bool OpenBCM43::attachNetwork(IOService *provider)
{
   fInterruptSource = IOInterruptEventSource::interruptEventSource(this, interruptAction, provider, 0);
   if (!fInterruptSource || fWorkLoop->addEventSource(fInterruptSource) != kIOReturnSuccess) {
      IOLog("OpenBCM43: cannot attach the interrupt\n");
      return false;
   }
   fInterruptSource->disable();
   fScanTimer = IOTimerEventSource::timerEventSource(this, scanAction);
   if (!fScanTimer || fWorkLoop->addEventSource(fScanTimer) != kIOReturnSuccess)
      return false;
   fStationTimer = IOTimerEventSource::timerEventSource(this, stationAction);
   if (!fStationTimer || fWorkLoop->addEventSource(fStationTimer) != kIOReturnSuccess)
      return false;
   fMediumDictionary = OSDictionary::withCapacity(1);
   IONetworkMedium *medium = IONetworkMedium::medium(kIOMediumEthernetAuto, 0);
   if (!fMediumDictionary || !medium)
      return false;
   IONetworkMedium::addMedium(fMediumDictionary, medium);
   medium->release();
   if (!publishMediumDictionary(fMediumDictionary))
      return false;
   setLinkStatus(kIONetworkLinkValid, IONetworkMedium::getMediumWithType(fMediumDictionary, kIOMediumEthernetAuto));
   fQueue = OSDynamicCast(IOGatedOutputQueue, getOutputQueue());
   if (!fQueue)
      return false;
   cryptoInit();
   forgetKeys();
   return attachInterface((IONetworkInterface **)&fInterface, true);
}

void OpenBCM43::detachNetwork(void)
{
   if (fInterface) {
      detachInterface(fInterface, true);
      fInterface->release();
      fInterface = 0;
   }
   if (fScanTimer) {
      fScanTimer->cancelTimeout();
      fWorkLoop->removeEventSource(fScanTimer);
      fScanTimer->release();
      fScanTimer = 0;
   }
   if (fStationTimer) {
      fStationTimer->cancelTimeout();
      fWorkLoop->removeEventSource(fStationTimer);
      fStationTimer->release();
      fStationTimer = 0;
   }
   if (fInterruptSource) {
      fInterruptSource->disable();
      fWorkLoop->removeEventSource(fInterruptSource);
      fInterruptSource->release();
      fInterruptSource = 0;
   }
}

bool OpenBCM43::start(IOService *provider)
{
   if (!super::start(provider))
      return false;
   fPCI = OSDynamicCast(IOPCIDevice, provider);
   if (!fPCI || !fPCI->open(this)) {
      super::stop(provider);
      return false;
   }
   saveConfig();
   if (checkConfig() && mapRegisters()) {
      fPCI->setBusMasterEnable(false);
      fPCI->setMemoryEnable(true);
      enablePCIClocks();
      if (scanCores() && readSPROM()) {
         publishFacts();
         if (attachNetwork(provider)) {
            registerService();
            return true;
         }
      }
   }
   detachNetwork();
   restoreConfig();
   unmapRegisters();
   fPCI->close(this);
   super::stop(provider);
   return false;
}

void OpenBCM43::stop(IOService *provider)
{
   detachNetwork();
   tearDown();
   restoreConfig();
   unmapRegisters();
   fPCI->close(this);
   forgetKeys();
   IOLog("OpenBCM43: stopped\n");
   super::stop(provider);
}

void OpenBCM43::free(void)
{
   unmapRegisters();
   if (fMicrocode)
      fMicrocode->release();
   if (fValues)
      fValues->release();
   if (fBandValues)
      fBandValues->release();
   if (fMediumDictionary)
      fMediumDictionary->release();
   if (fWorkLoop)
      fWorkLoop->release();
   super::free();
}

bool OpenBCM43::powerUp(void)
{
   if (fWirelessOn)
      return true;
   if (!fMicrocode || !fValues || fDMAStuck)
      return false;
   if (!bringUp(fMicrocode, fValues, fBandValues)) {
      tearDown();
      return false;
   }
   fInterrupts = fStrayInterrupts = fTransmitErrors = 0;
   enableInterrupts();
   return true;
}

bool OpenBCM43::configureInterface(IONetworkInterface *interface)
{
   if (!super::configureInterface(interface))
      return false;
   IONetworkData *data = interface->getParameter(kIONetworkStatsKey);
   fNetworkStats = data ? (IONetworkStats *)data->getBuffer() : 0;
   return fNetworkStats != 0;
}

IOReturn OpenBCM43::enable(IONetworkInterface *interface)
{
   fEnabled = true;
   fQueue->setCapacity(kOutputCapacity);
   fQueue->start();
   if (fMicrocode && !powerUp())
      return kIOReturnIOError;
   if (fStation == kStationWaiting) {
      fWaitSeconds = kFirstWaitSeconds;
      waitToJoin();
   }
   return kIOReturnSuccess;
}

IOReturn OpenBCM43::disable(IONetworkInterface *interface)
{
   fEnabled = false;
   lose("interface down");
   fQueue->stop();
   fQueue->flush();
   fQueue->setCapacity(0);
   fOutputStalled = false;
   fTransmitWanted = false;
   tearDown();
   return kIOReturnSuccess;
}

IOOutputQueue *OpenBCM43::createOutputQueue(void)
{
   return IOGatedOutputQueue::withTarget(this, getWorkLoop());
}

IOReturn OpenBCM43::getHardwareAddress(IOEthernetAddress *address)
{
   bcopy(fSPROM.address, address->bytes, sizeof(address->bytes));
   return kIOReturnSuccess;
}

IOReturn OpenBCM43::setPromiscuousMode(bool active)
{
   return kIOReturnSuccess;
}

IOReturn OpenBCM43::setMulticastMode(bool active)
{
   return kIOReturnSuccess;
}

IOReturn OpenBCM43::setMulticastList(IOEthernetAddress *addresses, UInt32 count)
{
   return kIOReturnSuccess;
}

const OSString *OpenBCM43::newVendorString(void) const
{
   return OSString::withCString("Broadcom");
}

const OSString *OpenBCM43::newModelString(void) const
{
   return OSString::withCString("BCM4318");
}

IOReturn OpenBCM43::propertiesAction(OSObject *owner, void *arg0, void *arg1, void *arg2, void *arg3)
{
   OpenBCM43 *self = OSDynamicCast(OpenBCM43, owner);

   return self ? self->takeProperties((OSDictionary *)arg0) : kIOReturnBadArgument;
}

IOReturn OpenBCM43::takeProperties(OSDictionary *properties)
{
   OSDictionary *firmware = OSDynamicCast(OSDictionary, properties->getObject("Firmware"));

   if (firmware) {
      OSData *microcode = OSDynamicCast(OSData, firmware->getObject("ucode5"));
      OSData *values = OSDynamicCast(OSData, firmware->getObject("b0g0initvals5"));
      OSData *bandValues = OSDynamicCast(OSData, firmware->getObject("b0g0bsinitvals5"));
      if (!microcode || !values || !bandValues)
         return kIOReturnBadArgument;
      if (fMicrocode)
         return kIOReturnBusy;
      fMicrocode = OSData::withData(microcode);
      fValues = OSData::withData(values);
      fBandValues = OSData::withData(bandValues);
      if (!fMicrocode || !fValues || !fBandValues)
         return kIOReturnNoMemory;
      setProperty("Firmware Loaded", kOSBooleanTrue);
      if (fEnabled && !powerUp())
         return kIOReturnIOError;
   }
   OSData *name = OSDynamicCast(OSData, properties->getObject("Join"));
   OSData *key = OSDynamicCast(OSData, properties->getObject("Key"));
   if (name) {
      if (key && key->getLength() != sizeof(fPMK))
         return kIOReturnBadArgument;
      return join((const UInt8 *)name->getBytesNoCopy(), name->getLength(), key ? (const UInt8 *)key->getBytesNoCopy() : 0,
         properties->getObject("Keep") == kOSBooleanTrue);
   }
   OSNumber *channel = OSDynamicCast(OSNumber, properties->getObject("Burst"));
   if (channel)
      return burst(channel->unsigned32BitValue());
   if (properties->getObject("Leave") == kOSBooleanTrue) {
      leave("asked to");
      return kIOReturnSuccess;
   }
   if (properties->getObject("Scan") == kOSBooleanTrue)
      return fStation == kStationIdle ? startScan() : kIOReturnBusy;
   return kIOReturnSuccess;
}

IOReturn OpenBCM43::setProperties(OSObject *properties)
{
   OSDictionary *dictionary = OSDynamicCast(OSDictionary, properties);

   if (!dictionary)
      return kIOReturnBadArgument;
   if (IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeAdministrator) != kIOReturnSuccess)
      return kIOReturnNotPrivileged;
   return getCommandGate()->runAction(propertiesAction, dictionary);
}
