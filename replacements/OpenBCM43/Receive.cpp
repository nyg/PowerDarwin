// SPDX-License-Identifier: MIT AND BSD-2-Clause

#include "OpenBCM43.h"
#include <IOKit/IOLib.h>
#include <libkern/OSByteOrder.h>

enum {
   kResetTries = 10,
   kScanDwellMilliseconds = 130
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

   fReceived++;
   if (length < 20 || length > kReceiveDataBytes - kReceiveHeaderOffset) {
      fReceiveErrors++;
      return;
   }
   UInt32 status = OSReadLittleInt32(buffer, 12);
   if (status & kReceiveFCSError) {
      fReceiveErrors++;
      return;
   }
   const UInt8 *frame = buffer + kReceiveHeaderOffset + kPLCPBytes + (status & kReceivePadding ? 2 : 0);
   UInt32 headerBytes = kPLCPBytes + (status & kReceivePadding ? 2 : 0);
   if (length < headerBytes + 24 + 4)
      return;
   UInt8 rssi = buffer[6];
   handleFrame(frame, length - headerBytes - 4, rssi);
}

void OpenBCM43::handleFrame(const UInt8 *frame, UInt32 length, UInt8 rssi)
{
   UInt8 channel = 0, nameLength = 0xFF;

   if (frame[0] != kFrameBeacon) {
      fOtherFrames++;
      stationFrame(frame, length);
      return;
   }
   const UInt8 *name = 0, *rsn = 0;
   UInt32 rsnLength = 0;
   UInt32 offset = kBeaconElementsOffset;
   while (offset + 2 <= length && offset + 2 + frame[offset + 1] <= length) {
      if (frame[offset] == kElementName && frame[offset + 1] <= 32) {
         nameLength = frame[offset + 1];
         name = frame + offset + 2;
      }
      if (frame[offset] == kElementRSN) {
         rsn = frame + offset + 2;
         rsnLength = frame[offset + 1];
      }
      if (frame[offset] == kElementChannel && frame[offset + 1] == 1)
         channel = frame[offset + 2];
      offset += 2 + frame[offset + 1];
   }
   if (length < kBeaconElementsOffset || offset != length || nameLength == 0xFF || channel < 1 || channel > 14) {
      fMalformed++;
      return;
   }
   fBeacons++;
   for (UInt32 i = 0; i < kRecordedBeacons; i++) {
      OpenBCM43Beacon *beacon = &fRecorded[i];
      if (beacon->used && memcmp(beacon->bssid, frame + 16, 6))
         continue;
      if (!beacon->used) {
         beacon->used = true;
         bcopy(frame + 16, beacon->bssid, 6);
         beacon->channel = channel;
         beacon->nameLength = nameLength;
         bcopy(name, beacon->name, nameLength);
         if (rsn)
            parseRSN(rsn, rsnLength, beacon);
         beacon->interval = OSReadLittleInt16(frame, 32);
         beacon->capabilities = OSReadLittleInt16(frame, 34);
         fNetworks++;
      }
      beacon->beacons++;
      if (rssi > beacon->signal)
         beacon->signal = rssi;
      return;
   }
}

IOReturn OpenBCM43::startScan(void)
{
   if (fScanChannel)
      return kIOReturnBusy;
   if (!fWirelessOn && !(fEnabled && powerUp()))
      return kIOReturnNotReady;
   bzero(fRecorded, sizeof(fRecorded));
   fBeacons = fNetworks = fMalformed = fOtherFrames = 0;
   fReceived = fReceiveErrors = 0;
   removeProperty("Scan Networks");
   fScanChannel = 1;
   suspendMAC();
   switchChannel(fScanChannel);
   resumeMAC();
   fScanTimer->setTimeoutMS(kScanDwellMilliseconds);
   return kIOReturnSuccess;
}

void OpenBCM43::scanAction(OSObject *owner, IOTimerEventSource *timer)
{
   OpenBCM43 *self = OSDynamicCast(OpenBCM43, owner);

   if (self)
      self->scanStep();
}

void OpenBCM43::scanStep(void)
{
   if (!fWirelessOn || !fScanChannel)
      return;
   if (fScanChannel == kLastPassiveChannel) {
      fScanChannel = 0;
      reportScan();
      if (fStation == kStationScanning)
         chooseTarget();
      return;
   }
   fScanChannel++;
   suspendMAC();
   switchChannel(fScanChannel);
   resumeMAC();
   fScanTimer->setTimeoutMS(kScanDwellMilliseconds);
}

void OpenBCM43::reportScan(void)
{
   setProperty("Scan Frames", fReceived, 32);
   setProperty("Scan Beacons", fBeacons, 32);
   setProperty("Scan Networks", fNetworks, 32);
   IOLog("OpenBCM43: passive scan: %u frames, %u bad, %u beacons, %u malformed beacons, %u other, %u networks\n",
      (unsigned)fReceived, (unsigned)fReceiveErrors, (unsigned)fBeacons, (unsigned)fMalformed,
      (unsigned)fOtherFrames, (unsigned)fNetworks);
   for (UInt32 i = 0; i < kRecordedBeacons && fRecorded[i].used; i++)
      IOLog("OpenBCM43: network %u: channel %u, interval %u, capabilities 0x%04x, name of %u bytes, %u beacons, signal %u\n",
         (unsigned)i, fRecorded[i].channel, fRecorded[i].interval, fRecorded[i].capabilities,
         fRecorded[i].nameLength, (unsigned)fRecorded[i].beacons, fRecorded[i].signal);
   IOLog("OpenBCM43: %u interrupts, %u stray, %u transmit reports, %u packets dropped\n",
      (unsigned)fInterrupts, (unsigned)fStrayInterrupts, (unsigned)fTransmitReports, (unsigned)fOutputDropped);
}
