// SPDX-License-Identifier: MIT

#ifndef _OPENBCM43_TEST_BYTE_ORDER_H
#define _OPENBCM43_TEST_BYTE_ORDER_H

#include <stdint.h>

static inline uint64_t readBytes(const volatile void *base, uintptr_t offset, unsigned bytes, bool big)
{
   const volatile uint8_t *at = (const volatile uint8_t *)base + offset;
   uint64_t value = 0;

   for (unsigned i = 0; i < bytes; i++)
      value |= (uint64_t)at[i] << (8 * (big ? bytes - 1 - i : i));
   return value;
}

static inline void writeBytes(volatile void *base, uintptr_t offset, unsigned bytes, bool big, uint64_t value)
{
   volatile uint8_t *at = (volatile uint8_t *)base + offset;

   for (unsigned i = 0; i < bytes; i++)
      at[i] = value >> (8 * (big ? bytes - 1 - i : i));
}

#define OSReadLittleInt16(base, offset) ((uint16_t)readBytes(base, offset, 2, false))
#define OSReadLittleInt32(base, offset) ((uint32_t)readBytes(base, offset, 4, false))
#define OSReadBigInt16(base, offset) ((uint16_t)readBytes(base, offset, 2, true))
#define OSReadBigInt32(base, offset) ((uint32_t)readBytes(base, offset, 4, true))
#define OSReadBigInt64(base, offset) readBytes(base, offset, 8, true)
#define OSWriteLittleInt16(base, offset, value) writeBytes(base, offset, 2, false, value)
#define OSWriteLittleInt32(base, offset, value) writeBytes(base, offset, 4, false, value)
#define OSWriteBigInt16(base, offset, value) writeBytes(base, offset, 2, true, value)
#define OSWriteBigInt32(base, offset, value) writeBytes(base, offset, 4, true, value)
#define OSWriteBigInt64(base, offset, value) writeBytes(base, offset, 8, true, value)

#endif
