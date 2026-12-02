// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kInitialValueWide = 0x8000,
   kInitialValueRegister = 0x7FFF,
   kInitialValueRegisters = 0x1000
};

bool OpenBCM43::microcodeValid(OSData *microcode)
{
   UInt32 bytes = microcode->getLength();
   const UInt8 *data = (const UInt8 *)microcode->getBytesNoCopy();

   return bytes > kFirmwareHeaderBytes && !(bytes & 3) && data[0] == kFirmwareTypeMicrocode &&
      OSReadBigInt32(data, 4) == bytes - kFirmwareHeaderBytes;
}

bool OpenBCM43::walkInitialValues(OSData *values, bool write)
{
   UInt32 bytes = values->getLength(), offset = kFirmwareHeaderBytes;
   const UInt8 *data = (const UInt8 *)values->getBytesNoCopy();

   if (bytes < kFirmwareHeaderBytes || data[0] != kFirmwareTypeInitialValues)
      return false;
   UInt32 count = OSReadBigInt32(data, 4);
   for (UInt32 i = 0; i < count; i++) {
      if (offset + 2 > bytes)
         return false;
      UInt16 head = OSReadBigInt16(data, offset), reg = head & kInitialValueRegister;
      UInt32 valueBytes = head & kInitialValueWide ? 4 : 2;
      offset += 2;
      if (reg >= kInitialValueRegisters || offset + valueBytes > bytes)
         return false;
      if (write && valueBytes == 4)
         write32(reg, OSReadBigInt32(data, offset));
      else if (write)
         write16(reg, OSReadBigInt16(data, offset));
      offset += valueBytes;
   }
   return offset == bytes;
}

void OpenBCM43::releaseFirmware(void)
{
   if (fMicrocode)
      fMicrocode->release();
   if (fValues)
      fValues->release();
   if (fBandValues)
      fBandValues->release();
   fMicrocode = fValues = fBandValues = 0;
}

IOReturn OpenBCM43::keepFirmware(OSDictionary *files)
{
   OSData *microcode = OSDynamicCast(OSData, files->getObject("ucode5"));
   OSData *values = OSDynamicCast(OSData, files->getObject("b0g0initvals5"));
   OSData *bandValues = OSDynamicCast(OSData, files->getObject("b0g0bsinitvals5"));

   if (!microcode || !values || !bandValues)
      return kIOReturnBadArgument;
   if (!microcodeValid(microcode) || !walkInitialValues(values, false) || !walkInitialValues(bandValues, false)) {
      IOLog("OpenBCM43: these are not the firmware's files\n");
      return kIOReturnBadArgument;
   }
   if (fWirelessOn)
      return kIOReturnBusy;
   releaseFirmware();
   fMicrocode = OSData::withData(microcode);
   fValues = OSData::withData(values);
   fBandValues = OSData::withData(bandValues);
   if (!fMicrocode || !fValues || !fBandValues) {
      releaseFirmware();
      removeProperty("Firmware Loaded");
      return kIOReturnNoMemory;
   }
   setProperty("Firmware Loaded", kOSBooleanTrue);
   return fEnabled && !powerUp() ? kIOReturnIOError : kIOReturnSuccess;
}
