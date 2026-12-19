/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**
 * @file spectrum_validity.h
 * @brief Ends a PRB block or a sensing policy when its validityPeriod runs out.
 *
 * A dApp control can carry a validityPeriod in milliseconds. When it runs out,
 * the RAN ends the block or the policy, as if the dApp had sent a clearing
 * control. A control without validityPeriod does not expire. A newer control of
 * the same kind replaces the deadline of the one before it.
 *
 * One thread waits for the nearest deadline on the monotonic clock and calls
 * the expiry callback. The control handler holds the lock while it installs a
 * control and sets its deadline, and the thread holds it while it ends one, so
 * a deadline that runs out during an install cannot clear the new control.
 */

#ifndef SPECTRUM_VALIDITY_H
#define SPECTRUM_VALIDITY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  SPECTRUM_VALIDITY_PRB_BLOCK = 0,
  SPECTRUM_VALIDITY_SENSING_POLICY,
  SPECTRUM_VALIDITY_COUNT
} spectrum_validity_kind_t;

/* Called on the validity thread, with the lock held, when the deadline of
 * `kind` runs out. It must not call back into this module. */
typedef void (*spectrum_validity_expired_fn)(spectrum_validity_kind_t kind);

/* Start the thread with no deadline set. A second start does nothing and
 * returns true. False if the thread cannot be created. */
bool spectrum_validity_start(spectrum_validity_expired_fn on_expired);

/* Drop every deadline and join the thread. A second stop does nothing. */
void spectrum_validity_stop(void);

void spectrum_validity_lock(void);
void spectrum_validity_unlock(void);

/* Set the deadline of `kind` to validity_ms from now, or drop it when
 * validity_ms is 0. Call with the lock held. */
void spectrum_validity_set_locked(spectrum_validity_kind_t kind, uint32_t validity_ms);

#endif /* SPECTRUM_VALIDITY_H */
