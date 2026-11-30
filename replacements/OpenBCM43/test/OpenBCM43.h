// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_TEST_H
#define _OPENBCM43_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <libkern/OSByteOrder.h>

typedef uint8_t UInt8;
typedef uint16_t UInt16;
typedef uint32_t UInt32;
typedef uint64_t UInt64;
typedef int32_t SInt32;

#include "Crypto.h"
#include "Transmit.h"
#include "Station.h"
#include "Supplicant.h"

typedef int IOReturn;
enum { kIOReturnSuccess = 0, kIOReturnOutputSuccess = 0, kIOReturnOutputDropped = 1, kIOReturnOutputStall = 2 };
enum { kIONetworkLinkValid = 1, kIONetworkLinkActive = 2, kIOMediumEthernetAuto = 3 };
enum { kMACFilterSelf = 0 };
enum { kElementName = 0 };
enum { MBUF_DONTWAIT = 0 };

struct mbuf_stub {
   UInt8 bytes[4096];
   UInt32 length;
};
typedef mbuf_stub *mbuf_t;

inline UInt32 mbuf_pkthdr_len(mbuf_t m) { return m->length; }
inline int mbuf_copydata(mbuf_t m, UInt32 offset, UInt32 bytes, void *out) { memcpy(out, m->bytes + offset, bytes); return 0; }
inline int mbuf_copyback(mbuf_t m, UInt32 offset, UInt32 bytes, const void *in, int) { memcpy(m->bytes + offset, in, bytes); m->length = offset + bytes > m->length ? offset + bytes : m->length; return 0; }

inline void read_random(void *out, unsigned bytes) { static UInt8 n = 1; UInt8 *p = (UInt8 *)out; while (bytes--) *p++ = n += 7; }
inline void IOLog(const char *, ...) {}

struct IOTimerStub {
   bool cancelled;
   UInt32 timeout;
   void setTimeoutMS(UInt32 ms) { timeout = ms; cancelled = false; }
   void cancelTimeout(void) { cancelled = true; }
};

struct IONetworkInterface {
   enum { kInputOptionQueuePacket = 1 };
   UInt8 last[4096];
   UInt32 lastBytes, packets;
   int inputPacket(mbuf_t m, UInt32 bytes, int) { memcpy(last, m->bytes, bytes); lastBytes = bytes; packets++; return 0; }
   void flushInputQueue(void) {}
};

struct OpenBCM43Beacon {
   UInt8 bssid[6];
   UInt8 rsn[64];
   UInt8 rsnBytes;
   UInt16 capabilities;
};

struct IONetworkMedium {
   static IONetworkMedium *getMediumWithType(void *, int) { return 0; }
};

extern const UInt8 sRSNElement[22];
extern const UInt32 sRSNBytes;


struct OpenBCM43SPROM { UInt8 address[6]; };

class OpenBCM43 {
public:
   OpenBCM43(void) { memset((void *)this, 0, sizeof(*this)); }
   UInt8 sent[16][2400];
   UInt32 sentBytes[16], sentCount;
   UInt32 state, leaves;
   char lastLeave[64];
   OpenBCM43SPROM fSPROM;
   OpenBCM43Beacon fTarget;
   IOTimerStub stubTimer, *fStationTimer;
   IONetworkInterface stubInterface, *fInterface;
   void *fMediumDictionary;
   UInt32 fStation, fMessages, fRekeys, fDataSent, fDataReceived, fDecryptErrors, fReplays, fPlaintextDropped, fOutputDropped;
   UInt32 linkActive, linkChanges;
   bool fHasPMK, fPTKReady, fPairwiseInstalled, fReplayValid, fOutputStalled, fInputQueued;
   UInt8 fPMK[32], fPTK[48], fANonce[32], fSNonce[32], fEAPOLVersion;
   UInt64 fReplay, fTransmitPN, fReceivePN, fGroupPN[4];
   CryptoAES fPairwise, fGroup[4];
   UInt8 fGroupBytes[4][16], fPendingGTK[16], fPendingGTKIndex;
   bool fGroupValid[4];
   UInt32 fRateStep, fRateGood, fRateBad, fTransmitNext;
   bool fTransmitBusy[kTransmitFrames];
   UInt8 fKeyFrame[kEAPOLHeaderBytes + kEAPOLKeyBytes + kMaxKeyData];
   UInt8 fFrame[kTransmitMaxBody];
   bool mayTransmit(void) { return true; }
   bool sendFrame(const UInt8 *frame, UInt32 bytes, UInt8) { memcpy(sent[sentCount % 16], frame, bytes); sentBytes[sentCount % 16] = bytes; sentCount++; return true; }
   void setState(UInt32 s) { fStation = s; state = s; }
   void leave(const char *why) { leaves++; strncpy(lastLeave, why, sizeof(lastLeave) - 1); }
   void setLinkStatus(int s, IONetworkMedium *, UInt64 = 0) { linkActive = (s & kIONetworkLinkActive) != 0; linkChanges++; }
   mbuf_t allocatePacket(UInt32) { static mbuf_stub m; m.length = 0; return &m; }
   void freePacket(mbuf_t) {}
   void forgetKeys(void);
   bool sendKeyFrame(UInt16 info, UInt64 replay, const UInt8 *nonce, const UInt8 *data, UInt32 dataBytes, bool protect);
   bool keyFrameValid(const UInt8 *eapol, UInt32 bytes);
   void installGroupKey(const UInt8 *gtk, UInt8 index, UInt64 packetNumber);
   bool takeKeyData(const UInt8 *wrapped, UInt32 bytes, bool pairwise, UInt64 packetNumber);
   void takeEAPOL(const UInt8 *eapol, UInt32 bytes, bool encrypted);
   void resetRates(void);
   void learnRate(bool acked, UInt32 tries);
   void buildDataHeader(UInt8 *frame, const UInt8 *destination, bool protect);
   bool sendProtected(const UInt8 *destination, UInt8 typeHigh, UInt8 typeLow, UInt32 payload, UInt8 rate);
   bool sendEAPOL(const UInt8 *eapol, UInt32 bytes, bool protect);
   void takeData(UInt8 *frame, UInt32 length);
   void flushInput(void);
   UInt32 outputPacket(mbuf_t packet, void *param);
};

#endif
