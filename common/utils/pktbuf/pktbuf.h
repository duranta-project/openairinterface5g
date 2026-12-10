/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Packet buffers for the L2 user plane.
 *
 * A pkt_t is a header plus a fixed block of storage from one pool class. The
 * packet is the window [data, data + len) inside the storage, with headroom in
 * front for headers and tailroom behind for trailers.
 *
 * A pkt_t has exactly one owner. Handing the pointer to another layer hands
 * over ownership; the receiver passes it on or calls pkt_free(). Only the owner
 * touches 'next'. pkt_free() may be called from any thread.
 *
 * A piece is a pkt_t whose window lies inside another packet's window, made by
 * pkt_cut(). It holds a reference on that packet's storage, which goes back to
 * the pool when the packet and all its pieces are freed. Pieces of one packet
 * do not overlap, so each piece is writable by its owner. A piece has no
 * headroom and no tailroom. */

#ifndef PKTBUF_H
#define PKTBUF_H

#include <stdbool.h>
#include <stdint.h>
#include "common/utils/assertions.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PKTBUF_HEADROOM 64 /* default headroom: covers SDAP + PDCP + RLC + MAC headers */
#define PKTBUF_TAILROOM 32 /* tailroom every pkt_alloc() leaves: covers MAC-I */
#define PKTBUF_MAX_CLASSES 8

typedef struct pktbuf_pool_s pktbuf_pool_t;
typedef struct pkt_s pkt_t;

struct pkt_s {
  uint8_t *data; /* first byte of the window */
  uint32_t len; /* bytes in the window */
  uint8_t *buf; /* first byte of the storage */
  uint32_t size; /* bytes of storage */
  uint8_t cls; /* pool class the storage came from */
  pktbuf_pool_t *pool;
  pkt_t *next; /* free for the owner to queue the packet */
  pkt_t *parent; /* the packet a piece points into, NULL otherwise */
  uint32_t refs; /* the packet itself plus its pieces alive, accessed with __atomic builtins */
};

/* pools */
typedef struct {
  uint32_t size; /* storage bytes per packet, headroom included; 0: piece headers */
  uint32_t count; /* packets preallocated; 0 leaves the class out */
} pktbuf_class_cfg_t;

/* classes in ascending size order; a first class of size 0 holds the headers
 * pkt_cut() takes, a pool without one cannot cut */
pktbuf_pool_t *pktbuf_pool_create(const char *name, const pktbuf_class_cfg_t *classes, int n_classes);
/* every packet must be back and no other thread may use the pool any more */
void pktbuf_pool_destroy(pktbuf_pool_t *pool);

/* take and release */

/* a packet from the smallest class holding headroom + len + PKTBUF_TAILROOM,
 * with a window of len bytes after headroom bytes. NULL if no class is large
 * enough, or if that class is empty (counted as exhausted). */
pkt_t *pkt_alloc(pktbuf_pool_t *pool, uint32_t headroom, uint32_t len);
/* any thread; NULL is a no-op */
void pkt_free(pkt_t *p);

/* a packet over bytes the caller owns, valid for one call: whoever receives it
 * and keeps it past that call takes it with pkt_keep(). pkt_free() of a
 * borrowed packet frees nothing. */
static inline pkt_t pkt_borrow(void *data, uint32_t len)
{
  pkt_t p = {0};
  p.data = p.buf = (uint8_t *)data;
  p.len = p.size = len;
  p.refs = 1;
  return p;
}

static inline bool pkt_is_borrowed(const pkt_t *p)
{
  return p->pool == NULL;
}

/* p itself if it is owned, else a copy of it from pool (NULL if the pool is
 * empty). Call before keeping a packet that may be borrowed. */
pkt_t *pkt_keep(pktbuf_pool_t *pool, pkt_t *p);

/* a piece holding len bytes at offset off of p's window, sharing p's storage;
 * p may itself be a piece. The caller keeps owning p and must not move p's
 * window over the piece or cut overlapping pieces. NULL if the range is
 * outside the window or the pool has no piece header left (counted as
 * exhausted in the size 0 class). */
pkt_t *pkt_cut(pkt_t *p, uint32_t off, uint32_t len);

/* accessors */
static inline uint8_t *pkt_data(const pkt_t *p)
{
  return p->data;
}

static inline uint32_t pkt_len(const pkt_t *p)
{
  return p->len;
}

static inline uint32_t pkt_headroom(const pkt_t *p)
{
  return p->data - p->buf;
}

static inline uint32_t pkt_tailroom(const pkt_t *p)
{
  return p->buf + p->size - (p->data + p->len);
}

/* window; moving it out of the storage is a bug in the caller */

/* the window grows n bytes to the front; returns the new data */
static inline uint8_t *pkt_push_head(pkt_t *p, uint32_t n)
{
  DevAssert(n <= pkt_headroom(p));
  p->data -= n;
  p->len += n;
  return p->data;
}

/* drops n bytes from the front; returns the new data */
static inline uint8_t *pkt_pull_head(pkt_t *p, uint32_t n)
{
  DevAssert(n <= p->len);
  p->data += n;
  p->len -= n;
  return p->data;
}

/* the window grows n bytes at the back; returns the first of them */
static inline uint8_t *pkt_push_tail(pkt_t *p, uint32_t n)
{
  DevAssert(n <= pkt_tailroom(p));
  uint8_t *tail = p->data + p->len;
  p->len += n;
  return tail;
}

/* drops n bytes from the back */
static inline void pkt_trim_tail(pkt_t *p, uint32_t n)
{
  DevAssert(n <= p->len);
  p->len -= n;
}

/* the one sanctioned payload copy: a new packet holding len bytes of src */
pkt_t *pkt_copy_in(pktbuf_pool_t *pool, uint32_t headroom, const void *src, uint32_t len);

/* statistics, summed over the shared ring and all thread caches */
typedef struct {
  uint32_t size; /* storage bytes per packet */
  uint32_t count; /* packets in the class */
  uint64_t alloc;
  uint64_t free;
  uint64_t exhausted; /* pkt_alloc() refused, class empty */
  uint64_t in_use; /* alloc - free */
  uint64_t in_use_max; /* most packets out of the shared ring at once, thread caches included */
} pktbuf_stats_t;

/* true if a class has less than count >> reserve_shift of its packets free in
 * the shared ring (thread caches are not counted); cheap, for backpressure */
bool pktbuf_pool_low(const pktbuf_pool_t *pool, int reserve_shift);

/* number of classes created; classes with count 0 are not */
int pktbuf_pool_classes(const pktbuf_pool_t *pool);
/* stats of class cls, 0 <= cls < pktbuf_pool_classes() */
void pktbuf_pool_stats(const pktbuf_pool_t *pool, int cls, pktbuf_stats_t *out);

/* payload copies made by this thread through the helpers above; zero unless
 * the library is built with PKTBUF_COPY_COUNT */
typedef struct {
  uint64_t calls;
  uint64_t bytes;
} pktbuf_copies_t;

pktbuf_copies_t pktbuf_copies(void);

#ifdef __cplusplus
}
#endif

#endif /* PKTBUF_H */
