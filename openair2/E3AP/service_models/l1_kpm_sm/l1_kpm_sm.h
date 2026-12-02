/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**
 * @file l1_kpm_sm.h
 * @brief L1-KPM Service Model (RAN Function ID 2): post-FFT IQ telemetry.
 *
 * Telemetry-only SM that dApps subscribe to. Each indication carries the slot
 * (timestamp, SFN, slot) and, in cells[0], the cell (cell id, antennas, valid
 * symbols) with a reference to the IQ data; the IQ samples themselves live in the
 * /e3_ran_buffers shared memory (written elsewhere). The grammar is E3SM-L1-KPM
 * version 1, the one NVIDIA Aerial's dApps read, so they connect unchanged.
 */
#ifndef L1_KPM_SM_H
#define L1_KPM_SM_H

#include <libe3/c_api.h>
#include <stdbool.h>
#include <stdint.h>

#include "openair2/E3AP/config/e3_config.h"

/** RAN-function (on-wire) ID, single-sourced from e3_config.h */
#define L1_KPM_SM_RAN_FUNCTION_ID E3_SM_ID_KPM

/* Telemetry identifiers this SM serves (E3SM-L1-KPM clause 7.3). */
#define L1_KPM_TID_IQ_SAMPLES 1u
#define L1_KPM_TID_TIMESTAMP 4u
#define L1_KPM_TID_SFN 5u
#define L1_KPM_TID_SLOT 6u
#define L1_KPM_TID_CELL_ID 7u
#define L1_KPM_TID_N_RX_ANT 8u
#define L1_KPM_TID_VALID_SYMBOL_MASK 1000u

/** Build a libe3 SM descriptor for the L1-KPM SM. */
e3_c_service_model_desc_t* create_l1_kpm_sm_model(void);

/** Store the SM handle so the worker thread can emit indications via it. */
void l1_kpm_sm_set_handle(e3_service_model_handle_t* sm_handle);

/**
 * True if at least one dApp is subscribed to RF=2. The PHY tap checks this to
 * skip the per-slot IQ conversion when nobody is listening.
 */
bool l1_kpm_sm_has_subscribers(void);

/**
 * Set how often indications are emitted. period_us == 0 means emit on each PHY
 * publish (one per UL slot); a positive value emits at most once per period.
 * The agent derives the value from the subscribed dApps' declared periodicity.
 * Takes effect on the next worker iteration.
 */
void l1_kpm_sm_set_period_us(uint32_t period_us);

#endif /* L1_KPM_SM_H */
