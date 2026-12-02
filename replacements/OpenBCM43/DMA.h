// SPDX-License-Identifier: MIT AND BSD-2-Clause

#ifndef _OPENBCM43_DMA_H
#define _OPENBCM43_DMA_H

enum {
   kDMABase = 0x200,
   kDMAReceiveControl = kDMABase + 0x10,
   kDMAReceiveRing = kDMABase + 0x14,
   kDMAReceiveIndex = kDMABase + 0x18,
   kDMAReceiveStatus = kDMABase + 0x1C,
   kDMAReceiveEnable = 0x1,
   kDMAReceiveOffsetShift = 1,
   kDMAParityDisable = 0x800,
   kDMAAddressExtensionShift = 16,
   kDMAReceivePointer = 0xFFF,
   kDMAReceiveState = 0xF000,
   kDMADescriptorEnd = 0x10000000,
   kDMAClientWindow = 0x40000000,
   kDMAAddressMask = 0x3FFFFFFF,
   kDMADescriptorBytes = 8
};

enum {
   kReceiveSlots = 32,
   kReceiveBufferBytes = 4096,
   kReceiveDataBytes = 2400,
   kReceiveHeaderOffset = 30,
   kReceiveHeaderBytes = 20,
   kPLCPBytes = 6,
   kReceiveFCSError = 0x1,
   kReceivePadding = 0x4,
   kReceiveOFDM = 0x1,
   kReceiveGained = 0x400
};

enum {
   kFrameBeacon = 0x80,
   kBeaconElementsOffset = 36,
   kElementName = 0,
   kElementChannel = 3
};

#endif
