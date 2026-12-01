/* SPDX-License-Identifier: MIT */

#include <stdio.h>
#include <string.h>
#include "../Crypto.h"
#include "CCMVectors.h"

static int sFailures, sChecks;

static void check(const char *name, const void *got, const void *expected, unsigned bytes)
{
   sChecks++;
   if (memcmp(got, expected, bytes)) {
      sFailures++;
      printf("FAIL %s\n", name);
   }
}

static void expect(const char *name, int condition)
{
   sChecks++;
   if (!condition) {
      sFailures++;
      printf("FAIL %s\n", name);
   }
}

static void testAES(void)
{
   // Given
   const CryptoByte key[17] = "\x00\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f";
   const CryptoByte plain[17] = "\x00\x11\x22\x33\x44\x55\x66\x77\x88\x99\xaa\xbb\xcc\xdd\xee\xff";
   const CryptoByte cipher[17] = "\x69\xc4\xe0\xd8\x6a\x7b\x04\x30\xd8\xcd\xb7\x80\x70\xb4\xc5\x5a";
   CryptoAES aes;
   CryptoByte out[16];

   // When
   cryptoAESKey(&aes, key);
   cryptoAESEncrypt(&aes, plain, out);

   // Then
   check("FIPS-197 C.1 encryption", out, cipher, 16);
   cryptoAESDecrypt(&aes, cipher, out);
   check("FIPS-197 C.1 decryption", out, plain, 16);
}

static void testUnwrap(void)
{
   // Given
   const CryptoByte kek[17] = "\x00\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f";
   CryptoByte wrapped[25] = "\x1f\xa6\x8b\x0a\x81\x12\xb4\x47\xae\xf3\x4b\xd8\xfb\x5a\x7b\x82\x9d\x3e\x86\x23\x71\xd2\xcf\xe5";
   const CryptoByte data[17] = "\x00\x11\x22\x33\x44\x55\x66\x77\x88\x99\xaa\xbb\xcc\xdd\xee\xff";
   CryptoByte out[16];

   // When
   int good = cryptoUnwrap(kek, wrapped, 24, out);

   // Then
   expect("RFC 3394 4.1 integrity", good);
   check("RFC 3394 4.1", out, data, 16);
   wrapped[9] ^= 1;
   expect("RFC 3394 altered data refused", !cryptoUnwrap(kek, wrapped, 24, out));
   expect("RFC 3394 short data refused", !cryptoUnwrap(kek, wrapped, 16, out));
}

static void testSHA1(void)
{
   // Given
   static const struct { const char *text; int repeat; const char *digest; } cases[] = {
      { "abc", 1, "\xa9\x99\x3e\x36\x47\x06\x81\x6a\xba\x3e\x25\x71\x78\x50\xc2\x6c\x9c\xd0\xd8\x9d" },
      { "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 1, "\x84\x98\x3e\x44\x1c\x3b\xd2\x6e\xba\xae\x4a\xa1\xf9\x51\x29\xe5\xe5\x46\x70\xf1" },
      { "a", 1000000, "\x34\xaa\x97\x3c\xd4\xc4\xda\xa4\xf6\x1e\xeb\x2b\xdb\xad\x27\x31\x65\x34\x01\x6f" },
      { "0123456701234567012345670123456701234567012345670123456701234567", 10, "\xde\xa3\x56\xa2\xcd\xdd\x90\xc7\xa7\xec\xed\xc5\xeb\xb5\x63\x93\x4f\x46\x04\x52" }
   };
   CryptoByte digest[20];
   unsigned i;
   int n;

   for (i = 0; i < 4; i++) {
      CryptoSHA1 sha;

      // When
      cryptoSHA1Start(&sha);
      for (n = 0; n < cases[i].repeat; n++)
         cryptoSHA1Add(&sha, cases[i].text, strlen(cases[i].text));
      cryptoSHA1End(&sha, digest);

      // Then
      check("RFC 3174", digest, cases[i].digest, 20);
   }
}

static void testHMAC(void)
{
   // Given
   CryptoByte key[80], data[128], digest[20];
   static const char *longKey = "Test Using Larger Than Block-Size Key - Hash Key First";
   static const char *longData = "Test Using Larger Than Block-Size Key and Larger Than One Block-Size Data";
   unsigned i;

   // When
   memset(key, 0x0b, 20);
   cryptoHMAC(key, 20, (const CryptoByte *)"Hi There", 8, digest);

   // Then
   check("RFC 2202 1", digest, "\xb6\x17\x31\x86\x55\x05\x72\x64\xe2\x8b\xc0\xb6\xfb\x37\x8c\x8e\xf1\x46\xbe\x00", 20);
   cryptoHMAC((const CryptoByte *)"Jefe", 4, (const CryptoByte *)"what do ya want for nothing?", 28, digest);
   check("RFC 2202 2", digest, "\xef\xfc\xdf\x6a\xe5\xeb\x2f\xa2\xd2\x74\x16\xd5\xf1\x84\xdf\x9c\x25\x9a\x7c\x79", 20);
   memset(key, 0xaa, 20);
   memset(data, 0xdd, 50);
   cryptoHMAC(key, 20, data, 50, digest);
   check("RFC 2202 3", digest, "\x12\x5d\x73\x42\xb9\xac\x11\xcd\x91\xa3\x9a\xf4\x8a\xa1\x7b\x4f\x63\xf1\x75\xd3", 20);
   for (i = 0; i < 25; i++)
      key[i] = i + 1;
   memset(data, 0xcd, 50);
   cryptoHMAC(key, 25, data, 50, digest);
   check("RFC 2202 4", digest, "\x4c\x90\x07\xf4\x02\x62\x50\xc6\xbc\x84\x14\xf9\xbf\x50\xc8\x6c\x2d\x72\x35\xda", 20);
   memset(key, 0xaa, 80);
   cryptoHMAC(key, 80, (const CryptoByte *)longKey, 54, digest);
   check("RFC 2202 6", digest, "\xaa\x4a\xe5\xe1\x52\x72\xd0\x0e\x95\x70\x56\x37\xce\x8a\x3b\x55\xed\x40\x21\x12", 20);
   cryptoHMAC(key, 80, (const CryptoByte *)longData, 73, digest);
   check("RFC 2202 7", digest, "\xe8\xe9\x9d\x0f\x45\x23\x7d\x78\x6d\x6b\xba\xa7\x96\x5c\x78\x08\xbb\xff\x1a\x91", 20);
}

static void testPBKDF2(void)
{
   // Given
   CryptoByte key[32];

   // When
   cryptoPBKDF2((const CryptoByte *)"password", 8, (const CryptoByte *)"salt", 4, 1, key, 20);

   // Then
   check("RFC 6070 1", key, "\x0c\x60\xc8\x0f\x96\x1f\x0e\x71\xf3\xa9\xb5\x24\xaf\x60\x12\x06\x2f\xe0\x37\xa6", 20);
   cryptoPBKDF2((const CryptoByte *)"password", 8, (const CryptoByte *)"salt", 4, 2, key, 20);
   check("RFC 6070 2", key, "\xea\x6c\x01\x4d\xc7\x2d\x6f\x8c\xcd\x1e\xd9\x2a\xce\x1d\x41\xf0\xd8\xde\x89\x57", 20);
   cryptoPBKDF2((const CryptoByte *)"password", 8, (const CryptoByte *)"salt", 4, 4096, key, 20);
   check("RFC 6070 3", key, "\x4b\x00\x79\x01\xb7\x65\x48\x9a\xbe\xad\x49\xd9\x26\xf7\x21\xd0\x65\xa4\x29\xc1", 20);
   cryptoPBKDF2((const CryptoByte *)"passwordPASSWORDpassword", 24, (const CryptoByte *)"saltSALTsaltSALTsaltSALTsaltSALTsalt", 36, 4096, key, 25);
   check("RFC 6070 5", key, "\x3d\x2e\xec\x4f\xe4\x1c\x84\x9b\x80\xc8\xd8\x36\x62\xc0\xe4\x4a\x8b\x29\x1a\x96\x4c\xf2\xf0\x70\x38", 25);
   cryptoPBKDF2((const CryptoByte *)"pass\0word", 9, (const CryptoByte *)"sa\0lt", 5, 4096, key, 16);
   check("RFC 6070 6", key, "\x56\xfa\x6a\xa7\x55\x48\x09\x9d\xcc\x37\xd7\xf0\x34\x25\xe0\xc3", 16);
   cryptoPBKDF2((const CryptoByte *)"password", 8, (const CryptoByte *)"IEEE", 4, 4096, key, 32);
   check("IEEE 802.11 PSK 1", key, "\xf4\x2c\x6f\xc5\x2d\xf0\xeb\xef\x9e\xbb\x4b\x90\xb3\x8a\x5f\x90\x2e\x83\xfe\x1b\x13\x5a\x70\xe2\x3a\xed\x76\x2e\x97\x10\xa1\x2e", 32);
   cryptoPBKDF2((const CryptoByte *)"ThisIsAPassword", 15, (const CryptoByte *)"ThisIsASSID", 11, 4096, key, 32);
   check("IEEE 802.11 PSK 2", key, "\x0d\xc0\xd6\xeb\x90\x55\x5e\xd6\x41\x97\x56\xb9\xa1\x5e\xc3\xe3\x20\x9b\x63\xdf\x70\x7d\xd5\x08\xd1\x45\x81\xf8\x98\x27\x21\xaf", 32);
}

static void testPRF(void)
{
   // Given
   CryptoByte key[20], out[64];
   memset(key, 0x0b, 20);

   // When
   cryptoPRF(key, 20, "prefix", (const CryptoByte *)"Hi There", 8, out, 64);

   // Then
   check("IEEE 802.11 PRF-512", out, "\xbc\xd4\xc6\x50\xb3\x0b\x96\x84\x95\x18\x29\xe0\xd7\x5f\x9d\x54\xb8\x62\x17\x5e\xd9\xf0\x06\x06\xe1\x7d\x8d\xa3\x54\x02\xff\xee\x75\xdf\x78\xc3\xd3\x1e\x0f\x88\x9f\x01\x21\x20\xc0\x86\x2b\xeb\x67\x75\x3e\x74\x39\xae\x24\x2e\xdb\x83\x73\x69\x83\x56\xcf\x5a", 64);
}

static void testHandshakeKeys(void)
{
   static const CryptoByte aa[6] = { 0x02, 0x03, 0x04, 0x05, 0x06, 0xA7 }, spa[6] = { 0x0A, 0x1B, 0x2C, 0x3D, 0x4E, 0x5F };
   static const CryptoByte expected[48] = { 0xA6, 0x7D, 0x5F, 0xD7, 0xD5, 0xF4, 0x32, 0x4D, 0x99, 0x17, 0xC8, 0xCD, 0x27, 0xD3, 0xD3, 0x1E,
      0xAC, 0xFB, 0x02, 0xE7, 0x62, 0x04, 0x7F, 0xA4, 0xF2, 0xB9, 0x75, 0x93, 0x83, 0x1F, 0x15, 0x6D,
      0x1B, 0x24, 0xAC, 0x99, 0x04, 0x0C, 0x45, 0x97, 0xB4, 0xCF, 0x31, 0x19, 0x68, 0x9D, 0x40, 0xC7 };
   static const CryptoByte expectedMIC[16] = { 0x6C, 0xC7, 0x81, 0x43, 0xDC, 0xBD, 0x91, 0xB9, 0x6B, 0xB3, 0x18, 0x33, 0xE1, 0x9D, 0x08, 0x8E };
   CryptoByte pmk[32], aNonce[32], sNonce[32], frame[121], out[48];
   int i;

   // Given
   for (i = 0; i < 32; i++) {
      pmk[i] = 0x40 + i;
      aNonce[i] = 7 * i + 3;
      sNonce[i] = 11 * i + 200;
   }
   for (i = 0; i < 121; i++)
      frame[i] = 5 * i + 1;
   for (i = 0; i < 4; i++) {
      // When
      cryptoPTK(pmk, i & 1 ? spa : aa, i & 1 ? aa : spa, i & 2 ? sNonce : aNonce, i & 2 ? aNonce : sNonce, out);
      // Then
      check("pairwise keys, computed with Python's hmac", out, expected, 48);
   }
   // When
   cryptoEAPOLMIC(expected, frame, sizeof(frame), out);
   // Then
   check("key frame MIC, computed with Python's hmac", out, expectedMIC, 16);
}

static void testCCM(void)
{
   unsigned i;

   for (i = 0; i < sizeof(ccm) / sizeof(ccm[0]); i++) {
      // Given
      CryptoAES aes;
      CryptoByte data[64], mic[8];
      unsigned bytes = ccm[i].bytes - ccm[i].header;
      cryptoAESKey(&aes, (const CryptoByte *)ccm[i].key);
      memcpy(data, ccm[i].in + ccm[i].header, bytes);

      // When
      cryptoCCMEncrypt(&aes, (const CryptoByte *)ccm[i].nonce, (const CryptoByte *)ccm[i].in, ccm[i].header, data, bytes, mic);

      // Then
      check("RFC 3610 ciphertext", data, ccm[i].out + ccm[i].header, bytes);
      check("RFC 3610 MIC", mic, ccm[i].out + ccm[i].bytes, 8);
      expect("RFC 3610 decryption", cryptoCCMDecrypt(&aes, (const CryptoByte *)ccm[i].nonce, (const CryptoByte *)ccm[i].in, ccm[i].header, data, bytes, mic));
      check("RFC 3610 plaintext", data, ccm[i].in + ccm[i].header, bytes);
      memcpy(data, ccm[i].out + ccm[i].header, bytes);
      mic[0] ^= 1;
      expect("RFC 3610 altered MIC refused", !cryptoCCMDecrypt(&aes, (const CryptoByte *)ccm[i].nonce, (const CryptoByte *)ccm[i].in, ccm[i].header, data, bytes, mic));
   }
}

static void testCCMP(void)
{
   // Given
   const CryptoByte key[17] = "\xc9\x7c\x1f\x67\xce\x37\x11\x85\x51\x4a\x8a\x19\xf2\xbd\xd5\x2f";
   const CryptoByte header[25] = "\x08\x48\xc3\x2c\x0f\xd2\xe1\x28\xa5\x7c\x50\x30\xf1\x84\x44\x08\xab\xae\xa5\xb8\xfc\xba\x80\x33";
   const CryptoByte plain[21] = "\xf8\xba\x1a\x55\xd0\x2f\x85\xae\x96\x7b\xb6\x2f\xb6\xcd\xa8\xeb\x7e\x78\xa0\x50";
   CryptoAES aes;
   CryptoByte aad[32], nonce[13], data[20], mic[8];
   CryptoWord bytes;

   // When
   cryptoAESKey(&aes, key);
   memcpy(data, plain, 20);
   bytes = cryptoCCMPAAD(header, 24, aad, nonce, 0xB5039776E70CULL);
   cryptoCCMEncrypt(&aes, nonce, aad, bytes, data, 20, mic);

   // Then
   check("IEEE 802.11 CCMP ciphertext", data, "\xf3\xd0\xa2\xfe\x9a\x3d\xbf\x23\x42\xa6\x43\xe4\x32\x46\xe8\x0c\x3c\x04\xd0\x19", 20);
   check("IEEE 802.11 CCMP MIC", mic, "\x78\x45\xce\x0b\x16\xf9\x76\x23", 8);
}

static void testAAD(void)
{
   // Given
   CryptoByte header[26], aad[32], nonce[13];
   unsigned i;
   for (i = 0; i < 26; i++)
      header[i] = i + 1;
   header[0] = 0xF8;
   header[1] = 0xFA;
   header[22] = 0x5A;
   header[24] = 0x37;

   // When
   CryptoWord bytes = cryptoCCMPAAD(header, 26, aad, nonce, 0x060504030201ULL);

   // Then
   expect("AAD length with QoS", bytes == 24);
   expect("AAD subtype mask", aad[0] == 0x88);
   expect("AAD flags mask", aad[1] == 0xC2);
   expect("AAD sequence mask", aad[20] == 0x0A && aad[21] == 0);
   expect("AAD QoS mask", aad[22] == 0x07 && aad[23] == 0);
   expect("nonce priority", nonce[0] == 0x07);
   expect("nonce packet number", nonce[7] == 6 && nonce[12] == 1);
}

static void printHex(const char *name, const CryptoByte *data, unsigned bytes)
{
   printf("%s ", name);
   while (bytes--)
      printf("%02x", *data++);
   printf("\n");
}

int main(int argc, char **argv)
{
   if (argc == 2 && !strcmp(argv[1], "samples")) {
      unsigned n, i;
      for (n = 0; n < 40; n++) {
         CryptoByte pmk[32], aa[6], spa[6], an[32], sn[32], ptk[48], header[26], aad[32], nonce[13], data[300], mic[8], eapol[16];
         CryptoAES aes;
         CryptoWord bytes = n * 7 + 1, size = n % 3 == 2 ? 26 : 24;
         for (i = 0; i < 32; i++) {
            pmk[i] = n * 5 + i * 3;
            an[i] = n * 11 + i * 7;
            sn[i] = n * 13 + i * 5 + 1;
         }
         for (i = 0; i < 6; i++) {
            aa[i] = n + i * 17;
            spa[i] = n * 3 + i * 29;
         }
         for (i = 0; i < 26; i++)
            header[i] = n * 7 + i * 31;
         header[0] = size == 26 ? 0x88 : 0x08;
         for (i = 0; i < bytes; i++)
            data[i] = n * 17 + i * 9;
         cryptoPTK(pmk, aa, spa, an, sn, ptk);
         cryptoAESKey(&aes, ptk + 32);
         CryptoWord aadBytes = cryptoCCMPAAD(header, size, aad, nonce, 0x010203040500ULL + n);
         cryptoCCMEncrypt(&aes, nonce, aad, aadBytes, data, bytes, mic);
         cryptoEAPOLMIC(ptk, pmk, 32, eapol);
         printf("%u %u %u ", n, (unsigned)bytes, (unsigned)size);
         printHex("ptk", ptk, 48);
         printHex("data", data, bytes);
         printHex("mic", mic, 8);
         printHex("eapol", eapol, 16);
      }
      return 0;
   }
   testAES();
   testUnwrap();
   testSHA1();
   testHMAC();
   testPBKDF2();
   testPRF();
   testHandshakeKeys();
   testCCM();
   testCCMP();
   testAAD();
   printf("%d checks, %d failures\n", sChecks, sFailures);
   return sFailures != 0;
}
