// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_SUPPLICANT_H
#define _OPENBCM43_SUPPLICANT_H

enum {
   kEAPOLKeyBytes = 95,
   kEAPOLHeaderBytes = 4,
   kEAPOLTypeKey = 3,
   kEAPOLDescriptor = 2,
   kKeyInfoVersionMask = 0x0007,
   kKeyInfoVersion = 2,
   kKeyInfoPairwise = 0x0008,
   kKeyInfoInstall = 0x0040,
   kKeyInfoAck = 0x0080,
   kKeyInfoMIC = 0x0100,
   kKeyInfoSecure = 0x0200,
   kKeyInfoError = 0x0400,
   kKeyInfoEncrypted = 0x1000,
   kKeyInfoOffset = 1,
   kKeyLengthOffset = 3,
   kKeyReplayOffset = 5,
   kKeyNonceOffset = 13,
   kKeyRSCOffset = 61,
   kKeyMICOffset = 77,
   kKeyDataLengthOffset = 93,
   kKeyDataOffset = 95,
   kMaxKeyData = 256,
   kGTKBytes = 16
};

#endif
