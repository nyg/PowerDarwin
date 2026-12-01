// SPDX-License-Identifier: MIT

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>

IOReturn OpenBCM43::takeProperties(OSDictionary *properties)
{
   OSDictionary *firmware = OSDynamicCast(OSDictionary, properties->getObject("Firmware"));
   OSData *name = OSDynamicCast(OSData, properties->getObject("Join"));
   OSData *key = OSDynamicCast(OSData, properties->getObject("Key"));

   if (!fRunning)
      return kIOReturnNotReady;
   if (firmware)
      return keepFirmware(firmware);
   if (name) {
      if (!key || key->getLength() != sizeof(fPMK))
         return kIOReturnBadArgument;
      return join((const UInt8 *)name->getBytesNoCopy(), name->getLength(), (const UInt8 *)key->getBytesNoCopy(),
         properties->getObject("Keep") == kOSBooleanTrue);
   }
   if (properties->getObject("Leave") == kOSBooleanTrue) {
      leave("asked to");
      return kIOReturnSuccess;
   }
   if (properties->getObject("Scan") == kOSBooleanTrue)
      return fStation == kStationIdle ? startScan() : kIOReturnBusy;
   return kIOReturnBadArgument;
}
