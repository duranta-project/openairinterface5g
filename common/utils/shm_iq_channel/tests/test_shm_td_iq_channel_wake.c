/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// Server time and client wake-up: shm_td_iq_channel_advance, shm_td_iq_channel_notify, shm_td_iq_channel_wait.

#include <stdio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#include "assertions.h"
#include "shm_td_iq_channel.h"

typedef struct {
  ShmTDIQChannel *channel;
  uint64_t target;
  uint64_t timeout_uS;
  int ret;
  atomic_bool done;
} waiter_t;

static void *waiter(void *arg)
{
  waiter_t *w = arg;
  w->ret = shm_td_iq_channel_wait(w->channel, w->target, w->timeout_uS);
  atomic_store(&w->done, true);
  return NULL;
}

// Waits up to 1 s for the waiter to return.
static bool returns(waiter_t *w)
{
  for (int i = 0; i < 1000 && !atomic_load(&w->done); i++)
    usleep(1000);
  return atomic_load(&w->done);
}

int main(void)
{
  ShmTDIQChannel *channel = shm_td_iq_channel_create("shm_iq_channel_wake_test", 1, 1);

  shm_td_iq_channel_advance(channel, 100);
  shm_td_iq_channel_advance(channel, 50);
  AssertFatal(shm_td_iq_channel_get_current_sample(channel) == 100, "advance moved the time back\n");

  // A waiter returns after advance + notify, with no timeout.
  waiter_t w = {.channel = channel, .target = 200};
  pthread_t t;
  pthread_create(&t, NULL, waiter, &w);
  usleep(10000);
  AssertFatal(!atomic_load(&w.done), "wait returned before the time reached its target\n");
  shm_td_iq_channel_advance(channel, 200);
  shm_td_iq_channel_notify(channel);
  AssertFatal(returns(&w) && w.ret == 0, "waiter not woken by notify\n");
  pthread_join(t, NULL);

  // produce_until wakes by itself.
  w = (waiter_t){.channel = channel, .target = 300};
  pthread_create(&t, NULL, waiter, &w);
  usleep(10000);
  shm_td_iq_channel_produce_until(channel, 300);
  AssertFatal(returns(&w) && w.ret == 0, "waiter not woken by produce_until\n");
  pthread_join(t, NULL);

  // A timed wait returns 1 when the time does not reach the target.
  AssertFatal(shm_td_iq_channel_wait(channel, 400, 20000) == 1, "timed wait did not time out\n");

  // abort wakes a waiter.
  w = (waiter_t){.channel = channel, .target = 400};
  pthread_create(&t, NULL, waiter, &w);
  usleep(10000);
  shm_td_iq_channel_abort(channel);
  AssertFatal(returns(&w) && w.ret == 0, "waiter not woken by abort\n");
  pthread_join(t, NULL);

  shm_td_iq_channel_destroy(channel);
  printf("test_shm_td_iq_channel_wake: OK\n");
  return 0;
}
