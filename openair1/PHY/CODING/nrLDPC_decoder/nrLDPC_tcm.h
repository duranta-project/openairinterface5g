/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \file nrLDPC_tcm.h
 * \brief Banked-TCM arena for the NR LDPC decoder working set (SpacemiT K3 A100).
 *
 * The K3 exposes its 3 MiB of on-chip tightly-coupled memory as a single
 * mmap-able character device (see the driver banner
 *
 *   tcm 0.tcm: direct mmap phys 0x0 size 0x300000 block_size 0x60000 \
 *              block_num 8 via /dev/tcm
 *
 * i.e. 8 blocks ("banks") of 384 KiB).  Each A100 core pair has two banks at
 * near-bank latency: (cpu8,cpu9)->banks{0,1}, (cpu10,cpu11)->{2,3}, ... so a
 * decoder instance pinned to cpu 8+i should place its working set in bank i.
 *
 * This header hands out one 128-byte aligned slab per thread, sized to the
 * caller's need and confined to a single bank.  The allocation is sticky per
 * thread, so the LDPC decode loop pays nothing after the first call.
 *
 * Fallback: if /dev/tcm is missing (or OAI_LDPC_TCM=0) an aligned heap slab is
 * returned instead, and the reason is printed once.  Callers must not care.
 */

#ifndef __NR_LDPC_TCM__H__
#define __NR_LDPC_TCM__H__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* sched_getcpu() */
#endif

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#if defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#if defined(__riscv)
#include <sched.h>
#define NR_LDPC_TCM_HAVE_DEV 1
#endif
#endif

#define NR_LDPC_TCM_TOTAL_SIZE (3u * 1024u * 1024u)
#define NR_LDPC_TCM_BLOCK_SIZE (384u * 1024u)
#define NR_LDPC_TCM_NUM_BLOCKS 8
#define NR_LDPC_TCM_ALIGN 128u

/* one bit per block: which banks are already owned by a decoder instance */
static unsigned long nrLDPC_tcm_used_mask = 0;
static int8_t *nrLDPC_tcm_dev_base = NULL;
static int nrLDPC_tcm_state = 0; /* 0 = untried, 1 = ok, -1 = unavailable */

static inline int nrLDPC_tcm_cpu_id(void)
{
#if defined(__linux__) && defined(__riscv)
  /* We need the CPU *this thread* is running on, to pick the near TCM bank.
   * sched_getcpu()/CPU_* macros need _GNU_SOURCE, which the including TU may
   * already have frozen, so read field 39 ("processor") of the stat file.
   * MUST be /proc/thread-self: /proc/self resolves to the thread-group leader
   * in a multi-threaded process, so the DU's pool workers used to read the
   * main thread's CPU (X100) and silently fell back to the heap.
   * Called once per thread, so the fopen is irrelevant. */
  FILE *f = fopen("/proc/thread-self/stat", "r");
  if (f) {
    char buf[1024];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char *p = strrchr(buf, ')');
    if (p) {
      int field = 3; /* after ')' the next field is #3 (state) */
      char *q = p + 1;
      while (*q) {
        while (*q == ' ')
          q++;
        if (!*q)
          break;
        if (field == 39) {
          int c = atoi(q);
          return c < 0 ? 0 : c;
        }
        while (*q && *q != ' ')
          q++;
        field++;
      }
    }
  }
  return 0;
#else
  return 0;
#endif
}

/*! \brief mmap /dev/tcm once per process.  Returns NULL when unavailable. */
static inline int8_t *nrLDPC_tcm_base(void)
{
  if (nrLDPC_tcm_state == 1)
    return nrLDPC_tcm_dev_base;
  if (nrLDPC_tcm_state == -1)
    return NULL;
  nrLDPC_tcm_state = -1;
  /* [k3-simplify] Banked TCM is available to every decoder thread; there is no
   * switch.  nrLDPC_tcm_slab() below refuses it on the X100 cores (cpu < 8) and falls
   * back to the aligned heap when the thread's bank pair is already taken, so a thread
   * only ever lands in TCM when it runs on an A100 core.  This is the old
   * OAI_LDPC_TCM=1 behaviour, which was the default.  It must NOT depend on
   * OAI_FEC_A100 any more: the decode pool is configured by k3_tuning.fec_a100 in the
   * configuration file, so that environment variable is normally empty. */
#if defined(NR_LDPC_TCM_HAVE_DEV)
  {
    int fd = open("/dev/tcm", O_RDWR);
    if (fd < 0)
      return NULL;
    void *p = mmap(NULL, NR_LDPC_TCM_TOTAL_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED || p == NULL)
      return NULL;
    nrLDPC_tcm_dev_base = (int8_t *)p;
    nrLDPC_tcm_state = 1;
    return nrLDPC_tcm_dev_base;
  }
#else
  return NULL;
#endif
}

/*!
 * \brief Return a per-thread 128-byte aligned slab of at least \p need bytes.
 * \param need Required size in bytes (up to 2 banks, i.e. 768 KiB).
 * \param tag  Short label used in the one-shot diagnostic print.
 *
 * One A100 core pair owns two adjacent banks, so a 525 KiB flooding working set
 * (4 x 316 x 384 B + 2 x 68 x 384 B) still fits, and lands in the *pair's* two
 * banks because the run is pinned to cpu 8+i.
 */
static inline int8_t *nrLDPC_tcm_slab(size_t need, const char *tag)
{
  static __thread int8_t *tl_slab = NULL;
  static __thread size_t tl_size = 0;

  need = (need + NR_LDPC_TCM_ALIGN - 1) & ~(size_t)(NR_LDPC_TCM_ALIGN - 1);

  /* [tcm-oneshot] Reserve the core pair's two banks on the FIRST call and never
   * grow again.  The layered arena size follows Z (361 KB at Z=208/224, 422 KB
   * at Z=288, 482 KB at Z=384), so a `tl_size >= need` test alone re-allocated a
   * bigger slab every time the scheduler raised Z - the old slab was never
   * returned and nrLDPC_tcm_used_mask only grows, which exhausted the 8 banks
   * inside one run (11 allocations + 6 heap fallbacks in 15 s) and pushed later
   * threads onto far banks (52x slower).  A 2-bank reservation always leaves 2
   * banks per core pair for that pair's single worker. */
  if (need < 2 * NR_LDPC_TCM_BLOCK_SIZE)
    need = 2 * NR_LDPC_TCM_BLOCK_SIZE;

  if (tl_slab && tl_size >= need)
    return tl_slab;

  const int nblk = (int)((need + NR_LDPC_TCM_BLOCK_SIZE - 1) / NR_LDPC_TCM_BLOCK_SIZE);

  int8_t *base = nrLDPC_tcm_base();
  const int cpu_now = nrLDPC_tcm_cpu_id();
  /* TCM is only usable from the A100 cluster (cpu >= 8).  Measured on this
   * board: an X100 core pays ~112 us for the same 384-byte vector copy that
   * costs 24 ns on A100 (far-bank A100 access is "only" 52x slower).  Refuse
   * TCM elsewhere so the caller silently gets the aligned heap. */
  if (base && cpu_now >= 8 && nblk >= 1 && nblk <= 2) {
    int pref = (cpu_now - 8) % NR_LDPC_TCM_NUM_BLOCKS;
    if (nblk == 2)
      pref &= ~1;
    for (int k = 0; k < NR_LDPC_TCM_NUM_BLOCKS; k++) {
      const int b = (pref + k) % NR_LDPC_TCM_NUM_BLOCKS;
      unsigned long bits = 0;
      for (int q = 0; q < nblk; q++)
        bits |= 1ul << ((b + q) % NR_LDPC_TCM_NUM_BLOCKS);
      if ((b % 2) && nblk == 2)
        continue; /* a 2-bank slab must start on an even bank */
      if (nrLDPC_tcm_used_mask & bits)
        continue;
      nrLDPC_tcm_used_mask |= bits;
      tl_slab = base + (size_t)b * NR_LDPC_TCM_BLOCK_SIZE;
      tl_size = (size_t)nblk * NR_LDPC_TCM_BLOCK_SIZE;
        fprintf(stderr,
                "[ldpc-tcm] cpu%d %s: bank%d..%d @%p (%zu B requested)\n",
                cpu_now,
                tag,
                b,
                b + nblk - 1,
                (void *)tl_slab,
                need);
      return tl_slab;
    }
  }

  /* heap fallback, still 128-byte aligned (A100 pays 2x-6x on unaligned
   * 128-byte vector loads, so alignment matters even off TCM) */
  tl_slab = (int8_t *)aligned_alloc(NR_LDPC_TCM_ALIGN, need);
  tl_size = need;
    fprintf(stderr,
            "[ldpc-tcm] heap fallback %s: %zu B @%p (%s)\n",
            tag,
            need,
            (void *)tl_slab,
            base ? "slab larger than two banks" : "no /dev/tcm");
  return tl_slab;
}

#endif /* __NR_LDPC_TCM__H__ */
