/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* linked with -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free */

#include <stddef.h>
#include "l2_alloc.h"

void *__real_malloc(size_t size);
void *__real_calloc(size_t n, size_t size);
void *__real_realloc(void *p, size_t size);
void __real_free(void *p);

/* per thread: other threads (loggers, gtest) cannot disturb a measurement */
static __thread uint64_t allocs;

void l2_alloc_reset(void)
{
  allocs = 0;
}

uint64_t l2_alloc_count(void)
{
  return allocs;
}

void *__wrap_malloc(size_t size)
{
  allocs++;
  return __real_malloc(size);
}

void *__wrap_calloc(size_t n, size_t size)
{
  allocs++;
  return __real_calloc(n, size);
}

void *__wrap_realloc(void *p, size_t size)
{
  allocs++;
  return __real_realloc(p, size);
}

void __wrap_free(void *p)
{
  __real_free(p);
}
