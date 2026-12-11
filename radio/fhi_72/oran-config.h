/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef ORAN_CONFIG_H
#define ORAN_CONFIG_H

#include "stdbool.h"
#include "stdint.h"

#include "radio/COMMON/gnb_fhi72_if.h"

struct xran_fh_init;
struct xran_fh_config;

/** @brief Fills xran fh_init/fh_config from s7cfg and the config file; overrides s7cfg->prach_kbar if kbar is set. */
bool get_xran_config(void *mplane_api, split7_config_t *s7cfg, struct xran_fh_init *fh_init, struct xran_fh_config *fh_config);

/** @brief Settings of an RU (xran port) that OAI applies itself, as xran's fh_config does not have them */
typedef struct oran_port_config {
  /// the RU takes C-plane symInc as +1 symbol after a section of several symbols (O-RAN CUS §7.5.3.3: after its last
  /// symbol): a slot of several C-plane sections then gets one-symbol sections, which both readings place the same
  bool symInc_one_symbol;
} oran_port_config_t;

/** @brief The settings of xran port port that get_xran_config() read */
const oran_port_config_t *get_oran_port_config(int port);

void print_fh_init(const struct xran_fh_init *fh_init);
void print_fh_config(const struct xran_fh_config *fh_config);

#endif /* ORAN_CONFIG_H */
