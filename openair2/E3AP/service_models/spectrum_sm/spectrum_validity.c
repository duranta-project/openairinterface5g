/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**
 * @file spectrum_validity.c
 * @brief The validity thread of the Spectrum SM. See spectrum_validity.h.
 */

#include "spectrum_validity.h"

#include <pthread.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "../../e3_log.h"

static struct {
  pthread_mutex_t lock;
  pthread_cond_t wake;
  bool wake_initialized;
  pthread_t thread;
  bool running;
  /* CLOCK_MONOTONIC nanoseconds; 0 = no deadline. */
  uint64_t deadline_ns[SPECTRUM_VALIDITY_COUNT];
  spectrum_validity_expired_fn on_expired;
} g_validity = {.lock = PTHREAD_MUTEX_INITIALIZER};

static uint64_t monotonic_now_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* Caller holds the lock. The timed wait takes a CLOCK_MONOTONIC deadline. */
static void ensure_wake_initialized(void)
{
  if (g_validity.wake_initialized)
    return;
  pthread_condattr_t attr;
  pthread_condattr_init(&attr);
  pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
  pthread_cond_init(&g_validity.wake, &attr);
  pthread_condattr_destroy(&attr);
  g_validity.wake_initialized = true;
}

static void *validity_thread(void *arg)
{
  (void)arg;
  pthread_mutex_lock(&g_validity.lock);
  while (g_validity.running) {
    const uint64_t now = monotonic_now_ns();
    uint64_t next = 0;
    for (int k = 0; k < SPECTRUM_VALIDITY_COUNT; k++) {
      const uint64_t deadline = g_validity.deadline_ns[k];
      if (deadline == 0)
        continue;
      if (deadline <= now) {
        g_validity.deadline_ns[k] = 0;
        g_validity.on_expired((spectrum_validity_kind_t)k);
      } else if (next == 0 || deadline < next) {
        next = deadline;
      }
    }
    if (next == 0) {
      pthread_cond_wait(&g_validity.wake, &g_validity.lock);
    } else {
      const struct timespec ts = {.tv_sec = (time_t)(next / 1000000000ull), .tv_nsec = (long)(next % 1000000000ull)};
      pthread_cond_timedwait(&g_validity.wake, &g_validity.lock, &ts);
    }
  }
  pthread_mutex_unlock(&g_validity.lock);
  return NULL;
}

bool spectrum_validity_start(spectrum_validity_expired_fn on_expired)
{
  if (!on_expired)
    return false;
  pthread_mutex_lock(&g_validity.lock);
  if (g_validity.running) {
    pthread_mutex_unlock(&g_validity.lock);
    return true;
  }
  ensure_wake_initialized();
  for (int k = 0; k < SPECTRUM_VALIDITY_COUNT; k++)
    g_validity.deadline_ns[k] = 0;
  g_validity.on_expired = on_expired;
  /* The thread waits on the lock held here until running is set below. */
  const int result = pthread_create(&g_validity.thread, NULL, validity_thread, NULL);
  if (result != 0) {
    pthread_mutex_unlock(&g_validity.lock);
    SPEC_LOG_E("validity thread: pthread_create failed: %s\n", strerror(result));
    return false;
  }
  g_validity.running = true;
  pthread_mutex_unlock(&g_validity.lock);
  return true;
}

void spectrum_validity_stop(void)
{
  pthread_mutex_lock(&g_validity.lock);
  if (!g_validity.running) {
    pthread_mutex_unlock(&g_validity.lock);
    return;
  }
  g_validity.running = false;
  for (int k = 0; k < SPECTRUM_VALIDITY_COUNT; k++)
    g_validity.deadline_ns[k] = 0;
  pthread_cond_signal(&g_validity.wake);
  pthread_mutex_unlock(&g_validity.lock);
  pthread_join(g_validity.thread, NULL);
}

void spectrum_validity_lock(void)
{
  pthread_mutex_lock(&g_validity.lock);
}

void spectrum_validity_unlock(void)
{
  pthread_mutex_unlock(&g_validity.lock);
}

void spectrum_validity_set_locked(spectrum_validity_kind_t kind, uint32_t validity_ms)
{
  if ((int)kind < 0 || kind >= SPECTRUM_VALIDITY_COUNT)
    return;
  g_validity.deadline_ns[kind] = validity_ms == 0 ? 0 : monotonic_now_ns() + (uint64_t)validity_ms * 1000000ull;
  if (g_validity.running)
    pthread_cond_signal(&g_validity.wake);
}
