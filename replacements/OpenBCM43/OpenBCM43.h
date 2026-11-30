// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_H
#define _OPENBCM43_H

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IOEthernetInterface.h>
#include <IOKit/network/IONetworkMedium.h>
#include <IOKit/pci/IOPCIDevice.h>
#include "Backplane.h"
#include "MAC.h"
#include "PHY.h"
#include "DMA.h"

enum {
   kRecordedBeacons = 64,
   kLastPassiveChannel = 11
};

struct OpenBCM43Buffer {
   IOBufferMemoryDescriptor *memory;
   IODMACommand *dma;
   UInt8 *bytes;
   UInt32 address;
   UInt32 size;
};

struct OpenBCM43Beacon {
   bool used;
   UInt8 bssid[6];
   UInt8 channel;
   UInt8 nameLength;
   UInt8 signal;
   UInt16 interval;
   UInt16 capabilities;
   UInt32 beacons;
};

struct OpenBCM43Core {
   UInt16 code;
   UInt8 revision;
   UInt16 vendor;
};

struct OpenBCM43SPROM {
   UInt8 revision;
   UInt8 address[6];
   UInt8 boardRevision;
   UInt8 antennas;
   UInt16 pa0[3];
   UInt8 maxPower;
   UInt8 idleTSSI;
   UInt32 boardFlags;
   UInt8 antennaGain;
};

class OpenBCM43 : public IOEthernetController
{
   OSDeclareDefaultStructors(OpenBCM43)

public:
   virtual bool start(IOService *provider);
   virtual void stop(IOService *provider);
   virtual void free(void);

   virtual bool createWorkLoop(void);
   virtual IOWorkLoop *getWorkLoop(void) const;
   virtual IOReturn enable(IONetworkInterface *interface);
   virtual IOReturn disable(IONetworkInterface *interface);
   virtual UInt32 outputPacket(mbuf_t packet, void *param);
   virtual IOReturn getHardwareAddress(IOEthernetAddress *address);
   virtual IOReturn setPromiscuousMode(bool active);
   virtual IOReturn setMulticastMode(bool active);
   virtual IOReturn setMulticastList(IOEthernetAddress *addresses, UInt32 count);
   virtual const OSString *newVendorString(void) const;
   virtual const OSString *newModelString(void) const;
   virtual IOReturn setProperties(OSObject *properties);

private:
   IOWorkLoop *fWorkLoop;
   IOInterruptEventSource *fInterruptSource;
   IOTimerEventSource *fScanTimer;
   IOEthernetInterface *fInterface;
   OSDictionary *fMediumDictionary;
   OSData *fMicrocode;
   OSData *fValues;
   OSData *fBandValues;
   bool fEnabled;
   UInt32 fInterrupts;
   UInt32 fStrayInterrupts;
   UInt32 fTransmitReports;
   UInt32 fOutputDropped;
   UInt32 fScanChannel;
   IOPCIDevice *fPCI;
   IOMemoryMap *fRegisterMap;
   volatile UInt8 *fRegisters;
   bool fConfigSaved;
   UInt16 fSavedCommand;
   UInt32 fSavedWindow;
   UInt32 fSavedGPIOOut;
   UInt32 fSavedGPIOOutEnable;
   UInt32 fSavedInterruptMask;
   UInt32 fChannel;
   OpenBCM43Buffer fReceiveRing;
   OpenBCM43Buffer fReceiveBuffers;
   UInt32 fReceiveSlot;
   UInt32 fReceived;
   UInt32 fReceiveErrors;
   UInt32 fBeacons;
   UInt32 fNetworks;
   UInt32 fMalformed;
   UInt32 fOtherFrames;
   OpenBCM43Beacon fRecorded[kRecordedBeacons];
   bool fWirelessOn;
   UInt16 fMicrocodeRevision;
   UInt16 fMicrocodePatch;

   UInt16 fChip;
   UInt8 fChipRevision;
   UInt8 fChipPackage;
   UInt32 fCoreCount;
   OpenBCM43Core fCores[kMaxCores];
   OpenBCM43SPROM fSPROM;

   UInt32 read32(UInt32 offset);
   UInt16 read16(UInt32 offset);
   void write32(UInt32 offset, UInt32 value);
   void write16(UInt32 offset, UInt16 value);

   void modifyState(UInt32 reg, UInt32 value, UInt32 mask);
   bool waitState(UInt32 reg, UInt32 value, UInt32 mask);
   bool suspendCore(UInt32 flags);
   bool resetCore(UInt32 flags, UInt32 resetFlags);
   bool initClocks(void);
   bool preparePCICore(void);
   void setAddressFilter(UInt32 index, const UInt8 *address);
   bool resetWireless(void);
   void selectMemory(UInt32 space, UInt32 offset);
   UInt16 readMemory16(UInt32 space, UInt32 offset);
   void writeMemory16(UInt32 space, UInt32 offset, UInt16 value);
   bool loadMicrocode(OSData *microcode);
   bool writeInitialValues(OSData *values);
   bool bringUp(OSData *microcode, OSData *values, OSData *bandValues);
   void tearDown(void);

   UInt16 readPHY(UInt32 reg);
   void writePHY(UInt32 reg, UInt16 value);
   void setPHY(UInt32 reg, UInt16 set);
   void maskPHY(UInt32 reg, UInt16 mask);
   void setMaskPHY(UInt32 reg, UInt16 mask, UInt16 set);
   UInt16 readRadio(UInt32 reg);
   void writeRadio(UInt32 reg, UInt16 value);
   void setRadio(UInt32 reg, UInt16 set);
   void setMaskRadio(UInt32 reg, UInt16 mask, UInt16 set);
   void writeOFDMTable(UInt32 address, UInt16 value);
   void writeGTable(UInt32 address, UInt16 value);
   void switchChannel(UInt32 channel);
   UInt64 readHostFlags(void);
   void writeHostFlags(UInt64 flags);
   void setAntenna(void);
   void initRadioRegisters(void);
   void initAGC(void);
   void initPHY(UInt32 channel);
   void initMAC(void);

   bool allocateBuffer(OpenBCM43Buffer *buffer, UInt32 size);
   void freeBuffer(OpenBCM43Buffer *buffer);
   void writeReceiveDescriptor(UInt32 slot);
   bool resetReceiveEngine(void);
   bool startReceive(void);
   void stopReceive(void);
   UInt32 receivePending(void);
   void drainReceive(void);
   void receiveFrame(const UInt8 *buffer);
   void handleFrame(const UInt8 *frame, UInt32 length, UInt8 rssi);
   static void interruptAction(OSObject *owner, IOInterruptEventSource *source, int count);
   static void scanAction(OSObject *owner, IOTimerEventSource *timer);
   static IOReturn propertiesAction(OSObject *owner, void *arg0, void *arg1, void *arg2, void *arg3);
   void handleInterrupt(void);
   void enableInterrupts(void);
   void disableInterrupts(void);
   void suspendMAC(void);
   void resumeMAC(void);
   bool powerUp(void);
   IOReturn takeProperties(OSDictionary *properties);
   IOReturn startScan(void);
   void scanStep(void);
   void reportScan(void);
   bool attachNetwork(IOService *provider);
   void detachNetwork(void);

   bool checkConfig(void);
   bool mapRegisters(void);
   void unmapRegisters(void);
   void saveConfig(void);
   void restoreConfig(void);
   void enablePCIClocks(void);
   bool selectCore(UInt32 core);
   void identifyCore(OpenBCM43Core *core);
   bool scanCores(void);
   bool readSPROM(void);
   void publishFacts(void);
};

#endif
