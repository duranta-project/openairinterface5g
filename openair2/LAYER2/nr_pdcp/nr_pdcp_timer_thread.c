/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE
#include "nr_pdcp_timer_thread.h"

#include <stdlib.h>
#include <pthread.h>
#include <stdint.h>

#include "LOG/log.h"
#include "common/utils/utils.h"
#include "common/utils/assertions.h"

static pthread_mutex_t   timer_thread_mutex   = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t    timer_thread_cond    = PTHREAD_COND_INITIALIZER;
static volatile uint64_t timer_thread_curtime = 0;

static void *nr_pdcp_timer_thread(void *_nr_pdcp_ue_manager)
{
  pthread_setname_np(pthread_self(),"pdcp_timer");
  nr_pdcp_ue_manager_t *nr_pdcp_ue_manager = (nr_pdcp_ue_manager_t *)_nr_pdcp_ue_manager;
  nr_pdcp_ue_t         **ues = NULL;
  int                  cap = 0;
  int                  ue_count;
  int                  i;
  int                  j;
  uint64_t             curtime = 0;

  while (1) {
    if (pthread_mutex_lock(&timer_thread_mutex) != 0) abort();
    while (curtime == timer_thread_curtime)
      if (pthread_cond_wait(&timer_thread_cond, &timer_thread_mutex) != 0) abort();
    curtime = timer_thread_curtime;
    if (pthread_mutex_unlock(&timer_thread_mutex) != 0) abort();

    ue_count = nr_pdcp_manager_hold_ues(nr_pdcp_ue_manager, &ues, &cap);
    for (i = 0; i < ue_count; i++) {
      nr_pdcp_ue_t *ue = ues[i];
      if (pthread_mutex_lock(&ue->lock))
        abort();
      for (j = 0; j < sizeofArray(ue->srb); j++)
        if (ue->srb[j] != NULL)
          ue->srb[j]->set_time(ue->srb[j], curtime);
      for (j = 0; j < sizeofArray(ue->drb); j++)
        if (ue->drb[j] != NULL)
          ue->drb[j]->set_time(ue->drb[j], curtime);
      nr_pdcp_manager_put_ue(nr_pdcp_ue_manager, ue);
    }
  }

  return NULL;
}

void nr_pdcp_init_timer_thread(nr_pdcp_ue_manager_t *nr_pdcp_ue_manager)
{
  pthread_t t;

  if (pthread_create(&t, NULL, nr_pdcp_timer_thread, nr_pdcp_ue_manager) != 0) {
    LOG_E(PDCP, "%s:%d:%s: fatal\n", __FILE__, __LINE__, __FUNCTION__);
    exit(1);
  }
}

void nr_pdcp_ms_tick(void)
{
  if (pthread_mutex_lock(&timer_thread_mutex)) abort();
  timer_thread_curtime++;
  if (pthread_cond_broadcast(&timer_thread_cond)) abort();
  if (pthread_mutex_unlock(&timer_thread_mutex)) abort();
}

uint64_t nr_pdcp_current_time(void)
{
  return timer_thread_curtime;
}
