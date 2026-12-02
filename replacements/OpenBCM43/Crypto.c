/* SPDX-License-Identifier: MIT */

#include "Crypto.h"

enum {
   kSHA1Block = 64
};

static CryptoByte sSBox[256];
static CryptoByte sInverse[256];
static CryptoWord sTable[256];
static int sReady;

static void zero(void *data, CryptoWord bytes)
{
   CryptoByte *p = (CryptoByte *)data;

   while (bytes--)
      *p++ = 0;
}

static void copy(void *to, const void *from, CryptoWord bytes)
{
   CryptoByte *t = (CryptoByte *)to;
   const CryptoByte *f = (const CryptoByte *)from;

   while (bytes--)
      *t++ = *f++;
}

static CryptoWord load(const CryptoByte *p)
{
   return ((CryptoWord)p[0] << 24) | ((CryptoWord)p[1] << 16) | ((CryptoWord)p[2] << 8) | p[3];
}

static void store(CryptoByte *p, CryptoWord w)
{
   p[0] = w >> 24;
   p[1] = w >> 16;
   p[2] = w >> 8;
   p[3] = w;
}

static CryptoByte multiply(CryptoByte a, CryptoByte b)
{
   CryptoByte r = 0;

   while (b) {
      if (b & 1)
         r ^= a;
      a = (a << 1) ^ ((a & 0x80) ? 0x1B : 0);
      b >>= 1;
   }
   return r;
}

void cryptoInit(void)
{
   CryptoWord i;
   CryptoByte p = 1, q = 1;

   if (sReady)
      return;
   do {
      p = p ^ (p << 1) ^ ((p & 0x80) ? 0x1B : 0);
      q ^= q << 1;
      q ^= q << 2;
      q ^= q << 4;
      if (q & 0x80)
         q ^= 0x09;
      sSBox[p] = q ^ (CryptoByte)((q << 1) | (q >> 7)) ^ (CryptoByte)((q << 2) | (q >> 6)) ^
         (CryptoByte)((q << 3) | (q >> 5)) ^ (CryptoByte)((q << 4) | (q >> 4)) ^ 0x63;
   } while (p != 1);
   sSBox[0] = 0x63;
   for (i = 0; i < 256; i++)
      sInverse[sSBox[i]] = i;
   for (i = 0; i < 256; i++) {
      CryptoByte s = sSBox[i];
      CryptoByte d = multiply(s, 2);
      sTable[i] = ((CryptoWord)d << 24) | ((CryptoWord)s << 16) | ((CryptoWord)s << 8) | (CryptoByte)(d ^ s);
   }
   sReady = 1;
}

static CryptoWord rotate(CryptoWord w, CryptoWord bits)
{
   return (w >> bits) | (w << (32 - bits));
}

void cryptoAESKey(CryptoAES *aes, const CryptoByte key[kAESBytes])
{
   CryptoWord i, t;
   CryptoByte rcon = 1;

   cryptoInit();
   for (i = 0; i < 4; i++)
      aes->round[i] = load(key + 4 * i);
   for (i = 4; i < 44; i++) {
      t = aes->round[i - 1];
      if (i % 4 == 0) {
         t = (t << 8) | (t >> 24);
         t = ((CryptoWord)sSBox[t >> 24] << 24) | ((CryptoWord)sSBox[(t >> 16) & 0xFF] << 16) |
            ((CryptoWord)sSBox[(t >> 8) & 0xFF] << 8) | sSBox[t & 0xFF];
         t ^= (CryptoWord)rcon << 24;
         rcon = multiply(rcon, 2);
      }
      aes->round[i] = aes->round[i - 4] ^ t;
   }
}

void cryptoAESEncrypt(const CryptoAES *aes, const CryptoByte in[kAESBytes], CryptoByte out[kAESBytes])
{
   CryptoWord a, b, c, d, w, x, y, z, round;

   a = load(in) ^ aes->round[0];
   b = load(in + 4) ^ aes->round[1];
   c = load(in + 8) ^ aes->round[2];
   d = load(in + 12) ^ aes->round[3];
   for (round = 1; round < 10; round++) {
      const CryptoWord *k = aes->round + 4 * round;
      w = sTable[a >> 24] ^ rotate(sTable[(b >> 16) & 0xFF], 8) ^ rotate(sTable[(c >> 8) & 0xFF], 16) ^ rotate(sTable[d & 0xFF], 24) ^ k[0];
      x = sTable[b >> 24] ^ rotate(sTable[(c >> 16) & 0xFF], 8) ^ rotate(sTable[(d >> 8) & 0xFF], 16) ^ rotate(sTable[a & 0xFF], 24) ^ k[1];
      y = sTable[c >> 24] ^ rotate(sTable[(d >> 16) & 0xFF], 8) ^ rotate(sTable[(a >> 8) & 0xFF], 16) ^ rotate(sTable[b & 0xFF], 24) ^ k[2];
      z = sTable[d >> 24] ^ rotate(sTable[(a >> 16) & 0xFF], 8) ^ rotate(sTable[(b >> 8) & 0xFF], 16) ^ rotate(sTable[c & 0xFF], 24) ^ k[3];
      a = w;
      b = x;
      c = y;
      d = z;
   }
   w = ((CryptoWord)sSBox[a >> 24] << 24) | ((CryptoWord)sSBox[(b >> 16) & 0xFF] << 16) | ((CryptoWord)sSBox[(c >> 8) & 0xFF] << 8) | sSBox[d & 0xFF];
   x = ((CryptoWord)sSBox[b >> 24] << 24) | ((CryptoWord)sSBox[(c >> 16) & 0xFF] << 16) | ((CryptoWord)sSBox[(d >> 8) & 0xFF] << 8) | sSBox[a & 0xFF];
   y = ((CryptoWord)sSBox[c >> 24] << 24) | ((CryptoWord)sSBox[(d >> 16) & 0xFF] << 16) | ((CryptoWord)sSBox[(a >> 8) & 0xFF] << 8) | sSBox[b & 0xFF];
   z = ((CryptoWord)sSBox[d >> 24] << 24) | ((CryptoWord)sSBox[(a >> 16) & 0xFF] << 16) | ((CryptoWord)sSBox[(b >> 8) & 0xFF] << 8) | sSBox[c & 0xFF];
   store(out, w ^ aes->round[40]);
   store(out + 4, x ^ aes->round[41]);
   store(out + 8, y ^ aes->round[42]);
   store(out + 12, z ^ aes->round[43]);
}

void cryptoAESDecrypt(const CryptoAES *aes, const CryptoByte in[kAESBytes], CryptoByte out[kAESBytes])
{
   CryptoByte state[16], next[16];
   CryptoWord round, i, column;

   for (i = 0; i < 4; i++)
      store(state + 4 * i, load(in + 4 * i) ^ aes->round[40 + i]);
   for (round = 10; round-- > 0;) {
      for (column = 0; column < 4; column++)
         for (i = 0; i < 4; i++)
            next[((column + i) % 4) * 4 + i] = sInverse[state[column * 4 + i]];
      for (column = 0; column < 4; column++) {
         CryptoWord w = load(next + 4 * column) ^ aes->round[4 * round + column];
         store(next + 4 * column, w);
      }
      if (round > 0) {
         for (column = 0; column < 4; column++) {
            CryptoByte *n = next + 4 * column;
            CryptoByte a = n[0], b = n[1], c = n[2], d = n[3];
            n[0] = multiply(a, 14) ^ multiply(b, 11) ^ multiply(c, 13) ^ multiply(d, 9);
            n[1] = multiply(a, 9) ^ multiply(b, 14) ^ multiply(c, 11) ^ multiply(d, 13);
            n[2] = multiply(a, 13) ^ multiply(b, 9) ^ multiply(c, 14) ^ multiply(d, 11);
            n[3] = multiply(a, 11) ^ multiply(b, 13) ^ multiply(c, 9) ^ multiply(d, 14);
         }
      }
      copy(state, next, 16);
   }
   copy(out, state, 16);
}

int cryptoUnwrap(const CryptoByte kek[kAESBytes], const CryptoByte *in, CryptoWord bytes, CryptoByte *out)
{
   CryptoAES aes;
   CryptoByte a[8], block[16], plain[16];
   CryptoWord n = bytes / 8 - 1, i, k, bad = 0;
   int j;

   if (bytes < 24 || bytes % 8)
      return 0;
   cryptoAESKey(&aes, kek);
   copy(a, in, 8);
   copy(out, in + 8, n * 8);
   for (j = 5; j >= 0; j--) {
      for (i = n; i >= 1; i--) {
         CryptoWord t = n * j + i;
         copy(block, a, 8);
         for (k = 0; k < 4; k++)
            block[7 - k] ^= t >> (8 * k);
         copy(block + 8, out + (i - 1) * 8, 8);
         cryptoAESDecrypt(&aes, block, plain);
         copy(a, plain, 8);
         copy(out + (i - 1) * 8, plain + 8, 8);
      }
   }
   for (i = 0; i < 8; i++)
      bad |= a[i] ^ 0xA6;
   zero(&aes, sizeof(aes));
   zero(plain, sizeof(plain));
   return bad == 0;
}

static void sha1Block(CryptoSHA1 *sha, const CryptoByte *data)
{
   CryptoWord w[80], a, b, c, d, e, t, i;

   for (i = 0; i < 16; i++)
      w[i] = load(data + 4 * i);
   for (i = 16; i < 80; i++) {
      t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
      w[i] = (t << 1) | (t >> 31);
   }
   a = sha->state[0];
   b = sha->state[1];
   c = sha->state[2];
   d = sha->state[3];
   e = sha->state[4];
   for (i = 0; i < 80; i++) {
      t = ((a << 5) | (a >> 27)) + e + w[i];
      if (i < 20)
         t += ((b & c) | (~b & d)) + 0x5A827999;
      else if (i < 40)
         t += (b ^ c ^ d) + 0x6ED9EBA1;
      else if (i < 60)
         t += ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC;
      else
         t += (b ^ c ^ d) + 0xCA62C1D6;
      e = d;
      d = c;
      c = (b << 30) | (b >> 2);
      b = a;
      a = t;
   }
   sha->state[0] += a;
   sha->state[1] += b;
   sha->state[2] += c;
   sha->state[3] += d;
   sha->state[4] += e;
}

void cryptoSHA1Start(CryptoSHA1 *sha)
{
   sha->state[0] = 0x67452301;
   sha->state[1] = 0xEFCDAB89;
   sha->state[2] = 0x98BADCFE;
   sha->state[3] = 0x10325476;
   sha->state[4] = 0xC3D2E1F0;
   sha->bytes = 0;
}

void cryptoSHA1Add(CryptoSHA1 *sha, const void *data, CryptoWord bytes)
{
   const CryptoByte *p = (const CryptoByte *)data;
   CryptoWord used = sha->bytes % kSHA1Block;

   sha->bytes += bytes;
   while (bytes--) {
      sha->block[used++] = *p++;
      if (used == kSHA1Block) {
         sha1Block(sha, sha->block);
         used = 0;
      }
   }
}

void cryptoSHA1End(CryptoSHA1 *sha, CryptoByte digest[kSHA1Bytes])
{
   CryptoLong bits = sha->bytes * 8;
   CryptoByte pad = 0x80, nothing = 0, length[8];
   CryptoWord i;

   for (i = 0; i < 8; i++)
      length[i] = bits >> (56 - 8 * i);
   cryptoSHA1Add(sha, &pad, 1);
   while (sha->bytes % kSHA1Block != 56)
      cryptoSHA1Add(sha, &nothing, 1);
   cryptoSHA1Add(sha, length, 8);
   for (i = 0; i < 5; i++)
      store(digest + 4 * i, sha->state[i]);
   zero(sha, sizeof(*sha));
}

static void hmacStart(CryptoSHA1 *inner, CryptoSHA1 *outer, const CryptoByte *key, CryptoWord keyBytes)
{
   CryptoByte pad[kSHA1Block], digest[kSHA1Bytes];
   CryptoWord i;

   if (keyBytes > kSHA1Block) {
      cryptoSHA1Start(inner);
      cryptoSHA1Add(inner, key, keyBytes);
      cryptoSHA1End(inner, digest);
      key = digest;
      keyBytes = kSHA1Bytes;
   }
   zero(pad, sizeof(pad));
   copy(pad, key, keyBytes);
   for (i = 0; i < kSHA1Block; i++)
      pad[i] ^= 0x36;
   cryptoSHA1Start(inner);
   cryptoSHA1Add(inner, pad, kSHA1Block);
   for (i = 0; i < kSHA1Block; i++)
      pad[i] ^= 0x36 ^ 0x5C;
   cryptoSHA1Start(outer);
   cryptoSHA1Add(outer, pad, kSHA1Block);
   zero(pad, sizeof(pad));
   zero(digest, sizeof(digest));
}

static void hmacEnd(CryptoSHA1 *inner, CryptoSHA1 *outer, CryptoByte digest[kSHA1Bytes])
{
   CryptoByte middle[kSHA1Bytes];

   cryptoSHA1End(inner, middle);
   cryptoSHA1Add(outer, middle, kSHA1Bytes);
   cryptoSHA1End(outer, digest);
   zero(middle, sizeof(middle));
}

void cryptoHMAC(const CryptoByte *key, CryptoWord keyBytes, const CryptoByte *data, CryptoWord bytes, CryptoByte digest[kSHA1Bytes])
{
   CryptoSHA1 inner, outer;

   hmacStart(&inner, &outer, key, keyBytes);
   cryptoSHA1Add(&inner, data, bytes);
   hmacEnd(&inner, &outer, digest);
}

void cryptoPRF(const CryptoByte *key, CryptoWord keyBytes, const char *label, const CryptoByte *data, CryptoWord bytes, CryptoByte *out, CryptoWord outBytes)
{
   CryptoByte digest[kSHA1Bytes], counter = 0, separator = 0;
   CryptoWord labelBytes = 0, take;

   while (label[labelBytes])
      labelBytes++;
   while (outBytes) {
      CryptoSHA1 inner, outer;
      hmacStart(&inner, &outer, key, keyBytes);
      cryptoSHA1Add(&inner, label, labelBytes);
      cryptoSHA1Add(&inner, &separator, 1);
      cryptoSHA1Add(&inner, data, bytes);
      cryptoSHA1Add(&inner, &counter, 1);
      hmacEnd(&inner, &outer, digest);
      take = outBytes < kSHA1Bytes ? outBytes : kSHA1Bytes;
      copy(out, digest, take);
      out += take;
      outBytes -= take;
      counter++;
   }
   zero(digest, sizeof(digest));
}

void cryptoPBKDF2(const CryptoByte *passphrase, CryptoWord passphraseBytes, const CryptoByte *salt, CryptoWord saltBytes, CryptoWord rounds, CryptoByte *out, CryptoWord outBytes)
{
   CryptoByte u[kSHA1Bytes], sum[kSHA1Bytes], number[4];
   CryptoWord block = 0, i, round, take;

   while (outBytes) {
      CryptoSHA1 inner, outer;
      store(number, ++block);
      hmacStart(&inner, &outer, passphrase, passphraseBytes);
      cryptoSHA1Add(&inner, salt, saltBytes);
      cryptoSHA1Add(&inner, number, 4);
      hmacEnd(&inner, &outer, u);
      copy(sum, u, kSHA1Bytes);
      for (round = 1; round < rounds; round++) {
         cryptoHMAC(passphrase, passphraseBytes, u, kSHA1Bytes, u);
         for (i = 0; i < kSHA1Bytes; i++)
            sum[i] ^= u[i];
      }
      take = outBytes < kSHA1Bytes ? outBytes : kSHA1Bytes;
      copy(out, sum, take);
      out += take;
      outBytes -= take;
   }
   zero(u, sizeof(u));
   zero(sum, sizeof(sum));
}

static void ccmStart(const CryptoAES *aes, const CryptoByte *nonce, const CryptoByte *aad, CryptoWord aadBytes, CryptoWord bytes, CryptoByte x[16])
{
   CryptoByte block[16];
   CryptoWord i, used = 0;

   block[0] = (aadBytes ? 0x40 : 0) | (((kCCMMICBytes - 2) / 2) << 3) | 1;
   copy(block + 1, nonce, kCCMNonceBytes);
   block[14] = bytes >> 8;
   block[15] = bytes;
   cryptoAESEncrypt(aes, block, x);
   if (!aadBytes)
      return;
   x[0] ^= aadBytes >> 8;
   x[1] ^= aadBytes;
   used = 2;
   for (i = 0; i < aadBytes; i++) {
      x[used++] ^= aad[i];
      if (used == 16) {
         cryptoAESEncrypt(aes, x, x);
         used = 0;
      }
   }
   if (used)
      cryptoAESEncrypt(aes, x, x);
}

static void ccmCounter(const CryptoAES *aes, const CryptoByte *nonce, CryptoWord counter, CryptoByte stream[16])
{
   CryptoByte block[16];

   block[0] = 1;
   copy(block + 1, nonce, kCCMNonceBytes);
   block[14] = counter >> 8;
   block[15] = counter;
   cryptoAESEncrypt(aes, block, stream);
}

void cryptoCCMEncrypt(const CryptoAES *aes, const CryptoByte nonce[kCCMNonceBytes], const CryptoByte *aad, CryptoWord aadBytes, CryptoByte *data, CryptoWord bytes, CryptoByte mic[kCCMMICBytes])
{
   CryptoByte x[16], stream[16];
   CryptoWord counter = 0, i, n;

   ccmStart(aes, nonce, aad, aadBytes, bytes, x);
   ccmCounter(aes, nonce, 0, stream);
   for (i = 0; i < kCCMMICBytes; i++)
      mic[i] = stream[i];
   while (bytes) {
      n = bytes < 16 ? bytes : 16;
      for (i = 0; i < n; i++)
         x[i] ^= data[i];
      cryptoAESEncrypt(aes, x, x);
      ccmCounter(aes, nonce, ++counter, stream);
      for (i = 0; i < n; i++)
         data[i] ^= stream[i];
      data += n;
      bytes -= n;
   }
   for (i = 0; i < kCCMMICBytes; i++)
      mic[i] ^= x[i];
}

int cryptoCCMDecrypt(const CryptoAES *aes, const CryptoByte nonce[kCCMNonceBytes], const CryptoByte *aad, CryptoWord aadBytes, CryptoByte *data, CryptoWord bytes, const CryptoByte mic[kCCMMICBytes])
{
   CryptoByte x[16], stream[16], bad = 0;
   CryptoWord counter = 0, i, n;

   ccmStart(aes, nonce, aad, aadBytes, bytes, x);
   while (bytes) {
      n = bytes < 16 ? bytes : 16;
      ccmCounter(aes, nonce, ++counter, stream);
      for (i = 0; i < n; i++) {
         data[i] ^= stream[i];
         x[i] ^= data[i];
      }
      cryptoAESEncrypt(aes, x, x);
      data += n;
      bytes -= n;
   }
   ccmCounter(aes, nonce, 0, stream);
   for (i = 0; i < kCCMMICBytes; i++)
      bad |= x[i] ^ stream[i] ^ mic[i];
   return bad == 0;
}

static int compare(const CryptoByte *a, const CryptoByte *b, CryptoWord bytes)
{
   CryptoWord i;

   for (i = 0; i < bytes; i++) {
      if (a[i] != b[i])
         return a[i] < b[i] ? -1 : 1;
   }
   return 0;
}

void cryptoPTK(const CryptoByte pmk[32], const CryptoByte aa[6], const CryptoByte spa[6], const CryptoByte aNonce[32], const CryptoByte sNonce[32], CryptoByte ptk[48])
{
   CryptoByte data[76];
   int addresses = compare(aa, spa, 6), nonces = compare(aNonce, sNonce, 32);

   copy(data, addresses < 0 ? aa : spa, 6);
   copy(data + 6, addresses < 0 ? spa : aa, 6);
   copy(data + 12, nonces < 0 ? aNonce : sNonce, 32);
   copy(data + 44, nonces < 0 ? sNonce : aNonce, 32);
   cryptoPRF(pmk, 32, "Pairwise key expansion", data, sizeof(data), ptk, 48);
   zero(data, sizeof(data));
}

void cryptoEAPOLMIC(const CryptoByte kck[16], const CryptoByte *frame, CryptoWord bytes, CryptoByte mic[16])
{
   CryptoByte digest[kSHA1Bytes];

   cryptoHMAC(kck, 16, frame, bytes, digest);
   copy(mic, digest, 16);
   zero(digest, sizeof(digest));
}

CryptoWord cryptoCCMPAAD(const CryptoByte *header, CryptoWord headerBytes, CryptoByte *aad, CryptoByte *nonce, CryptoLong packetNumber)
{
   CryptoWord bytes = 22, i;
   int qos = headerBytes == 26 || headerBytes == 32, address4 = headerBytes >= 30;

   aad[0] = header[0] & 0x8F;
   aad[1] = (header[1] & 0xC7) | 0x40;
   copy(aad + 2, header + 4, 18);
   aad[20] = header[22] & 0x0F;
   aad[21] = 0;
   if (address4) {
      copy(aad + bytes, header + 24, 6);
      bytes += 6;
   }
   if (qos) {
      aad[bytes++] = header[headerBytes - 2] & 0x0F;
      aad[bytes++] = 0;
   }
   nonce[0] = qos ? header[headerBytes - 2] & 0x0F : 0;
   copy(nonce + 1, header + 10, 6);
   for (i = 0; i < 6; i++)
      nonce[7 + i] = packetNumber >> (40 - 8 * i);
   return bytes;
}
