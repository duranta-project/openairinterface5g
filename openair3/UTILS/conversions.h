/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef CONVERSIONS_H_
#define CONVERSIONS_H_

#include <arpa/inet.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "assertions.h"
#include "utils.h"

/* Write the low n octets of x into buf[] most-significant first (n in [1..8]) */
static inline void pack_be(uint64_t x, uint8_t *buf, size_t n)
{
  DevAssert(n >= 1 && n <= 8);
  for (size_t i = 0; i < n; i++)
    buf[i] = (x >> (8 * (n - 1 - i))) & 0xff;
}

/* Read the low n octets of buf[] most-significant first into a uint64_t (n in [1..8]) */
static inline uint64_t unpack_be(const uint8_t *buf, size_t n)
{
  DevAssert(n >= 1 && n <= 8);
  if (n == 4) {
    /* Load 4 BE octets via memcpy so unaligned buf is safe. */
    uint32_t x;
    memcpy(&x, buf, sizeof(x));
#if !defined(__BYTE_ORDER__) || !defined(__ORDER_LITTLE_ENDIAN__) || !defined(__ORDER_BIG_ENDIAN__)
#error "Compiler byte order definitions are required"
#elif __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return __builtin_bswap32(x);
#elif __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return x;
#endif
  }
  uint64_t x = 0;
  for (size_t i = 0; i < n; i++)
    x = (x << 8) | buf[i];
  return x;
}

/* Pack an integer into asn1c OCTET STRING fields as n big-endian octets (n in [1..8]). */
static inline void pack_octet_string(uint64_t x, uint8_t **buf, size_t *size, size_t n)
{
  DevAssert(buf != NULL && size != NULL);
  DevAssert(*buf == NULL);
  DevAssert(n >= 1 && n <= 8);
  *buf = calloc_or_fail(n, sizeof(uint8_t));
  pack_be(x, *buf, n);
  *size = n;
}

/* Unpack an asn1c OCTET STRING of exactly n big-endian octets (n in [1..8]). */
static inline uint64_t unpack_octet_string(const uint8_t *buf, size_t size, size_t n)
{
  DevAssert(buf != NULL);
  DevAssert(n >= 1 && n <= 8);
  DevCheck(size == n, size, n, 0);
  return unpack_be(buf, n);
}

/* Pack / unpack an asn1c OCTET STRING as n big-endian octets (n in [1..8]) */
#define PACK_OCTET_STRING(x, aSN, n) pack_octet_string((x), &(aSN)->buf, &(aSN)->size, (n))
#define UNPACK_OCTET_STRING(aSN, x, n)                       \
  do {                                                       \
    DevCheck((size_t)(n) <= sizeof(x), (n), sizeof(x), 0);   \
    (x) = unpack_octet_string((aSN)->buf, (aSN)->size, (n)); \
  } while (0)

/* Pack into asn1c BIT STRING (buf/size/bits_unused), MSB-aligned.
 * Allocates ceil(bits / 8) octets: low `bits` of x shifted to the MSB side.
 * bits_unused matches asn1c BIT STRING layout; bits in [1..63]. */
static inline void pack_bit_string(uint64_t x, uint8_t **buf, size_t *size, int *bits_unused, unsigned bits)
{
  DevAssert(buf != NULL && size != NULL && bits_unused != NULL);
  DevAssert(*buf == NULL);
  DevAssert(bits >= 1 && bits <= 63);
  const unsigned n = (bits + 7) / 8;
  const unsigned u = (8 - (bits & 7)) & 7;
  pack_octet_string((x & ((UINT64_C(1) << bits) - 1)) << u, buf, size, n);
  *bits_unused = u;
}

/* Unpack asn1c BIT STRING fields: BE octets, drop trailing unused bits. bits in [1..63]. */
static inline uint64_t unpack_bit_string(const uint8_t *buf, size_t size, int bits_unused, unsigned bits)
{
  DevAssert(buf != NULL);
  DevAssert(bits >= 1 && bits <= 63);
  const int expected_unused = (8 - (bits & 7)) & 7;
  DevCheck(size == (((bits) + 7) / 8), size, bits, 0);
  DevCheck(bits_unused == expected_unused, bits_unused, bits, 0);
  return unpack_be(buf, size) >> bits_unused;
}

/* Pack an integer into an asn1c BIT STRING as n full octets (bits_unused = 0).
 * n in [1..7]. Non-multiple-of-8 widths: PACK_BIT_STRING_BITS(..., bits). */
#define PACK_BIT_STRING(x, aSN, n) \
  pack_bit_string((x), &(aSN)->buf, &(aSN)->size, &(aSN)->bits_unused, 8u * (n))

/* Pack into an asn1c BIT STRING with an explicit bit width (bits in [1..63]). */
#define PACK_BIT_STRING_BITS(x, aSN, bits) \
  pack_bit_string((x), &(aSN)->buf, &(aSN)->size, &(aSN)->bits_unused, (bits))

/* Unpack an asn1c BIT STRING as n full octets (bits_unused = 0). n in [1..7]. */
#define UNPACK_BIT_STRING(aSN, x, n)                                     \
  do {                                                                   \
    DevCheck((size_t)(n) <= sizeof(x), (n), sizeof(x), 0);               \
    (x) = unpack_bit_string((aSN)->buf, (aSN)->size, (aSN)->bits_unused, \
                            8u * (n));                                   \
  } while (0)

/* Unpack an asn1c BIT STRING with an explicit bit width (bits in [1..63]). */
#define UNPACK_BIT_STRING_BITS(aSN, x, bits)                               \
  do {                                                                     \
    DevCheck((bits) <= 8u * sizeof(x), (bits), sizeof(x), 0);              \
    (x) = unpack_bit_string((aSN)->buf, (aSN)->size, (aSN)->bits_unused,   \
                            (bits));                                       \
  } while (0)

#define AS_KEY_STAR_TO_BIT_STRING(askeystar, bitstring)        \
  do {                                                         \
    (bitstring)->size = 32;                                    \
    (bitstring)->bits_unused = 0;                              \
    (bitstring)->buf = calloc_or_fail(32, sizeof(uint8_t));    \
    memcpy((bitstring)->buf, askeystar, 32 * sizeof(uint8_t)); \
  } while (0)

#define MCC_HUNDREDS(vALUE) \
    ((vALUE) / 100)
/* When MNC is only composed of 2 digits, set the hundreds unit to 0xf */
#define MNC_HUNDREDS(vALUE, mNCdIGITlENGTH) \
    ( mNCdIGITlENGTH == 2 ? 15 : (vALUE) / 100)
#define MCC_MNC_DECIMAL(vALUE) \
    (((vALUE) / 10) % 10)
#define MCC_MNC_DIGIT(vALUE) \
    ((vALUE) % 10)

#define MCC_MNC_TO_PLMNID(mCC, mNC, mNCdIGITlENGTH, oCTETsTRING)                           \
  do {                                                                                     \
    (oCTETsTRING)->buf = calloc_or_fail(3, sizeof(uint8_t));                               \
    (oCTETsTRING)->buf[0] = (MCC_MNC_DECIMAL(mCC) << 4) | MCC_HUNDREDS(mCC);               \
    (oCTETsTRING)->buf[1] = (MNC_HUNDREDS(mNC, mNCdIGITlENGTH) << 4) | MCC_MNC_DIGIT(mCC); \
    (oCTETsTRING)->buf[2] = (MCC_MNC_DIGIT(mNC) << 4) | MCC_MNC_DECIMAL(mNC);              \
    (oCTETsTRING)->size = 3;                                                               \
  } while (0)

#define PLMNID_TO_MCC_MNC(oCTETsTRING, mCC, mNC, mNCdIGITlENGTH)                  \
do {                                                                              \
    mCC = ((oCTETsTRING)->buf[0] & 0x0F) * 100 +                                  \
          ((oCTETsTRING)->buf[0] >> 4 & 0x0F) * 10 +                              \
          ((oCTETsTRING)->buf[1] & 0x0F);                                         \
    mNCdIGITlENGTH = ((oCTETsTRING)->buf[1] >> 4 & 0x0F) == 0xF ? 2 : 3;          \
    mNC = (mNCdIGITlENGTH == 2 ? 0 : ((oCTETsTRING)->buf[1] >> 4 & 0x0F) * 100) + \
          ((oCTETsTRING)->buf[2] & 0x0F) * 10 +                                   \
          ((oCTETsTRING)->buf[2] >> 4 & 0x0F);                                    \
} while (0)

#define MCC_MNC_TO_TBCD(mCC, mNC, mNCdIGITlENGTH, tBCDsTRING)        \
do {                                                                 \
    char _buf[3];                                                    \
     DevAssert((mNCdIGITlENGTH == 3) || (mNCdIGITlENGTH == 2));      \
    _buf[0] = (MCC_MNC_DECIMAL(mCC) << 4) | MCC_HUNDREDS(mCC);       \
    _buf[1] = (MNC_HUNDREDS(mNC,mNCdIGITlENGTH) << 4) | MCC_MNC_DIGIT(mCC);\
    _buf[2] = (MCC_MNC_DIGIT(mNC) << 4) | MCC_MNC_DECIMAL(mNC);      \
    OCTET_STRING_fromBuf(tBCDsTRING, _buf, 3);                       \
} while(0)

#define TBCD_TO_MCC_MNC(tBCDsTRING, mCC, mNC, mNCdIGITlENGTH)    \
do {                                                             \
    int mNC_hundred;                                             \
    DevAssert((tBCDsTRING)->size == 3);                          \
    mNC_hundred = (((tBCDsTRING)->buf[1] & 0xf0) >> 4);          \
    if (mNC_hundred == 0xf) {                                    \
        mNC_hundred = 0;                                         \
        mNCdIGITlENGTH = 2;                                      \
    } else {                                                     \
            mNCdIGITlENGTH = 3;                                  \
    }                                                            \
    mCC = (((((tBCDsTRING)->buf[0]) & 0xf0) >> 4) * 10) +        \
        ((((tBCDsTRING)->buf[0]) & 0x0f) * 100) +                \
        (((tBCDsTRING)->buf[1]) & 0x0f);                         \
    mNC = (mNC_hundred * 100) +                                  \
        ((((tBCDsTRING)->buf[2]) & 0xf0) >> 4) +                 \
        ((((tBCDsTRING)->buf[2]) & 0x0f) * 10);                  \
} while(0)

/* TS 38.473 / 38.414: IPv4 transportLayerAddress is a BIT STRING of 4 octets
 * in network byte order. mACRO is in_addr_t in that same layout.
 * Encode and decode copy the four memory octets to/from the BIT STRING. */
#define TRANSPORT_LAYER_ADDRESS_IPv4_TO_BIT_STRING(mACRO, bITsTRING) \
  do {                                                               \
    const in_addr_t _a = (mACRO);                                    \
    (bITsTRING)->buf = calloc_or_fail(4, sizeof(uint8_t));           \
    memcpy((bITsTRING)->buf, &_a, 4);                                \
    (bITsTRING)->size = 4;                                           \
    (bITsTRING)->bits_unused = 0;                                    \
  } while (0)

#define BIT_STRING_TO_TRANSPORT_LAYER_ADDRESS_IPv4(bITsTRING, mACRO)         \
  do {                                                                       \
    DevCheck((bITsTRING)->size == 4, (bITsTRING)->size, 4, 0);               \
    DevCheck((bITsTRING)->bits_unused == 0, (bITsTRING)->bits_unused, 0, 0); \
    DevCheck((bITsTRING)->buf != NULL, 0, 0, 0);                             \
    in_addr_t _a;                                                            \
    memcpy(&_a, (bITsTRING)->buf, 4);                                        \
    (mACRO) = _a;                                                            \
  } while (0)

/* TS 38.473 v15.1.1 section 9.3.1.12:
 * NR CELL ID
 */
#define NR_CELL_ID_TO_BIT_STRING(mACRO, bITsTRING) PACK_BIT_STRING_BITS((mACRO), bITsTRING, 36)

#define BIT_STRING_TO_NR_CELL_IDENTITY(bITsTRING, oUT) \
  do {                                                 \
    UNPACK_BIT_STRING_BITS(bITsTRING, oUT, 36);        \
  } while (0)

/* TS 36.413 v10.9.0 section 9.2.1.37:
 * Macro eNB ID:
 * Equal to the 20 leftmost bits of the Cell
 * Identity IE contained in the E-UTRAN CGI
 * IE (see subclause 9.2.1.38) of each cell
 * served by the eNB.
 */
#define MACRO_ENB_ID_TO_BIT_STRING(mACRO, bITsTRING) PACK_BIT_STRING_BITS((mACRO), bITsTRING, 20)
#define MACRO_GNB_ID_TO_BIT_STRING(mACRO, bITsTRING) PACK_BIT_STRING_BITS((mACRO), bITsTRING, 28)

#define MACRO_BIT_STRING_TO_GNB_ID(bITsTRING, oUT) \
  do {                                            \
    UNPACK_BIT_STRING_BITS(bITsTRING, oUT, 28);   \
  } while (0)

/* TS 36.413 v10.9.0 section 9.2.1.38:
 * E-UTRAN CGI/Cell Identity
 * The leftmost bits of the Cell
 * Identity correspond to the eNB
 * ID (defined in subclause 9.2.1.37).
 */
#define MACRO_ENB_ID_TO_CELL_IDENTITY(mACRO, cELL_iD, bITsTRING)    \
  do {                                                              \
    (bITsTRING)->buf = calloc_or_fail(4, sizeof(uint8_t));          \
    (bITsTRING)->buf[0] = ((mACRO) >> 12);                          \
    (bITsTRING)->buf[1] = (mACRO) >> 4;                             \
    (bITsTRING)->buf[2] = (((mACRO)&0x0f) << 4) | ((cELL_iD) >> 4); \
    (bITsTRING)->buf[3] = ((cELL_iD)&0x0f) << 4;                    \
    (bITsTRING)->size = 4;                                          \
    (bITsTRING)->bits_unused = 4;                                   \
  } while (0)

#define MACRO_GNB_ID_TO_CELL_IDENTITY(mACRO, cELL_iD, bITsTRING)    \
  do {                                                              \
    (bITsTRING)->buf = calloc_or_fail(5, sizeof(uint8_t));          \
    (bITsTRING)->buf[0] = ((mACRO) >> 20);                          \
    (bITsTRING)->buf[1] = (mACRO) >> 12;                            \
    (bITsTRING)->buf[2] = (mACRO) >> 4;                             \
    (bITsTRING)->buf[3] = (((mACRO)&0x0f) << 4) | ((cELL_iD) >> 4); \
    (bITsTRING)->buf[4] = ((cELL_iD)&0x0f) << 4;                    \
    (bITsTRING)->size = 5;                                          \
    (bITsTRING)->bits_unused = 4;                                   \
  } while (0)

#endif /* CONVERSIONS_H_ */
