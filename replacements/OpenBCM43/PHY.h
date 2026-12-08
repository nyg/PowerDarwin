// SPDX-License-Identifier: MIT AND BSD-2-Clause

#ifndef _OPENBCM43_PHY_H
#define _OPENBCM43_PHY_H

enum {
   kPHYControl = 0x3FC,
   kPHYData = 0x3FE,
   kPHYAntennaDiversity = 0x3E2,
   kPHYAnalog = 0x3E6,
   kPHYChannel = 0x3F0,
   kPHYChannelExtension = 0x3F4,
   kRadioID2050 = 0x2050,
   kRadioSynthesizerDelay = 8,
   kRadioReadBit = 0x80
};

enum {
   kPHYOFDM = 0x400,
   kPHYExtension = 0x800,
   kPHYCCKBasebandConfig = 0x01,
   kPHYPGAControl = 0x15,
   kPHYLOLeakage = 0x2D,
   kPHYSyncControl = 0x35,
   kPHYDACControl = 0x60,
   kPHYTableControl = kPHYOFDM | 0x72,
   kPHYTableLow = kPHYOFDM | 0x73,
   kPHYTableHigh = kPHYOFDM | 0x74,
   kPHYVersionOFDM = kPHYOFDM | 0x00,
   kPHYBasebandConfig = kPHYOFDM | 0x01,
   kPHYPowerDown = kPHYOFDM | 0x03,
   kPHYCRS0 = kPHYOFDM | 0x29,
   kPHYAntennaDwell = kPHYOFDM | 0x2B,
   kPHYEncore = kPHYOFDM | 0x49,
   kPHYOFDM61 = kPHYOFDM | 0x61,
   kPHYDiversityGainBack = kPHYOFDM | 0xAD,
   kPHYDiversityAdjust = kPHYOFDM | 0x27,
   kPHYDiversityIndex = kPHYOFDM | 0xA8,
   kPHYAntennaSetting = kPHYOFDM | 0x8C,
   kPHYOFDM9B = kPHYOFDM | 0x9B,
   kPHYN1P1Gain = kPHYOFDM | 0xA0,
   kPHYP1P2Gain = kPHYOFDM | 0xA1,
   kPHYN1N2Gain = kPHYOFDM | 0xA2,
   kPHYCCKShift = kPHYOFDM | 0xA5,
   kPHYLPFGain = kPHYOFDM | 0x20,
   kPHYCRSThreshold1 = kPHYOFDM | 0xC0,
   kPHYCRSThreshold2 = kPHYOFDM | 0xC1,
   kPHYGTableControl = kPHYExtension | 0x03,
   kPHYGTableData = kPHYExtension | 0x04,
   kPHYAnalogOver = kPHYExtension | 0x14,
   kPHYAnalogOverValue = kPHYExtension | 0x15,
   kPHYClassControl = kPHYExtension | 0x02,
   kPHYRFOver = kPHYExtension | 0x11,
   kPHYRFOverValue = kPHYExtension | 0x12,
   kPHYLOMask = kPHYExtension | 0x0F,
   kPHYLOControl = kPHYExtension | 0x10,
   kPHYTSSI = 0x29
};

enum {
   kTableAGC1 = 0x00 << 10,
   kTableGainX = 0x01 << 10,
   kTableAGC3 = 0x02 << 10,
   kTableWRSSI = 0x04 << 10,
   kTableNoiseScale = 0x05 << 10,
   kTableAGC2 = 0x06 << 10,
   kTableUnknown0F = 0x0F << 10,
   kTableRSSI = 0x10 << 10,
   kTableUnknown11 = (0x11 << 10) | 4,
   kTableMinimumSignal = 0x14 << 10,
   kGTableOriginalTR = (0x2E << 10) | 0x298
};

enum {
   kBoardFlagADCDivider = 0x8,
   kBoardFlagFEM = 0x800,
   kBoardFlagExternalLNA = 0x1000,
   kBoardFlagAlternateIQ = 0x8000
};

enum {
   kStrongestBaseband = 11,
   kStrongestRadio = 15
};

enum {
   kEncoreEnable = 0x200,
   kHostFlagAntennaHelper = 0x1,
   kHostFlagSymbolWorkaround = 0x2,
   kHostFlagCCKBoost = 0x8
};

#endif
