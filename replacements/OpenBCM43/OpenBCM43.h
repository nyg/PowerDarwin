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
#include <IOKit/network/IONetworkStats.h>
#include <IOKit/network/IOGatedOutputQueue.h>
#include <IOKit/pci/IOPCIDevice.h>
#include "Backplane.h"
#include "MAC.h"
#include "PHY.h"
#include "DMA.h"
#include "Transmit.h"
#include "Station.h"
#include "Supplicant.h"
#include "Crypto.h"

enum {
   kOutputCapacity = 256,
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
   UInt8 name[32];
   UInt8 group;
   UInt8 rsn[64];
   UInt8 rsnBytes;
   bool ccmp;
   bool psk;
   bool country;
   bool allowed;
   SInt32 powerLimit;
   SInt32 signal;
   UInt16 interval;
   UInt16 capabilities;
   UInt8 rates[16];
   UInt8 rateCount;
   bool protection;
   UInt32 beacons;
};

struct OpenBCM43Core {
   UInt16 code;
   UInt8 revision;
   UInt16 vendor;
};

struct OpenBCM43LO {
   bool valid;
   SInt8 i;
   SInt8 q;
   UInt32 second;
};

struct OpenBCM43LOSearch {
   SInt32 i;
   SInt32 q;
   SInt32 position;
   SInt32 multiplier;
   UInt32 measured;
   UInt16 feed;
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

extern const UInt8 sRSNElement[22];
extern const UInt32 sRSNBytes;

class OpenBCM43 : public IOEthernetController
{
   OSDeclareDefaultStructors(OpenBCM43)

public:
   virtual bool start(IOService *provider);
   virtual void stop(IOService *provider);
   virtual void free(void);

   virtual bool createWorkLoop(void);
   virtual IOWorkLoop *getWorkLoop(void) const;
   virtual bool configureInterface(IONetworkInterface *interface);
   virtual IOReturn enable(IONetworkInterface *interface);
   virtual IOReturn disable(IONetworkInterface *interface);
   virtual UInt32 outputPacket(mbuf_t packet, void *param);
   virtual IOOutputQueue *createOutputQueue(void);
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
   IONetworkStats *fNetworkStats;
   OSDictionary *fMediumDictionary;
   OSData *fMicrocode;
   OSData *fValues;
   OSData *fBandValues;
   bool fRunning;
   bool fEnabled;
   UInt32 fInterrupts;
   UInt32 fStrayInterrupts;
   UInt32 fTransmitReports;
   UInt32 fTransmitErrors;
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
   UInt32 fBaseband;
   UInt32 fRadio;
   UInt8 fBias;
   UInt8 fMagnitude;
   UInt32 fBursts;
   UInt16 fIdleTSSI;
   SInt32 fPowerTable[64];
   bool fPowerTableValid;
   bool fTransmitWanted;
   bool fTransmitReady;
   bool fTransmitBarred;
   bool fSwitchOff;
   SInt32 fPowerLimit;
   UInt32 fStartChannel;
   OpenBCM43Buffer fTransmitRing;
   OpenBCM43Buffer fTransmitBuffers;
   UInt32 fTransmitNext;
   bool fTransmitBusy[kTransmitFrames];
   bool fTransmitUnicast[kTransmitFrames];
   UInt8 fTransmitStep[kTransmitFrames];
   bool fTransmitOFDM[kTransmitFrames];
   UInt8 fTransmitFallback[kTransmitFrames];
   bool fTransmitFallbackOFDM[kTransmitFrames];
   UInt32 fTransmitQueued;
   UInt32 fTransmitAcked;
   UInt32 fTransmitTries;
   UInt32 fTransmitRefused;
   UInt32 fTransmitStrange;
   UInt32 fPowerSamples;
   SInt32 fLastPower;
   SInt32 fLastTSSI;
   UInt32 fOFDMFrames;
   UInt32 fOFDMSent;
   UInt32 fUnmeasuredCCK;
   UInt32 fUnmeasuredOFDM;
   UInt32 fOFDMSamples;
   SInt32 fOFDMPower;
   SInt32 fOFDMTSSI;
   UInt32 fPowerStep;
   bool fPowerHeld;
   UInt32 fStepSamplesCCK;
   UInt32 fStepSamplesOFDM;
   SInt32 fStepCCK;
   SInt32 fStepOFDM;
   UInt32 fStepCCKAt;
   UInt32 fStepOFDMAt;
   bool fLOReady;
   SInt32 fLoopbackGain;
   SInt32 fSwitchGain;
   UInt16 fLNAGain;
   UInt16 fPGAGain;
   bool fBiasMeasured;
   bool fGainChanged;
   bool fMagnitudeChanged;
   UInt32 fBiasSecond;
   UInt32 fLOSeconds;
   UInt32 fLOCalibrations;
   SInt32 fLOI;
   SInt32 fLOQ;
   OpenBCM43LO fLO[kStrongestBaseband + 1][kStrongestRadio + 1];
   UInt32 fStation;
   UInt32 fTries;
   UInt32 fMessages;
   bool fKeep;
   UInt32 fWaitSeconds;
   UInt32 fJoinedSeconds;
   UInt32 fSilentSeconds;
   UInt32 fTargetBeacons;
   UInt32 fTargetBeaconsSeen;
   SInt32 fSignal;
   UInt32 fJoins;
   UInt32 fLosses;
   UInt8 fName[32];
   UInt32 fNameLength;
   OpenBCM43Beacon fTarget;
   IOTimerEventSource *fStationTimer;
   IOGatedOutputQueue *fQueue;
   bool fOutputStalled;
   UInt8 fPMK[32];
   bool fHasPMK;
   UInt8 fPTK[48];
   bool fPTKReady;
   bool fPairwiseInstalled;
   CryptoAES fPairwise;
   UInt8 fANonce[32];
   UInt8 fSNonce[32];
   UInt64 fReplay;
   bool fReplayValid;
   UInt8 fEAPOLVersion;
   CryptoAES fGroup[4];
   UInt8 fGroupBytes[4][kGTKBytes];
   bool fGroupValid[4];
   UInt64 fGroupPN[4];
   UInt8 fPendingGTK[kGTKBytes];
   UInt8 fPendingGTKIndex;
   UInt64 fTransmitPN;
   UInt64 fReceivePN;
   UInt32 fRekeys;
   UInt32 fDataSent;
   UInt32 fDataReceived;
   UInt32 fDecryptErrors;
   UInt32 fReplays;
   UInt32 fDuplicates;
   UInt32 fRetryDuplicates;
   UInt32 fOutOfOrder;
   UInt32 fGroupReplays;
   UInt32 fMissing;
   UInt64 fReceiveWindow;
   UInt32 fPlaintextDropped;
   UInt32 fFragments;
   UInt32 fRateStep;
   UInt32 fRateCount;
   UInt8 fRateLadder[kRateSteps];
   UInt32 fRateChance[kRateSteps];
   UInt32 fRateTries[kRateSteps];
   UInt32 fRateAcks[kRateSteps];
   UInt32 fRateMeasured[kRateSteps];
   UInt32 fRateClock;
   UInt32 fRateFrames;
   UInt32 fRateProbeEvery;
   bool fInputQueued;
   UInt8 fKeyFrame[kEAPOLHeaderBytes + kEAPOLKeyBytes + kMaxKeyData];
   UInt8 fFrame[kTransmitMaxBody];
   OpenBCM43Buffer fReceiveRing;
   OpenBCM43Buffer fReceiveBuffers;
   UInt32 fReceiveSlot;
   UInt32 fReceived;
   UInt32 fReceiveErrors;
   UInt32 fErrorsBefore;
   UInt32 fReportsBefore;
   UInt32 fBeacons;
   UInt32 fNetworks;
   UInt32 fMalformed;
   UInt32 fOtherFrames;
   OpenBCM43Beacon fRecorded[kRecordedBeacons];
   bool fWirelessOn;
   bool fDMAStuck;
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
   static bool microcodeValid(OSData *microcode);
   bool walkInitialValues(OSData *values, bool write);
   void releaseFirmware(void);
   IOReturn keepFirmware(OSDictionary *files);
   bool bringUp(OSData *microcode, OSData *values, OSData *bandValues);
   bool coreInReset(void);
   void freeDMA(void);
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
   bool stopReceive(void);
   void offerReceiveSlots(void);
   UInt32 receivePending(void);
   void drainReceive(void);
   void receiveFrame(const UInt8 *buffer);
   static SInt32 signalOf(const UInt8 *buffer);
   void handleFrame(const UInt8 *frame, UInt32 length, SInt32 signal);
   static void interruptAction(OSObject *owner, IOInterruptEventSource *source, int count);
   static void scanAction(OSObject *owner, IOTimerEventSource *timer);
   static IOReturn stopAction(OSObject *owner, void *arg0, void *arg1, void *arg2, void *arg3);
   static IOReturn propertiesAction(OSObject *owner, void *arg0, void *arg1, void *arg2, void *arg3);
   void handleInterrupt(void);
   void enableInterrupts(void);
   void disableInterrupts(void);
   void switchOff(const char *why);
   void haltMicrocode(void);
   bool suspendMAC(void);
   void resumeMAC(void);
   bool powerUp(void);
   IOReturn takeProperties(OSDictionary *properties);
   IOReturn startScan(void);
   void scanStep(void);
   void reportScan(void);
   void initTransmit(void);
   bool startTransmit(void);
   bool stopTransmit(void);
   void writeTransmitDescriptor(UInt32 slot, UInt32 address, UInt32 bytes, UInt32 flags);
   bool mayTransmit(void);
   bool sendFrame(const UInt8 *frame, UInt32 bytes, UInt8 rate, UInt8 step = kRateNone, UInt8 fallbackRate = 0, UInt8 fallbackStep = kRateNone);
   void drainTransmitStatus(void);
   bool estimatePower(UInt32 where, SInt32 *quarterDBm, SInt32 *tssi);
   bool takePower(UInt32 where, SInt32 *power, SInt32 *tssi, UInt32 *samples);
   void checkPower(void);
   void countSent(bool ofdm);
   void countReport(bool ofdm, bool fallbackOFDM, UInt32 tries);
   void countReceived(const UInt8 *buffer, const UInt8 *frame);
   void clearPowerReadings(void);
   void resetPower(void);
   void restartPower(bool strongest);
   void holdPower(const char *why);
   void adjustPower(void);
   void barUnmeasured(void);
   void barTransmission(void);
   void setState(UInt32 state);
   static void parseRSN(const UInt8 *element, UInt32 length, OpenBCM43Beacon *beacon);
   static void parseCountry(const UInt8 *element, UInt32 length, OpenBCM43Beacon *beacon);
   IOReturn join(const UInt8 *name, UInt32 length, const UInt8 *key, bool keep);
   bool startJoin(void);
   void forgetSession(void);
   void forgetKeys(void);
   void clearCounters(void);
   bool waitsLong(void);
   void countReplay(const UInt8 *frame, bool unicast, UInt64 number);
   bool sendKeyFrame(UInt16 info, UInt64 replay, const UInt8 *nonce, const UInt8 *data, UInt32 dataBytes, bool protect);
   bool keyFrameValid(const UInt8 *eapol, UInt32 bytes);
   void installGroupKey(const UInt8 *gtk, UInt8 index, UInt64 packetNumber);
   bool takeKeyData(const UInt8 *wrapped, UInt32 bytes, bool pairwise, UInt64 packetNumber);
   void takeEAPOL(const UInt8 *eapol, UInt32 bytes, bool encrypted);
   void resetRates(void);
   void learnRate(UInt32 step, bool acked, UInt32 tries);
   void learnReport(UInt32 step, UInt32 fallback, bool acked, UInt32 tries);
   UInt32 fallbackStep(UInt32 step);
   bool rateStale(UInt32 step);
   UInt32 chooseRateStep(void);
   void buildDataHeader(UInt8 *frame, const UInt8 *destination, bool protect);
   bool sendProtected(const UInt8 *destination, UInt8 typeHigh, UInt8 typeLow, UInt32 payload, UInt32 step);
   bool sendEAPOL(const UInt8 *eapol, UInt32 bytes, bool protect);
   void takeData(UInt8 *frame, UInt32 length);
   void flushInput(void);
   void leave(const char *why);
   void lose(const char *why);
   void endAssociation(const char *why);
   void waitToJoin(void);
   void monitor(void);
   void publishStatistics(void);
   void publishNetworks(void);
   void buildHeader(UInt8 *frame, UInt8 type);
   void chooseTarget(void);
   void stationStep(void);
   static void stationAction(OSObject *owner, IOTimerEventSource *timer);
   void stationFrame(const UInt8 *frame, UInt32 length);
   void writeRAM(UInt32 offset, UInt32 value);
   void tuneRadio(UInt32 channel);
   void setBaseband(UInt32 baseband);
   void setAttenuation(UInt32 baseband, UInt32 radio);
   void setTransmitAttenuation(UInt32 baseband, UInt32 radio);
   void dummyTransmission(void);
   void buildPowerTable(void);
   bool calibrateTransmit(void);
   bool idleBurst(void);
   bool loopbackReaches(UInt32 gain);
   void measureLoopbackGain(void);
   UInt16 measureFeed(UInt16 lna, UInt16 pga, UInt16 trsw);
   void measureTransmitControl(void);
   void selectReceiveGain(SInt32 gain);
   void writeLO(SInt32 i, SInt32 q);
   bool probeLO(OpenBCM43LOSearch *search, SInt32 *i, SInt32 *q);
   void searchLO(SInt32 *i, SInt32 *q, SInt32 *gain);
   void calibrateLO(UInt32 baseband, UInt32 radio);
   void resetLO(void);
   void adjustLO(void);
   void refreshLO(void);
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
