/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef SUBSCRIBE_MPLANE_H
#define SUBSCRIBE_MPLANE_H

#include "ru-mplane-api.h"

#include <stdbool.h>

bool subscribe_mplane(ru_session_t *ru_session, const char *stream, const char *filter, void *answer);

bool update_timer_mplane(ru_session_t *ru_session, char **answer);

/* Bounds each wait for the O-RU to notify a state. On expiry the gNB closes
 * the session itself (supervision termination, O-RAN.WG4.MP.0 §14.1.2). */
#define MPLANE_NOTIF_TIMEOUT_S 60

typedef bool (*ru_notif_cond_t)(const ru_notif_t *notif, const void *arg);

/* Blocks until notifications from the RU make cond true; false if they end or MPLANE_NOTIF_TIMEOUT_S expires first. */
bool wait_ru_notif(ru_session_t *ru_session, ru_notif_cond_t cond, const void *arg);

void wait_notif_thread_end(ru_session_t *ru_session);

void clear_config_change(ru_session_t *ru_session);
bool config_change_notified(const ru_notif_t *notif, const void *arg);

#endif /* SUBSCRIBE_MPLANE_H */
