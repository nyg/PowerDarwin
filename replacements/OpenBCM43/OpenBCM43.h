// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_H
#define _OPENBCM43_H

#include <IOKit/IOService.h>
#include <IOKit/pci/IOPCIDevice.h>
#include "Backplane.h"
#include "MAC.h"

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

class OpenBCM43 : public IOService
{
   OSDeclareDefaultStructors(OpenBCM43)

public:
   virtual bool start(IOService *provider);
   virtual void stop(IOService *provider);
   virtual void free(void);

private:
   IOPCIDevice *fPCI;
   IOMemoryMap *fRegisterMap;
   volatile UInt8 *fRegisters;
   bool fConfigSaved;
   UInt16 fSavedCommand;
   UInt32 fSavedWindow;
   UInt32 fSavedGPIOOut;
   UInt32 fSavedGPIOOutEnable;
   UInt32 fSavedInterruptMask;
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

   virtual IOReturn setProperties(OSObject *properties);

   void modifyState(UInt32 reg, UInt32 value, UInt32 mask);
   bool waitState(UInt32 reg, UInt32 value, UInt32 mask);
   bool suspendCore(UInt32 flags);
   bool resetCore(UInt32 flags, UInt32 resetFlags);
   bool initClocks(void);
   bool resetWireless(void);
   void selectMemory(UInt32 space, UInt32 offset);
   UInt16 readMemory16(UInt32 space, UInt32 offset);
   void writeMemory16(UInt32 space, UInt32 offset, UInt16 value);
   bool loadMicrocode(OSData *microcode);
   bool writeInitialValues(OSData *values);
   bool bringUp(OSData *microcode, OSData *values, OSData *bandValues);
   void tearDown(void);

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
