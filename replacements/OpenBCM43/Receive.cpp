// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kResetTries = 10,
   kLengthTries = 5
};

bool OpenBCM43::allocateBuffer(OpenBCM43Buffer *buffer, UInt32 size)
{
   IODMACommand::Segment32 segment;
   UInt64 offset = 0;
   UInt32 segments = 1;

   size = (size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
   buffer->memory = IOBufferMemoryDescriptor::withOptions(kIODirectionInOut | kIOMemoryPhysicallyContiguous, size, PAGE_SIZE);
   if (!buffer->memory)
      return false;
   buffer->bytes = (UInt8 *)buffer->memory->getBytesNoCopy();
   buffer->size = size;
   bzero(buffer->bytes, size);
   buffer->dma = IODMACommand::withSpecification(kIODMACommandOutputHost32, 32, size, IODMACommand::kMapped, size, PAGE_SIZE);
   if (!buffer->dma || buffer->dma->setMemoryDescriptor(buffer->memory) != kIOReturnSuccess)
      return false;
   if (buffer->dma->gen32IOVMSegments(&offset, &segment, &segments) != kIOReturnSuccess || segments != 1 || segment.fLength != size)
      return false;
   buffer->address = segment.fIOVMAddr;
   return true;
}

void OpenBCM43::freeBuffer(OpenBCM43Buffer *buffer)
{
   if (buffer->dma) {
      buffer->dma->clearMemoryDescriptor();
      buffer->dma->release();
   }
   if (buffer->memory)
      buffer->memory->release();
   bzero(buffer, sizeof(*buffer));
}

void OpenBCM43::writeReceiveDescriptor(UInt32 slot)
{
   UInt32 address = fReceiveBuffers.address + slot * kReceiveBufferBytes;
   UInt32 control = kReceiveDataBytes & 0x1FFF;

   control |= (address >> 30) << kDMAAddressExtensionShift;
   if (slot == kReceiveSlots - 1)
      control |= kDMADescriptorEnd;
   OSWriteLittleInt32(fReceiveRing.bytes, slot * kDMADescriptorBytes, control);
   OSWriteLittleInt32(fReceiveRing.bytes, slot * kDMADescriptorBytes + 4, (address & kDMAAddressMask) | kDMAClientWindow);
}

bool OpenBCM43::resetReceiveEngine(void)
{
   write32(kDMAReceiveControl, 0);
   for (UInt32 i = 0; i < kResetTries; i++) {
      if (!(read32(kDMAReceiveStatus) & kDMAReceiveState))
         return true;
      IODelay(1000);
   }
   IOLog("OpenBCM43: receive engine did not stop\n");
   return false;
}

bool OpenBCM43::startReceive(void)
{
   if (!allocateBuffer(&fReceiveRing, kReceiveSlots * kDMADescriptorBytes) ||
         !allocateBuffer(&fReceiveBuffers, kReceiveSlots * kReceiveBufferBytes)) {
      IOLog("OpenBCM43: no receive memory\n");
      freeBuffer(&fReceiveRing);
      freeBuffer(&fReceiveBuffers);
      return false;
   }
   if (!resetReceiveEngine())
      return false;
   fPCI->setBusMasterEnable(true);
   for (UInt32 slot = 0; slot < kReceiveSlots; slot++)
      writeReceiveDescriptor(slot);
   OSSynchronizeIO();
   UInt32 ring = fReceiveRing.address;
   UInt32 control = (kReceiveHeaderOffset << kDMAReceiveOffsetShift) | kDMAReceiveEnable | kDMAParityDisable |
      ((ring >> 30) << kDMAAddressExtensionShift);
   write32(kDMAReceiveControl, control);
   write32(kDMAReceiveRing, (ring & kDMAAddressMask) | kDMAClientWindow);
   write32(kDMAReceiveIndex, kReceiveSlots * kDMADescriptorBytes);
   fReceiveSlot = 0;
   return true;
}

void OpenBCM43::stopReceive(void)
{
   if (!fRegisters)
      return;
   if (!fReceiveRing.memory) {
      freeBuffer(&fReceiveRing);
      freeBuffer(&fReceiveBuffers);
      return;
   }
   resetReceiveEngine();
   fPCI->setBusMasterEnable(false);
   freeBuffer(&fReceiveRing);
   freeBuffer(&fReceiveBuffers);
}

UInt32 OpenBCM43::receivePending(void)
{
   return (read32(kDMAReceiveStatus) & kDMAReceivePointer) / kDMADescriptorBytes;
}

void OpenBCM43::drainReceive(void)
{
   UInt32 hardware = receivePending();

   for (UInt32 i = 0; i < kReceiveSlots && fWirelessOn && fReceiveSlot != hardware; i++) {
      const UInt8 *buffer = fReceiveBuffers.bytes + fReceiveSlot * kReceiveBufferBytes;
      receiveFrame(buffer);
      if (!fWirelessOn)
         return;
      UInt32 slot = fReceiveSlot;
      bzero(fReceiveBuffers.bytes + slot * kReceiveBufferBytes, kReceiveHeaderBytes);
      writeReceiveDescriptor(slot);
      fReceiveSlot = (slot + 1) % kReceiveSlots;
   }
   write32(kDMAReceiveIndex, fReceiveSlot * kDMADescriptorBytes);
   flushInput();
}

void OpenBCM43::receiveFrame(const UInt8 *buffer)
{
   UInt32 length = OSReadLittleInt16(buffer, 0);

   for (UInt32 i = 0; i < kLengthTries && !length; i++) {
      IODelay(2);
      OSSynchronizeIO();
      length = OSReadLittleInt16(buffer, 0);
   }
   fReceived++;
   if (length < 20 || length > kReceiveDataBytes - kReceiveHeaderOffset) {
      fReceiveErrors++;
      fNetworkStats->inputErrors++;
      return;
   }
   UInt32 status = OSReadLittleInt32(buffer, 12);
   if (status & kReceiveFCSError) {
      fReceiveErrors++;
      fNetworkStats->inputErrors++;
      return;
   }
   const UInt8 *frame = buffer + kReceiveHeaderOffset + kPLCPBytes + (status & kReceivePadding ? 2 : 0);
   UInt32 headerBytes = kPLCPBytes + (status & kReceivePadding ? 2 : 0);
   if (length < headerBytes + 24 + 4)
      return;
   countOFDM(buffer, frame);
   handleFrame(frame, length - headerBytes - 4, signalOf(buffer));
}
