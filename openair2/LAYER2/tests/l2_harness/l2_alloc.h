/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_ALLOC_H
#define L2_ALLOC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Number of malloc/calloc/realloc calls made by the calling thread since its
 * last l2_alloc_reset(). Only calls from objects linked into an executable set
 * up with l2_add_alloc_counting() are seen (not from shared libraries, so not
 * libstdc++ operator new). */
void l2_alloc_reset(void);
uint64_t l2_alloc_count(void);

#ifdef __cplusplus
}
#endif

#endif
