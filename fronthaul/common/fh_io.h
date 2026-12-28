/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef FH_IO_H
#define FH_IO_H

#include <stdint.h>
#include <stdbool.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>
#include <rte_flow.h>
#include "fh_timer.h"
#include "fh_send.h"
#include "fh_recv.h"
#include "xran_pkt_api.h"

// The eCPRI framing shared by the O-RU and O-DU libraries: DPDK ports, the flow rules that steer
// the peer's eCPRI frames to the RX queue, the mbuf pools, and the fh_timer, fh_send and fh_recv
// instances. It adds the Ethernet header to outgoing packets and strips it from incoming ones.

#define FH_IO_MAX_PORTS 2
#define FH_IO_MAX_PEER_MACS 2
#define ECPRI_ETHER_TYPE 0xAEFE
#define FH_IO_MAX_FLOWS (FH_IO_MAX_PORTS * FH_IO_MAX_PEER_MACS * 2)

// Called with every packet fh_io_send() is about to transmit, after its Ethernet header was added
typedef void (*fh_io_tx_cb)(struct rte_mbuf *pkt, void *user_data);

typedef struct {
  const char *name; // prefix of the mbuf pool names, unique per instance
  // One port for both planes, or one for the U-Plane and one for the C-Plane
  uint16_t port_ids[FH_IO_MAX_PORTS];
  uint16_t num_ports;
  // MACs of the other end: the O-DU's on an O-RU, the O-RU's on an O-DU. One for both planes, or
  // one for the U-Plane and one for the C-Plane.
  struct rte_ether_addr peer_macs[FH_IO_MAX_PEER_MACS];
  uint16_t num_macs;
  int numerology;
  fh_clock_timebase_t clock_timebase;
  fh_recv_cb rx_cb;
  void *rx_user_data;
  fh_timer_cb timer_cb;
  void *timer_user_data;
  fh_io_tx_cb tx_cb; // optional
  void *tx_user_data;
  // Keep the packets the NIC refuses and retry them from the poll loop, in order, instead of
  // freeing them. For a sender that runs only on the symbol tick.
  bool retry_refused;
  // SCHED_FIFO priority of the worker while it polls, on a core of its own; 0 keeps the lcore's
  // scheduling. EAL lcores have normal priority, so kernel threads of the core preempt them.
  int worker_rt_priority;
  // Mbuf pool configuration
  uint16_t mbuf_data_room;
  uint32_t mbuf_count;
  uint16_t mtu;
} fh_io_config_t;

typedef struct {
  struct rte_flow *flow;
  uint16_t port_id;
} fh_io_flow_t;

typedef struct {
  fh_timer_t timer;
  fh_send_t send[FH_IO_MAX_PORTS]; // one per port
  fh_recv_t recv;
  fh_io_config_t conf;
  struct rte_ether_addr local_macs[FH_IO_MAX_PORTS];
  uint16_t mtus[FH_IO_MAX_PORTS];
  struct rte_mempool *rx_pool;
  struct rte_mempool *tx_pool;
  fh_io_flow_t flows[FH_IO_MAX_FLOWS];
  int num_flows;
} fh_io_t;

/**
 * @brief Initialize the fronthaul I/O: timer, send and receive components, and the rte_flows that
 * filter the peer's eCPRI frames.
 *
 * @param io Pointer to fh_io handle
 * @param conf Pointer to the configuration (ports, MACs, numerology, callbacks)
 * @return int 0 on success, negative on error
 */
int fh_io_init(fh_io_t *io, fh_io_config_t *conf);

/**
 * @brief Send packets, each from the port and to the peer MAC of its plane.
 * Prepends the Ethernet header and transmits immediately. With retry_refused, the packets go out
 * after the ones the NIC refused earlier, and the ones it refuses now are kept for a retry.
 *
 * @param io Pointer to fh_io handle
 * @param mbufs Array of packets, starting at the eCPRI header
 * @param num_mbufs Number of mbufs
 * @return int Number of packets the NIC accepted, or with retry_refused the number taken; the
 * others were freed, among them any without headroom for the Ethernet header
 */
int fh_io_send(fh_io_t *io, struct rte_mbuf **mbufs, uint32_t num_mbufs);

/**
 * @brief Run the fronthaul loops. The timer restarts from the clock, so its first tick is the
 *        symbol after the current one, however long ago fh_io_init() was called.
 *
 * @param io Pointer to fh_io handle
 * @param worker_lcore Lcore ID to run the integrated receiver and timer
 * @return int 0 on success, negative on error
 */
int fh_io_run(fh_io_t *io, unsigned int worker_lcore);

/**
 * @brief Stop the fronthaul loops.
 *
 * @param io Pointer to fh_io handle
 */
void fh_io_stop(fh_io_t *io);

/**
 * @brief Clean up fh_io resources.
 *
 * @param io Pointer to fh_io handle
 */
void fh_io_cleanup(fh_io_t *io);

/**
 * @brief get mbuf
 * @param io Pointer to fh_io handle
 * @return struct rte_mbuf * A packet buffer from the TX pool
 */
struct rte_mbuf *fh_io_get_sendbuf(fh_io_t *io);

/**
 * @brief Strip the Ethernet and VLAN headers of a received eCPRI frame.
 *
 * @param pkt A received frame
 * @return int The eCPRI message type, or -1 if the frame is not eCPRI (it is then left untouched)
 */
static inline int fh_io_ecpri_message_type(struct rte_mbuf *pkt)
{
  struct rte_ether_hdr *eth = rte_pktmbuf_mtod(pkt, struct rte_ether_hdr *);
  uint16_t eth_type = rte_be_to_cpu_16(eth->ether_type);
  size_t hdr_len = sizeof(struct rte_ether_hdr);

  if (eth_type == RTE_ETHER_TYPE_VLAN) {
    struct rte_vlan_hdr *vlan = (struct rte_vlan_hdr *)(eth + 1);
    eth_type = rte_be_to_cpu_16(vlan->eth_proto);
    hdr_len += sizeof(struct rte_vlan_hdr);
  }
  if (eth_type != ECPRI_ETHER_TYPE)
    return -1;
  rte_pktmbuf_adj(pkt, hdr_len);
  struct xran_ecpri_hdr *ecpri_hdr = rte_pktmbuf_mtod(pkt, struct xran_ecpri_hdr *);
  return ecpri_hdr->cmnhdr.bits.ecpri_mesg_type;
}

#endif /* FH_IO_H */
