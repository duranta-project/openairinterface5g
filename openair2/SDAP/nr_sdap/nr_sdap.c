/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_sdap.h"
#include "assertions.h"
#include "utils.h"
#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/uio.h>
#include "openair2/LAYER2/nr_l2_pool/nr_l2_pool.h"
#include "nr_sdap_entity.h"
#include "common/utils/LOG/log.h"
#include "intertask_interface.h"
#include "openair2/LAYER2/RLC/rlc.h"
#include "tuntap_if.h"
#include "system.h"

/** @brief Idle TUN UL (no SDAP entity): tell RRC (RRC stops listeners and forwards to NAS for MO SR) */
static void nr_sdap_notify_mo_ul_data(ue_id_t ue_id, int pdusession_id)
{
  MessageDef *msg = itti_alloc_new_message(TASK_PDCP_UE, ue_id, NAS_MO_UL_DATA_IND);
  if (msg == NULL) {
    LOG_E(SDAP, "UE %ld PDU session %d: failed to allocate NAS_MO_UL_DATA_IND\n", ue_id, pdusession_id);
    return;
  }
  LOG_D(SDAP, "UE %ld PDU session %d: MO UL pending -> NAS_MO_UL_DATA_IND to RRC\n", ue_id, pdusession_id);
  itti_send_msg_to_task(TASK_RRC_NRUE, ue_id, msg);
}

bool sdap_data_req(protocol_ctxt_t *ctxt_p,
                   const ue_id_t ue_id,
                   const srb_flag_t srb_flag,
                   const mui_t mui,
                   const confirm_t confirm,
                   const sdu_size_t sdu_buffer_size,
                   unsigned char *const sdu_buffer,
                   const pdcp_transmission_mode_t pt_mode,
                   const uint32_t *sourceL2Id,
                   const uint32_t *destinationL2Id,
                   const uint8_t qfi,
                   const bool rqi,
                   const int pdusession_id) {
  nr_sdap_entity_t *sdap_entity;
  sdap_entity = nr_sdap_get_entity(ue_id, pdusession_id);

  if(sdap_entity == NULL) {
    LOG_E(SDAP, "%s:%d:%s: Entity not found with ue: 0x%"PRIx64" and pdusession id: %d\n", __FILE__, __LINE__, __FUNCTION__, ue_id, pdusession_id);
    return 0;
  }

  pkt_t sdu = pkt_borrow(sdu_buffer, sdu_buffer_size);
  return sdap_entity->tx_entity(sdap_entity,
                                ctxt_p,
                                srb_flag,
                                mui,
                                confirm,
                                &sdu,
                                pt_mode,
                                sourceL2Id,
                                destinationL2Id,
                                qfi,
                                rqi);
}

void sdap_data_ind(int drb_id, int is_gnb, int pdusession_id, ue_id_t ue_id, pkt_t *pdu)
{
  nr_sdap_entity_t *sdap_entity;
  sdap_entity = nr_sdap_get_entity(ue_id, pdusession_id);

  if (sdap_entity == NULL) {
    LOG_E(SDAP, "Entity not found for ue rnti/ue_id: %lx and pdusession id: %d\n", ue_id, pdusession_id);
    pkt_free(pdu);
    return;
  }

  sdap_entity->rx_entity(sdap_entity, drb_id, is_gnb, pdusession_id, ue_id, pdu);
}

static void sdap_tun_idle_listener_arg_free(void *arg)
{
  free(arg);
}

typedef struct sdap_tun_idle_listener_arg_s {
  int sock;
  ue_id_t ue_id;
  int pdu_session_id;
} sdap_tun_idle_listener_arg_t;

/** @brief Read one SDU from the TUN fd of a SDAP entity and submit it
 * @param[in] entity SDAP entity whose tun.sock is read
 * @param[out] rx_buf receive buffer
 * @param[in] buf_size size of rx_buf
 * @return false when the reader must stop (fd closed, EOF or read error) */
bool nr_sdap_tun_read_ul(nr_sdap_entity_t *entity, char *rx_buf, int buf_size)
{
  /* read into a pool packet with headroom for the SDAP and PDCP headers; a
   * packet longer than its window continues in rx_buf and is copied */
  pkt_t *p = pkt_alloc(nr_l2_pool(false), PKTBUF_HEADROOM, NR_L2_MTU_PAYLOAD);
  struct iovec iov[2] = {{.iov_base = p ? pkt_data(p) : NULL, .iov_len = p ? pkt_len(p) : 0}, {.iov_base = rx_buf, .iov_len = buf_size}};
  int len = readv(entity->tun.sock, iov, 2);
  if (len <= 0)
    pkt_free(p);
  if (len == -1) {
    if (errno == EINTR)
      return true; // interrupted system call

    if (errno == EBADF || errno == EINVAL) {
      LOG_I(SDAP,
            "Socket closed, exiting TUN read thread for UE %ld, PDU session %d\n",
            entity->tun.ue_id,
            entity->tun.pdusession_id);
      return false;
    }

    LOG_E(SDAP, "read() failed: errno %d (%s)\n", errno, strerror(errno));
    return false;
  }

  if (len == 0) {
    LOG_W(SDAP, "TUN socket returned EOF - exiting thread\n");
    return false;
  }

  LOG_D(SDAP, "read data of size %d\n", len);

  if (p != NULL && len <= (int)pkt_len(p)) {
    pkt_trim_tail(p, pkt_len(p) - len);
  } else {
    pkt_t *big = pkt_alloc(nr_l2_pool(false), PKTBUF_HEADROOM, len);
    if (big != NULL) {
      int head = p ? pkt_len(p) : 0;
      if (head)
        memcpy(pkt_data(big), pkt_data(p), head);
      memcpy(pkt_data(big) + head, rx_buf, len - head);
    }
    pkt_free(p);
    p = big;
    if (p == NULL) {
      LOG_E(SDAP, "no packet buffer for an UL packet of %d B, drop\n", len);
      return true;
    }
  }
  uint8_t *data = pkt_data(p);

  protocol_ctxt_t ctxt = {.enb_flag = entity->tun.is_gnb, .rntiMaybeUEid = entity->tun.ue_id};

  bool dc = entity->tun.is_gnb ? false : SDAP_HDR_UL_DATA_PDU;

  uint8_t qfi;
  if (!entity->tun.is_gnb && entity->use_packet_filters) {
    // UE uplink packet matching based on packet filters
    qfi = nr_sdap_match_ul_packet(entity, data, len);
  } else {
    // gNB or packet filters disabled: use fixed QFI
    qfi = entity->qfi;
  }

  entity->tx_entity(entity,
                    &ctxt,
                    SRB_FLAG_NO,
                    RLC_MUI_UNDEFINED,
                    RLC_SDU_CONFIRM_NO,
                    p,
                    PDCP_TRANSMISSION_MODE_DATA,
                    NULL,
                    NULL,
                    qfi,
                    dc);
  return true;
}

static void *sdap_tun_read_thread(void *arg)
{
  nr_sdap_entity_t *entity = arg;
  DevAssert(entity != NULL);
  DevAssert(entity->tun.sock >= 0);

  char rx_buf[NL_MAX_PAYLOAD];
  tuntap_reblock(entity->tun.sock);

  while (nr_sdap_tun_read_ul(entity, rx_buf, NL_MAX_PAYLOAD))
    ;

  return NULL;
}

/** @brief Bind NAS TUN sock and QFI on an SDAP entity for connected UP
 * Borrow the fd/QFI without taking ownership (NAS owns the TUN, UE entity must not close it)
 * @param[in] entity SDAP entity for this PDU session
 * @param[in] sock TUN fd to borrow
 * @param[in] qfi QFI for the UL SDU */
void nr_sdap_tun_bind(nr_sdap_entity_t *entity, int sock, int qfi)
{
  DevAssert(entity != NULL);
  if (sock < 0)
    return;
  DevAssert(qfi >= 0 && qfi < SDAP_MAX_QFI);
  entity->tun.sock = sock;
  entity->qfi = qfi;
}

/** @brief Start the connected TUN UL reader on an SDAP entity
 * @param[in] entity SDAP entity for this PDU session
 * @param[in,out] thread Reader pthread handle to create into
 * @param[in] name Thread name for threadCreate */
void nr_sdap_tun_start_reader(nr_sdap_entity_t *entity, pthread_t *thread, char *name)
{
  DevAssert(entity);
  DevAssert(entity->tun.sock >= 0);
  DevAssert(thread);
  DevAssert(*thread == 0);
  DevAssert(name);

  threadCreate(thread, sdap_tun_read_thread, entity, name, -1, OAI_PRIORITY_RT_LOW);
  nr_sdap_tun_start_writer(entity);
  LOG_I(SDAP, "UE %ld PDU session %d: started TUN reader '%s'\n", entity->tun.ue_id, entity->tun.pdusession_id, name);
}

#define WRITER_RING 4096 /* DL packets queued to a writer thread */
#define WRITER_BATCH 64 /* packets the writer takes per wake-up */

typedef struct nr_sdap_tun_writer_s {
  nr_sdap_entity_t *entity;
  pthread_t thread;
  pthread_mutex_t m;
  pthread_cond_t c;
  pkt_t *ring[WRITER_RING];
  uint32_t head; /* next pop */
  uint32_t tail; /* next push */
  bool stop;
  uint64_t dropped;
} nr_sdap_tun_writer_t;

static void write_tun(nr_sdap_entity_t *entity, pkt_t *sdu)
{
  int sock = entity->tun.sock;
  if (sock >= 0) {
    int len = write(sock, pkt_data(sdu), pkt_len(sdu));
    if (len != (int)pkt_len(sdu))
      LOG_E(SDAP, "write failed to fd %d! errno = %s\n", sock, strerror(errno));
  }
  pkt_free(sdu);
}

static void *sdap_tun_write_thread(void *arg)
{
  nr_sdap_tun_writer_t *w = arg;
  pkt_t *batch[WRITER_BATCH];
  for (;;) {
    pthread_mutex_lock(&w->m);
    while (w->head == w->tail && !w->stop)
      pthread_cond_wait(&w->c, &w->m);
    if (w->head == w->tail) {
      pthread_mutex_unlock(&w->m);
      return NULL;
    }
    int n = 0;
    while (w->head != w->tail && n < WRITER_BATCH)
      batch[n++] = w->ring[w->head++ % WRITER_RING];
    pthread_mutex_unlock(&w->m);
    for (int i = 0; i < n; i++)
      write_tun(w->entity, batch[i]);
  }
}

void nr_sdap_tun_start_writer(nr_sdap_entity_t *entity)
{
  DevAssert(entity);
  if (entity->writer != NULL)
    return;
  nr_sdap_tun_writer_t *w = calloc_or_fail(1, sizeof(*w));
  w->entity = entity;
  pthread_mutex_init(&w->m, NULL);
  pthread_cond_init(&w->c, NULL);
  char name[16];
  snprintf(name, sizeof(name), "sdap_tun_wr%d", entity->tun.pdusession_id);
  threadCreate(&w->thread, sdap_tun_write_thread, w, name, -1, OAI_PRIORITY_RT_LOW);
  entity->writer = w;
}

void nr_sdap_tun_stop_writer(nr_sdap_entity_t *entity)
{
  nr_sdap_tun_writer_t *w = entity->writer;
  if (w == NULL)
    return;
  pthread_mutex_lock(&w->m);
  w->stop = true;
  pthread_cond_signal(&w->c);
  pthread_mutex_unlock(&w->m);
  pthread_join(w->thread, NULL);
  entity->writer = NULL;
  pthread_mutex_destroy(&w->m);
  pthread_cond_destroy(&w->c);
  free(w);
}

void nr_sdap_tun_write_dl(nr_sdap_entity_t *entity, pkt_t *sdu)
{
  nr_sdap_tun_writer_t *w = entity->writer;
  if (w == NULL) {
    write_tun(entity, sdu);
    return;
  }
  pthread_mutex_lock(&w->m);
  bool full = w->tail - w->head == WRITER_RING;
  if (!full) {
    w->ring[w->tail++ % WRITER_RING] = sdu;
    if (w->tail - w->head == 1)
      pthread_cond_signal(&w->c);
  } else {
    w->dropped++;
  }
  uint64_t dropped = w->dropped;
  pthread_mutex_unlock(&w->m);
  if (full) {
    pkt_free(sdu);
    if ((dropped & (dropped - 1)) == 0)
      LOG_W(SDAP, "UE %ld PDU session %d: TUN writer queue full, %lu DL packets dropped\n", entity->tun.ue_id, entity->tun.pdusession_id, dropped);
  }
}

/** @brief Stop a TUN reader thread and clear the handle
 * @note Does not close the TUN socket */
void nr_sdap_tun_stop_reader(pthread_t *thread)
{
  if (thread == NULL || *thread == 0)
    return; // nothing to do
  /* ESRCH: thread already exited (e.g. read returned after close on some OS) */
  int cancel_ret = pthread_cancel(*thread);
  AssertFatal(cancel_ret == 0 || cancel_ret == ESRCH, "pthread_cancel() failed: %d (%s)\n", cancel_ret, strerror(cancel_ret));
  int ret = pthread_join(*thread, NULL);
  AssertFatal(ret == 0, "pthread_join() failed: %d (%s)\n", ret, strerror(ret));
  *thread = 0;
  LOG_I(SDAP, "TUN reader stopped\n");
}

/** @brief Fill ifname[IFNAMSIZ] for the gNB default PDU-session TUN */
void nr_sdap_generate_gnb_tun_ifname(char *ifname, ue_id_t ue_id)
{
  DevAssert(ifname);
  const char *ifprefix = get_softmodem_params()->nsa ? "oaitun_gnb" : "oaitun_enb";
  tun_generate_ifname(ifname, ifprefix, ue_id - 1);
}

void start_sdap_tun_gnb_first_ue_default_pdu_session(ue_id_t ue_id, int pdu_session_id)
{
  nr_sdap_entity_t *entity = nr_sdap_get_entity(ue_id, pdu_session_id);
  DevAssert(entity != NULL);
  DevAssert(entity->tun.is_gnb);

  char ifname[IFNAMSIZ];
  nr_sdap_generate_gnb_tun_ifname(ifname, ue_id);
  entity->tun.sock = tuntap_alloc(IFF_TUN, ifname);
  tun_config(ifname, "10.0.1.1", NULL);
  nr_sdap_tun_start_reader(entity, &entity->pdusession_thread, "gnb_tun_read_thread");
}

/** @brief Listen on TUN while idle: notify NAS on first UL, then exit
 * Leave the SDU in the kernel TUN queue for the connected reader after UP restore */
static void *sdap_tun_idle_listener(void *arg)
{
  sdap_tun_idle_listener_arg_t *a = arg;
  DevAssert(a != NULL);
  DevAssert(a->sock >= 0);

  pthread_cleanup_push(sdap_tun_idle_listener_arg_free, a);

  while (1) {
    struct pollfd pfd = {.fd = a->sock, .events = POLLIN};
    int ret = poll(&pfd, 1, -1);
    if (ret == -1) {
      if (errno == EINTR)
        continue; // Retry: poll() was interrupted by a signal
      if (errno == EBADF) {
        LOG_I(SDAP, "Socket closed, exiting idle listener for UE %ld, PDU session %d\n", a->ue_id, a->pdu_session_id);
        break;
      }
      LOG_E(SDAP, "idle listener poll() failed: errno %d (%s)\n", errno, strerror(errno));
      break;
    }
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) { // TUN fd gone or invalid: stop listening
      LOG_I(SDAP, "Socket closed, exiting idle listener for UE %ld, PDU session %d\n", a->ue_id, a->pdu_session_id);
      break;
    }
    if (!(pfd.revents & POLLIN))
      continue; // No readable UL yet: keep waiting

    nr_sdap_notify_mo_ul_data(a->ue_id, a->pdu_session_id);
    LOG_D(SDAP, "UE %ld PDU session %d: idle UL pending -> NAS_MO_UL_DATA_IND, exit listener\n", a->ue_id, a->pdu_session_id);
    break;
  }
  pthread_cleanup_pop(1);
  return NULL;
}

/** @brief Start idle TUN listener for one PSI */
void nr_sdap_tun_start_idle_listener(ue_id_t ue_id, int pdu_session_id, int sock, pthread_t *thread)
{
  DevAssert(sock >= 0);
  DevAssert(thread != NULL);

  if (*thread != 0)
    return;

  char name[64];
  snprintf(name, sizeof(name), "ue_tun_idle_%ld_p%d", ue_id, pdu_session_id);

  sdap_tun_idle_listener_arg_t *a = calloc_or_fail(1, sizeof(*a));
  a->sock = sock;
  a->ue_id = ue_id;
  a->pdu_session_id = pdu_session_id;
  threadCreate(thread, sdap_tun_idle_listener, a, name, -1, OAI_PRIORITY_RT_LOW);
  LOG_I(SDAP, "UE %ld PDU session %d: TUN idle listener started\n", ue_id, pdu_session_id);
}
