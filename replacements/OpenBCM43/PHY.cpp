// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include "PHYTables.h"
#include <IOKit/IOLib.h>

enum {
   kQuietChannel = 11,
   kRadioAttenuation = 0xA,
   kBasebandAttenuation = 2
};

UInt16 OpenBCM43::readPHY(UInt32 reg)
{
   write16(kPHYControl, reg);
   return read16(kPHYData);
}

void OpenBCM43::writePHY(UInt32 reg, UInt16 value)
{
   write16(kPHYControl, reg);
   write16(kPHYData, value);
}

void OpenBCM43::setPHY(UInt32 reg, UInt16 set)
{
   writePHY(reg, readPHY(reg) | set);
}

void OpenBCM43::maskPHY(UInt32 reg, UInt16 mask)
{
   writePHY(reg, readPHY(reg) & mask);
}

void OpenBCM43::setMaskPHY(UInt32 reg, UInt16 mask, UInt16 set)
{
   writePHY(reg, (readPHY(reg) & mask) | set);
}

UInt16 OpenBCM43::readRadio(UInt32 reg)
{
   write16(kRadioControl, reg | kRadioReadBit);
   return read16(kRadioDataLow);
}

void OpenBCM43::writeRadio(UInt32 reg, UInt16 value)
{
   write16(kRadioControl, reg);
   write16(kRadioDataLow, value);
}

void OpenBCM43::setRadio(UInt32 reg, UInt16 set)
{
   writeRadio(reg, readRadio(reg) | set);
}

void OpenBCM43::setMaskRadio(UInt32 reg, UInt16 mask, UInt16 set)
{
   writeRadio(reg, (readRadio(reg) & mask) | set);
}

void OpenBCM43::writeOFDMTable(UInt32 address, UInt16 value)
{
   writePHY(kPHYTableControl, address);
   writePHY(kPHYTableLow, value);
}

void OpenBCM43::writeGTable(UInt32 address, UInt16 value)
{
   writePHY(kPHYGTableControl, address);
   writePHY(kPHYGTableData, value);
}

void OpenBCM43::tuneRadio(UInt32 channel)
{
   write16(kPHYChannel, sChannelFrequency[channel - 1]);
   write16(kPHYChannelExtension, read16(kPHYChannelExtension) & 0xF7BF);
}

void OpenBCM43::switchChannel(UInt32 channel)
{
   writeMemory16(kMemoryShared, kSharedChannel, channel);
   tuneRadio(channel);
   IOSleep(8);
   fChannel = channel;
}

UInt64 OpenBCM43::readHostFlags(void)
{
   UInt64 high = readMemory16(kMemoryShared, kSharedHostFlagsHigh);
   UInt64 middle = readMemory16(kMemoryShared, kSharedHostFlagsMiddle);
   UInt64 low = readMemory16(kMemoryShared, kSharedHostFlagsLow);

   return (high << 32) | (middle << 16) | low;
}

void OpenBCM43::writeHostFlags(UInt64 flags)
{
   writeMemory16(kMemoryShared, kSharedHostFlagsLow, flags & 0xFFFF);
   writeMemory16(kMemoryShared, kSharedHostFlagsMiddle, (flags >> 16) & 0xFFFF);
   writeMemory16(kMemoryShared, kSharedHostFlagsHigh, (flags >> 32) & 0xFFFF);
}

void OpenBCM43::setAntenna(void)
{
   UInt64 flags = readHostFlags() & ~(UInt64)kHostFlagAntennaHelper;

   writeHostFlags(flags);
   setMaskPHY(kPHYBasebandConfig, 0xFE7F, 3 << 7);
   setPHY(kPHYAntennaDwell, 0x0100);
   setPHY(kPHYAntennaSetting, 0x2000);
   setPHY(kPHYOFDM61, 0x0010);
   setMaskPHY(kPHYDiversityGainBack, 0xFF00, 0x15);
   setMaskPHY(kPHYDiversityAdjust, 0xFF00, 8);
   writePHY(kPHYOFDM9B, 0xDC);
   writeHostFlags(flags | kHostFlagAntennaHelper);
}

void OpenBCM43::initRadioRegisters(void)
{
   writePHY(0x3E, 0x817A);
   setRadio(0x7A, 0x0058);
   writeRadio(0x51, 0x00);
   writeRadio(0x52, 0x40);
   writeRadio(0x53, 0xB7);
   writeRadio(0x54, 0x98);
   writeRadio(0x5A, 0x88);
   writeRadio(0x5B, 0x6B);
   writeRadio(0x5C, 0x0F);
   if (fSPROM.boardFlags & kBoardFlagAlternateIQ) {
      writeRadio(0x5D, 0xFA);
      writeRadio(0x5E, 0xD8);
   } else {
      writeRadio(0x5D, 0xF5);
      writeRadio(0x5E, 0xB8);
   }
   writeRadio(0x73, 0x03);
   writeRadio(0x7D, 0xA8);
   writeRadio(0x7C, 0x01);
   writeRadio(0x7E, 0x08);
   UInt16 value = 0x1E1F;
   for (UInt32 reg = 0x88; reg < 0x98; reg++, value -= 0x0202)
      writePHY(reg, value);
   value = 0x3E3F;
   for (UInt32 reg = 0x98; reg < 0xA8; reg++, value -= 0x0202)
      writePHY(reg, value);
   value = 0x2120;
   for (UInt32 reg = 0xA8; reg < 0xC8; reg++, value += 0x0202)
      writePHY(reg, value & 0x3F3F);
   setRadio(0x7A, 0x0020);
   setRadio(0x51, 0x0004);
   setPHY(kPHYExtension | 0x02, 0x0100);
   setPHY(kPHYOFDM | 0x2B, 0x2000);
   writePHY(0x5B, 0);
   writePHY(0x5C, 0);
}

void OpenBCM43::initPHY(UInt32 channel)
{
   UInt16 ofdm;

   write16(kPHYAnalog, 0);
   initRadioRegisters();
   switchChannel(kQuietChannel);
   writeRadio(0x50, 0x20);
   writeRadio(0x50, 0x23);
   IODelay(40);
   setRadio(0x7C, 0x0002);
   writeRadio(0x50, 0x20);
   setMaskRadio(0x7A, 0x00F8, 0x0007);
   switchChannel(channel);
   writePHY(0x14, 0x0200);
   writePHY(0x2A, 0x88C2);
   writePHY(0x38, 0x0668);
   setMaskPHY(kPHYDACControl, 0xFFC3, kBasebandAttenuation << 2);
   writeMemory16(kMemoryShared, kSharedRadioAttenuation, kRadioAttenuation);
   writeRadio(0x43, kRadioAttenuation);
   setMaskPHY(0x02, 0xFFC0, 0x0004);
   write16(kPHYAnalog, 0);

   if (readPHY(kPHYEncore) & kEncoreEnable)
      setPHY(kPHYEncore, 0x0010);
   else
      maskPHY(kPHYEncore, (UInt16)~0x1010);

   writeGTable(kGTableOriginalTR, 0xC480);
   writePHY(kPHYCRSThreshold1, 0x0098);
   writePHY(kPHYCRSThreshold2, 0x0070);
   writePHY(kPHYOFDM | 0xC9, 0x0080);
   setPHY(kPHYAntennaDwell, 0x0800);
   for (UInt32 i = 0; i < 64; i++)
      writeOFDMTable(kTableRSSI + i, i);
   for (UInt32 i = 0; i < 8; i++)
      writeOFDMTable(kTableAGC2 + i, sNoiseG2[i]);
   const UInt16 *scale = (readPHY(kPHYEncore) & kEncoreEnable) ? sNoiseScaleG3 : sNoiseScaleG2;
   for (UInt32 i = 0; i < 27; i++)
      writeOFDMTable(kTableNoiseScale + i, scale[i]);
   for (UInt32 i = 0; i < 53; i++)
      writeOFDMTable(kTableMinimumSignal + i, sMinimumSignal[i]);
   for (UInt32 i = 0; i < 32; i++)
      writeOFDMTable(kTableWRSSI + i, 0x0820);
   initAGC();
   ofdm = readPHY(kPHYVersionOFDM) & 0xFF;
   if (ofdm > 2)
      writePHY(kPHYPowerDown, 0x1000);
   writeOFDMTable(kTableUnknown0F + 2, 15);
   writeOFDMTable(kTableUnknown0F + 3, 20);
   writeOFDMTable(kTableGainX + 1, 0x0002);
   writeOFDMTable(kTableGainX + 2, 0x0001);
   if (fSPROM.boardFlags & kBoardFlagFEM)
      writeGTable(0x3120, 0xC480);
   writeOFDMTable(kTableUnknown11, 0);
   writeOFDMTable(kTableUnknown11 + 1, 0);

   writePHY(kPHYAnalogOver, 0);
   writePHY(kPHYAnalogOverValue, 0);
   writePHY(kPHYRFOver, 0x400);
   writePHY(kPHYPGAControl, 0xC0);
   if (ofdm == 3 || ofdm == 5) {
      writePHY(kPHYOFDM | 0xC2, 0x1816);
      writePHY(kPHYOFDM | 0xC3, 0x8006);
   }
   if (ofdm == 5)
      setMaskPHY(kPHYOFDM | 0xCC, 0x00FF, 0x1F00);
   writePHY(kPHYOFDM | 0x7E, 0x78);
   setPHY(kPHYExtension | 0x01, 0x80);
   setPHY(kPHYOFDM | 0x3E, 0x4);
   writePHY(0x2E, 0x807F);
   writePHY(0x2F, 0x0202);
   writePHY(kPHYLOMask, 0x8078);
   writePHY(kPHYExtension | 0x05, 0x3230);
   setAntenna();
}

void OpenBCM43::initAGC(void)
{
   static const UInt16 sAGC1[4] = { 254, 13, 19, 25 };
   static const UInt16 sAGC3[4] = { 0, 7, 16, 28 };

   for (UInt32 i = 0; i < 4; i++)
      writeOFDMTable(kTableAGC1 + i, sAGC1[i]);
   setMaskPHY(kPHYCCKShift, 0x00FF, 0x5700);
   setMaskPHY(kPHYOFDM | 0x1A, (UInt16)~0x007F, 0x000F);
   setMaskPHY(kPHYOFDM | 0x1A, (UInt16)~0x3F80, 0x2B80);
   setMaskPHY(kPHYAntennaSetting, 0xF0FF, 0x0300);
   setRadio(0x7A, 0x0008);
   setMaskPHY(kPHYN1P1Gain, (UInt16)~0x000F, 0x0008);
   setMaskPHY(kPHYP1P2Gain, (UInt16)~0x0F00, 0x0600);
   setMaskPHY(kPHYN1N2Gain, (UInt16)~0x0F00, 0x0700);
   setMaskPHY(kPHYN1P1Gain, (UInt16)~0x0F00, 0x0100);
   setMaskPHY(kPHYOFDM | 0x88, (UInt16)~0x00FF, 0x001C);
   setMaskPHY(kPHYOFDM | 0x88, (UInt16)~0x3F00, 0x0200);
   setMaskPHY(kPHYOFDM | 0x96, (UInt16)~0x00FF, 0x001C);
   setMaskPHY(kPHYOFDM | 0x89, (UInt16)~0x00FF, 0x0020);
   setMaskPHY(kPHYOFDM | 0x89, (UInt16)~0x3F00, 0x0200);
   setMaskPHY(kPHYOFDM | 0x82, (UInt16)~0x00FF, 0x002E);
   setMaskPHY(kPHYOFDM | 0x96, 0x00FF, 0x1A00);
   setMaskPHY(kPHYOFDM | 0x81, (UInt16)~0x00FF, 0x0028);
   setMaskPHY(kPHYOFDM | 0x81, 0x00FF, 0x2C00);
   maskPHY(kPHYOFDM | 0x1B, (UInt16)~0x001E);
   writePHY(kPHYOFDM | 0x1F, 0x287A);
   setMaskPHY(kPHYLPFGain, (UInt16)~0x000F, 0x0004);
   writePHY(kPHYOFDM | 0x22, 0x287A);
   setMaskPHY(kPHYLPFGain, 0x0FFF, 0x3000);
   setMaskPHY(kPHYDiversityIndex, 0x8080, 0x7874);
   writePHY(kPHYOFDM | 0x8E, 0x1C00);
   for (UInt32 i = 0; i < 4; i++)
      writeOFDMTable(kTableAGC3 + i, sAGC3[i]);
   maskPHY(kPHYOFDM | 0x26, (UInt16)~0x0003);
   maskPHY(kPHYOFDM | 0x26, (UInt16)~0x1000);
   readPHY(kPHYVersionOFDM);
}
