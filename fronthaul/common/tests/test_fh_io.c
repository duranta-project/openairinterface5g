/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "fh_io.h"
#include <stdio.h>
#include <stdlib.h>
#undef NDEBUG
#include <assert.h>
#include <unistd.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>
#include <rte_launch.h>
#include <rte_lcore.h>
#include "log.h"
#include "common/config/config_userapi.h"

#define NUM_MBUFS 1024
#define MBUF_CACHE_SIZE 250

configmodule_interface_t *uniqCfg = NULL;

void timer_callback(uint64_t s_abs, void *user_data)
{
  if (s_abs % 10000 == 0) {
    printf("Timer callback: s_abs=%lu\n", s_abs);
  }
}

void rx_callback(struct rte_mbuf **pkts, uint16_t n, void *user_data)
{
  static uint64_t total_rx = 0;
  total_rx += n;
  if (total_rx % 100000 == 0) {
    printf("RU RX: Received %u pkts. Total: %lu\n", n, total_rx);
  }
  for (uint16_t i = 0; i < n; i++)
    rte_pktmbuf_free(pkts[i]);
}

#define NUM_PLANE_PKTS 100 // more than one burst

static struct rte_ether_hdr last_eth;

static void tx_callback(struct rte_mbuf *pkt, void *user_data)
{
  last_eth = *rte_pktmbuf_mtod(pkt, struct rte_ether_hdr *);
}

static uint64_t tx_packets(uint16_t port)
{
  struct rte_eth_stats stats;
  assert(rte_eth_stats_get(port, &stats) == 0);
  return stats.opackets;
}

static struct rte_mbuf *ecpri_packet(fh_io_t *io, uint8_t message_type)
{
  struct rte_mbuf *m = fh_io_get_sendbuf(io);
  assert(m != NULL);
  struct xran_ecpri_hdr *ecpri = (struct xran_ecpri_hdr *)rte_pktmbuf_append(m, sizeof(*ecpri));
  assert(ecpri != NULL);
  fill_ecpri_header(ecpri, message_type, 0, 0, 0);
  return m;
}

// The U-Plane leaves the first port for the first peer MAC, the C-Plane the second for the second
static void test_planes(fh_io_t *io)
{
  const uint8_t types[] = {ECPRI_IQ_DATA, ECPRI_RT_CONTROL_DATA};
  for (int plane = 0; plane < 2; plane++) {
    struct rte_mbuf *m = ecpri_packet(io, types[plane]);
    assert(fh_io_send(io, &m, 1) == 1);
    assert(rte_is_same_ether_addr(&last_eth.src_addr, &io->local_macs[plane]));
    assert(rte_is_same_ether_addr(&last_eth.dst_addr, &io->conf.peer_macs[plane]));
  }

  // Both planes in one call, U-Plane twice as often
  uint64_t before[2] = {tx_packets(io->conf.port_ids[0]), tx_packets(io->conf.port_ids[1])};
  struct rte_mbuf *pkts[3 * NUM_PLANE_PKTS];
  for (int i = 0; i < 3 * NUM_PLANE_PKTS; i++)
    pkts[i] = ecpri_packet(io, i % 3 == 0 ? ECPRI_RT_CONTROL_DATA : ECPRI_IQ_DATA);
  assert(fh_io_send(io, pkts, 3 * NUM_PLANE_PKTS) == 3 * NUM_PLANE_PKTS);
  assert(tx_packets(io->conf.port_ids[0]) - before[0] == 2 * NUM_PLANE_PKTS);
  assert(tx_packets(io->conf.port_ids[1]) - before[1] == NUM_PLANE_PKTS);
  printf("U-Plane and C-Plane ports passed\n");
}

int main(int argc, char **argv)
{
  int ret = rte_eal_init(argc, argv);
  if (ret < 0)
    exit(1);

  logInit();

  uint16_t port0 = 0;
  uint16_t port1 = 1;

  if (!rte_eth_dev_is_valid_port(port0) || !rte_eth_dev_is_valid_port(port1)) {
    fprintf(stderr, "Two valid eth ports NOT found. Please run with --vdev=net_null0 --vdev=net_null1\n");
    return 1;
  }

  fh_io_config_t config = {.name = "test_fh_io",
                           .port_ids = {port0, port1},
                           .num_ports = 2,
                           .numerology = 1, // 30kHz
                           .num_macs = 2,
                           .rx_cb = rx_callback,
                           .rx_user_data = NULL,
                           .timer_cb = timer_callback,
                           .timer_user_data = NULL,
                           .tx_cb = tx_callback,
                           .mbuf_data_room = 2000,
                           .mbuf_count = 1024};
  rte_eth_random_addr(config.peer_macs[0].addr_bytes);
  rte_eth_random_addr(config.peer_macs[1].addr_bytes);

  fh_io_t io;
  if (fh_io_init(&io, &config) < 0) {
    fprintf(stderr, "Failed to initialize fh_io\n");
    return 1;
  }

  test_planes(&io);

  unsigned int worker_lcore = rte_get_next_lcore(-1, 1, 0);

  printf("Starting the fronthaul I/O on lcore %u...\n", worker_lcore);
  fh_io_run(&io, worker_lcore);

  // Simulate some U-Plane traffic scheduling
  for (int i = 0; i < 10; i++) {
    struct rte_mbuf *m = ecpri_packet(&io, ECPRI_IQ_DATA);
    fh_io_send(&io, &m, 1);
    usleep(1000);
  }

  printf("-----------------------------------------\n\n");

  sleep(2);

  printf("Stopping the fronthaul I/O...\n");
  fh_io_stop(&io);
  rte_eal_wait_lcore(worker_lcore);

  fh_io_cleanup(&io);
  printf("Test Complete.\n");

  return 0;
}
