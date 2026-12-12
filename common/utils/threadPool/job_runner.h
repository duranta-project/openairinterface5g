/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*! \file job_runner.h
 * \brief Jobs in the thread pool, each holding one of a fixed set of resources (e.g. scratch buffers) from its start
 * until its last reference is dropped. A job submitted while every resource is held is parked until one is returned,
 * in submission order.
 */

#ifndef JOB_RUNNER_H
#define JOB_RUNNER_H

#include <pthread.h>
#include "thread-pool.h"

typedef struct job_s {
  struct job_s *next; // parked jobs
  /// job task, runs with resource set
  void (*run)(struct job_s *job);
  /// called by the last job_drop(), frees the job
  void (*release)(struct job_s *job);
  /// NULL when not submitted to a runner (released without returning a resource)
  struct job_runner_s *runner;
  void *resource;
  /// references to the job: the job task holds one, job_hold() takes one more for each part completing elsewhere
  int refs;
} job_t;

typedef struct job_runner_s {
  pthread_mutex_t mutex;
  pthread_cond_t idle;
  /// NULL: a job runs in the submitting thread, which waits for its end
  tpool_t *tpool;
  /// started or parked
  int busy;
  int num_free;
  void **free_resources;
  job_t *parked_first;
  job_t *parked_last;
} job_runner_t;

/// At most num_resources jobs in flight. tpool NULL: jobs run inline.
void job_runner_init(job_runner_t *runner, tpool_t *tpool, int num_resources, void *const *resources);
void job_runner_free(job_runner_t *runner);
/// Starts job with a free resource, or parks it
void job_runner_submit(job_runner_t *runner, job_t *job);
/// Waits for the end of every submitted job
void job_runner_wait_idle(job_runner_t *runner);
void job_hold(job_t *job);
/// The last reference releases the job and returns its resource
void job_drop(job_t *job);

#endif
