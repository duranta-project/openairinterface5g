/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_l2_pool.h"
#include <pthread.h>
#include "common/utils/utils.h"

#define JUMBO_SIZE (PKTBUF_HEADROOM + NR_L2_MAX_PDU_SIZE + PKTBUF_TAILROOM)

/* the MTU class holds a 1500 B IP packet with every L2 header */
static const pktbuf_class_cfg_t drb_classes[] = {
    {0, 32768}, /* piece headers */
    {320, 8192},
    {1664, 16384},
    {JUMBO_SIZE, 512},
};

static const pktbuf_class_cfg_t srb_classes[] = {
    {320, 256},
    {1664, 256},
    {JUMBO_SIZE, 64},
};

static pktbuf_pool_t *pools[2];
static pthread_once_t once = PTHREAD_ONCE_INIT;

static void create(void)
{
  pools[0] = pktbuf_pool_create("nr_l2_drb", drb_classes, sizeofArray(drb_classes));
  pools[1] = pktbuf_pool_create("nr_l2_srb", srb_classes, sizeofArray(srb_classes));
}

pktbuf_pool_t *nr_l2_pool(bool srb)
{
  pthread_once(&once, create);
  return pools[srb];
}
