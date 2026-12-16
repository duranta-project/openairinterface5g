/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef TASK_WORK_STEALING_THREAD_POOL_H
#define TASK_WORK_STEALING_THREAD_POOL_H

typedef struct {
  void* args;
  unsigned long long enq_us; /* [pool-qw] enqueue ts (us) */
  const char* tag;           /* [pool-qw] task type, for the queueing probe */
  void (*func)(void* args);
} task_t;

#endif
