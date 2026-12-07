/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* counts heap allocations of the calling thread; link with
 * -Wl,--wrap=malloc,--wrap=calloc,--wrap=free */

#include <stddef.h>
#include <stdint.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t n, size_t size);
void __real_free(void *p);

static __thread uint64_t t_allocs;

uint64_t heap_allocs(void)
{
  return t_allocs;
}

void *__wrap_malloc(size_t size)
{
  t_allocs++;
  return __real_malloc(size);
}

void *__wrap_calloc(size_t n, size_t size)
{
  t_allocs++;
  return __real_calloc(n, size);
}

void __wrap_free(void *p)
{
  __real_free(p);
}
