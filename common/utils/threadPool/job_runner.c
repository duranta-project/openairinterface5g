/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "job_runner.h"
#include "assertions.h"
#include "pthread_utils.h"
#include "common/utils/utils.h"

void job_runner_init(job_runner_t *runner, tpool_t *tpool, int num_resources, void *const *resources)
{
  AssertFatal(num_resources > 0, "a job runner needs at least one resource\n");
  *runner = (job_runner_t){.tpool = tpool, .num_free = num_resources};
  pthread_mutex_init(&runner->mutex, NULL);
  pthread_cond_init(&runner->idle, NULL);
  runner->free_resources = calloc_or_fail(num_resources, sizeof(*runner->free_resources));
  memcpy(runner->free_resources, resources, num_resources * sizeof(*runner->free_resources));
}

void job_runner_free(job_runner_t *runner)
{
  job_runner_wait_idle(runner);
  free_and_zero(runner->free_resources);
  pthread_cond_destroy(&runner->idle);
  pthread_mutex_destroy(&runner->mutex);
}

static void run_job(void *arg)
{
  job_t *job = arg;
  job->refs = 1;
  job->run(job);
  job_drop(job);
}

static void start_job(job_runner_t *runner, job_t *job, void *resource)
{
  job->resource = resource;
  if (runner->tpool)
    pushTpool(runner->tpool, (task_t){.func = run_job, .args = job});
  else
    run_job(job);
}

void job_runner_submit(job_runner_t *runner, job_t *job)
{
  job->runner = runner;
  job->next = NULL;
  mutexlock(runner->mutex);
  runner->busy++;
  if (runner->num_free == 0) {
    if (runner->parked_last)
      runner->parked_last->next = job;
    else
      runner->parked_first = job;
    runner->parked_last = job;
    mutexunlock(runner->mutex);
    return;
  }
  void *resource = runner->free_resources[--runner->num_free];
  mutexunlock(runner->mutex);
  start_job(runner, job, resource);
  // inline: also wait for the parts completing elsewhere
  if (!runner->tpool)
    job_runner_wait_idle(runner);
}

/// The resource goes to the oldest parked job, or back to the free ones
static void return_resource(job_runner_t *runner, void *resource)
{
  mutexlock(runner->mutex);
  runner->busy--;
  job_t *job = runner->parked_first;
  if (job) {
    runner->parked_first = job->next;
    if (!runner->parked_first)
      runner->parked_last = NULL;
  } else {
    runner->free_resources[runner->num_free++] = resource;
  }
  if (runner->busy == 0)
    pthread_cond_broadcast(&runner->idle);
  mutexunlock(runner->mutex);
  if (job)
    start_job(runner, job, resource);
}

void job_runner_wait_idle(job_runner_t *runner)
{
  mutexlock(runner->mutex);
  while (runner->busy > 0)
    condwait(runner->idle, runner->mutex);
  mutexunlock(runner->mutex);
}

void job_hold(job_t *job)
{
  __atomic_add_fetch(&job->refs, 1, __ATOMIC_RELAXED);
}

void job_drop(job_t *job)
{
  if (__atomic_sub_fetch(&job->refs, 1, __ATOMIC_ACQ_REL) > 0)
    return;
  job_runner_t *runner = job->runner;
  void *resource = job->resource;
  job->release(job);
  if (runner)
    return_resource(runner, resource);
}
