/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE
#include "fh_eal.h"
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <unistd.h>
#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ethdev.h>
#include "assertions.h"
#include "log.h"

#define MAX_EAL_ARGS 64

// DPDK Linux GSG, 9.1.2: --vdev accepts a device name followed by optional comma-separated arguments.
static int get_dpdk_device_name(const char *devargs, char *name, size_t name_size)
{
  size_t len = strcspn(devargs, ",");
  if (len == 0 || len >= name_size)
    return -1;
  memcpy(name, devargs, len);
  name[len] = '\0';
  return 0;
}

int fh_eal_init(const char *name, const fh_dpdk_config_t *conf, int worker_core, uint16_t *port_ids)
{
  AssertFatal(conf->num_dpdk_devices > 0 && conf->num_dpdk_devices <= FH_IO_MAX_PORTS,
              "%d DPDK devices configured, 1 to %d supported\n",
              conf->num_dpdk_devices,
              FH_IO_MAX_PORTS);
  AssertFatal(conf->num_extra_eal_args + 2 * conf->num_dpdk_devices + 4 <= MAX_EAL_ARGS,
              "too many EAL arguments (%d extra)\n",
              conf->num_extra_eal_args);
  char *argv[MAX_EAL_ARGS];
  int argc = 0;
  char vdev_args[FH_IO_MAX_PORTS][64];
  char device_names[FH_IO_MAX_PORTS][RTE_DEV_NAME_MAX_LEN];
  int vdev_idx = 0;
  argv[argc++] = (char *)name;
  for (int i = 0; i < conf->num_dpdk_devices; i++) {
    const char *devargs = conf->dpdk_devices[i];
    if (get_dpdk_device_name(devargs, device_names[i], sizeof(device_names[i])) < 0) {
      LOG_E(HW, "Invalid DPDK device argument: %s\n", devargs);
      return -1;
    }
    if (strchr(device_names[i], ':')) {
      argv[argc++] = "-a";
      argv[argc++] = conf->dpdk_devices[i];
    } else {
      int n = snprintf(vdev_args[vdev_idx], sizeof(vdev_args[vdev_idx]), "--vdev=%s", conf->dpdk_devices[i]);
      if (n < 0 || (size_t)n >= sizeof(vdev_args[vdev_idx])) {
        LOG_E(HW, "DPDK virtual device argument is too long: %s\n", devargs);
        return -1;
      }
      argv[argc++] = vdev_args[vdev_idx++];
    }
  }
  char lcores[32];
  cpu_set_t cpuset;
  CPU_ZERO(&cpuset);
  if (sched_getaffinity(0, sizeof(cpu_set_t), &cpuset) == -1) {
    LOG_E(HW, "sched_getaffinity error\n");
    return -1;
  }

  // Select the system core. This is needed to correctly dispatch DPDK workers
  // The core will be returned to the application after rte_eal_init
  int sys_core = -1;
  long num_cpus = sysconf(_SC_NPROCESSORS_ONLN);
  for (int i = 0; i < num_cpus; i++) {
    if (CPU_ISSET(i, &cpuset)) {
      if (i != worker_core) {
        sys_core = i;
        break;
      }
    }
  }
  char main_lcore_arg[32];
  if (sys_core != -1) {
    snprintf(lcores, sizeof(lcores), "%d,%d", sys_core, worker_core);
    argv[argc++] = "-l";
    argv[argc++] = lcores;
    // DPDK defaults to the lowest lcore ID as the main lcore. Explicitly set it so worker_core is always a worker lcore.
    snprintf(main_lcore_arg, sizeof(main_lcore_arg), "--main-lcore=%d", sys_core);
    argv[argc++] = main_lcore_arg;
  }
  if (conf->extra_eal_args) {
    for (int i = 0; i < conf->num_extra_eal_args; i++) {
      argv[argc++] = conf->extra_eal_args[i];
    }
  }
  LOG_I(HW, "EAL init: %d args\n", argc);
  for (int i = 0; i < argc; i++) {
    LOG_I(HW, "EAL arg %d: %s\n", i, argv[i]);
  }
  int ret = rte_eal_init(argc, argv);

  if (ret < 0) {
    if (rte_errno == EALREADY) {
      LOG_I(HW, "DPDK EAL already initialized\n");
    } else {
      if (sys_core == -1)
        LOG_E(HW, "Need to have at least 2 cores to start fronthaul library\n");
      else
        LOG_E(HW, "DPDK EAL initialization failed: %s\n", rte_strerror(rte_errno));
      return -1;
    }
  } else if (sys_core == -1) {
    LOG_E(HW, "Need to have at least 2 cores to start fronthaul library\n");
    return -1;
  }

  if (sys_core != -1) {
    // Restore affinity to all original cores except worker_core, which DPDK owns
    CPU_CLR(worker_core, &cpuset);
    if (pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset) != 0) {
      LOG_E(HW, "pthread_setaffinity_np error\n");
      return -1;
    }
  }

  for (int i = 0; i < conf->num_dpdk_devices; i++) {
    if (rte_eth_dev_get_port_by_name(device_names[i], &port_ids[i]) < 0) {
      LOG_E(HW, "DPDK device %s not found (configured as %s)\n", device_names[i], conf->dpdk_devices[i]);
      return -1;
    }
  }
  return 0;
}
