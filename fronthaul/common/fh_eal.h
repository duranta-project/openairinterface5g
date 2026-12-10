/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef FH_EAL_H
#define FH_EAL_H

#include <stdint.h>
#include "fh_io.h"

// DPDK configuration of a fronthaul library
typedef struct {
  // PCI addresses (-a) or virtual devices (--vdev), one per fronthaul port
  char *dpdk_devices[FH_IO_MAX_PORTS];
  int num_dpdk_devices;
  char **extra_eal_args;
  int num_extra_eal_args;
} fh_dpdk_config_t;

/**
 * @brief Initialize the DPDK EAL for a fronthaul library.
 * Runs the EAL on worker_core and one more core of the calling thread's affinity mask, then takes
 * worker_core out of that mask, so the application keeps the other cores. Returns the DPDK port of
 * every configured device.
 *
 * @param name The program name the EAL is given
 * @param conf Devices and extra EAL arguments
 * @param worker_core The core the library's poll loop will run on
 * @param port_ids Receives the port ID of each device, in configuration order
 * @return int 0 on success, -1 on error (logged)
 */
int fh_eal_init(const char *name, const fh_dpdk_config_t *conf, int worker_core, uint16_t *port_ids);

#endif /* FH_EAL_H */
