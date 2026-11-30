/* SPDX-License-Identifier: MIT */

#ifndef _OPENBCM43_CRYPTO_H
#define _OPENBCM43_CRYPTO_H

#ifdef KERNEL
#include <libkern/OSTypes.h>
typedef UInt8 CryptoByte;
typedef UInt32 CryptoWord;
typedef UInt64 CryptoLong;
#else
#include <stdint.h>
typedef uint8_t CryptoByte;
typedef uint32_t CryptoWord;
typedef uint64_t CryptoLong;
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum {
   kSHA1Bytes = 20,
   kAESBytes = 16,
   kCCMMICBytes = 8,
   kCCMNonceBytes = 13,
   kCCMPHeaderBytes = 8
};

typedef struct {
   CryptoWord round[44];
} CryptoAES;

typedef struct {
   CryptoWord state[5];
   CryptoLong bytes;
   CryptoByte block[64];
} CryptoSHA1;

void cryptoInit(void);
void cryptoSHA1Start(CryptoSHA1 *sha);
void cryptoSHA1Add(CryptoSHA1 *sha, const void *data, CryptoWord bytes);
void cryptoSHA1End(CryptoSHA1 *sha, CryptoByte digest[kSHA1Bytes]);
void cryptoHMAC(const CryptoByte *key, CryptoWord keyBytes, const CryptoByte *data, CryptoWord bytes, CryptoByte digest[kSHA1Bytes]);
void cryptoPRF(const CryptoByte *key, CryptoWord keyBytes, const char *label, const CryptoByte *data, CryptoWord bytes, CryptoByte *out, CryptoWord outBytes);
void cryptoPBKDF2(const CryptoByte *passphrase, CryptoWord passphraseBytes, const CryptoByte *salt, CryptoWord saltBytes, CryptoWord rounds, CryptoByte *out, CryptoWord outBytes);

void cryptoAESKey(CryptoAES *aes, const CryptoByte key[kAESBytes]);
void cryptoAESEncrypt(const CryptoAES *aes, const CryptoByte in[kAESBytes], CryptoByte out[kAESBytes]);
void cryptoAESDecrypt(const CryptoAES *aes, const CryptoByte in[kAESBytes], CryptoByte out[kAESBytes]);
int cryptoUnwrap(const CryptoByte kek[kAESBytes], const CryptoByte *in, CryptoWord bytes, CryptoByte *out);

void cryptoCCMEncrypt(const CryptoAES *aes, const CryptoByte nonce[kCCMNonceBytes], const CryptoByte *aad, CryptoWord aadBytes, CryptoByte *data, CryptoWord bytes, CryptoByte mic[kCCMMICBytes]);
int cryptoCCMDecrypt(const CryptoAES *aes, const CryptoByte nonce[kCCMNonceBytes], const CryptoByte *aad, CryptoWord aadBytes, CryptoByte *data, CryptoWord bytes, const CryptoByte mic[kCCMMICBytes]);

void cryptoPTK(const CryptoByte pmk[32], const CryptoByte aa[6], const CryptoByte spa[6], const CryptoByte aNonce[32], const CryptoByte sNonce[32], CryptoByte ptk[48]);
void cryptoEAPOLMIC(const CryptoByte kck[16], const CryptoByte *frame, CryptoWord bytes, CryptoByte mic[16]);
CryptoWord cryptoCCMPAAD(const CryptoByte *header, CryptoWord headerBytes, CryptoByte *aad, CryptoByte *nonce, CryptoLong packetNumber);

#ifdef __cplusplus
}
#endif

#endif
