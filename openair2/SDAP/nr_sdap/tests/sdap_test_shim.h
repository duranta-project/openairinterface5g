/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* C side of test_nr_sdap: the SDAP entity header is C only (_Atomic), so the
 * test reaches the entity, and the stubbed PDCP/GTP-U, through this shim. */

#ifndef SDAP_TEST_SHIM_H
#define SDAP_TEST_SHIM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* one DRB of a PDU session, as RRC configures it in SDAP-Config (TS 38.331) */
typedef struct {
  int drb_id;
  bool hdr_ul;
  bool hdr_dl;
  bool default_drb;
  const uint8_t *qfis;
  int num_qfis;
} shim_drb_t;

void shim_init(void);

/* RRC SDAP-Config through nr_sdap_get_config() and nr_sdap_addmod_entity() */
void shim_add_drb(bool is_gnb, uint64_t ue_id, int pdusession_id, const shim_drb_t *drb);
void shim_delete_ue(uint64_t ue_id);

/* stored QoS flow to DRB mapping rule for qfi: DRB id, 0 when none */
int shim_rule_drb(uint64_t ue_id, int pdusession_id, uint8_t qfi);
/* DRB the entity maps qfi to (rule, else default DRB): DRB id, -1 when none */
int shim_map_drb(uint64_t ue_id, int pdusession_id, uint8_t qfi);

void shim_tun_bind(uint64_t ue_id, int pdusession_id, int fd, int qfi);
/* one pass of the TUN UL reader: false when it would stop */
bool shim_tun_read_ul(uint64_t ue_id, int pdusession_id);

/* UE: Authorized QoS rule with one UL filter on the IPv4 remote (destination) address */
void shim_qos_rule_ipv4_remote(uint64_t ue_id, int pdusession_id, uint8_t rule_id, uint8_t qfi, uint32_t addr_be);

bool shim_data_req(uint64_t ue_id, int pdusession_id, const uint8_t *buf, int size, uint8_t qfi, bool rqi);
/* starts or stops the DL TUN writer thread of the entity */
void shim_tun_writer(uint64_t ue_id, int pdusession_id, bool start);
void shim_data_ind(bool is_gnb, uint64_t ue_id, int pdusession_id, int drb_id, const uint8_t *buf, int size);

/* header layout as the SDAP code builds it (TS 37.324 6.2.2, 6.2.3) */
uint8_t shim_dl_hdr(uint8_t qfi, bool rqi, bool rdi);
uint8_t shim_ul_hdr(uint8_t qfi, bool dc);
uint8_t shim_ctrl_pdu(uint8_t qfi);
void shim_parse_dl_hdr(uint8_t byte, uint8_t *qfi, bool *rqi, bool *rdi);
void shim_parse_ul_hdr(uint8_t byte, uint8_t *qfi, bool *r, bool *dc);

/* defined by the test: what SDAP handed to PDCP and to GTP-U */
void test_on_pdcp(uint64_t ue_id, int drb_id, const uint8_t *buf, int size);
void test_on_gtp(uint64_t ue_id, int pdusession_id, int qfi, const uint8_t *buf, int size);
extern bool test_pdcp_accept;
/* headroom left and whether it was borrowed, of the last packet given to nr_pdcp_data_req_drb_pkt() */
extern int test_pdcp_headroom;
extern bool test_pdcp_borrowed;

#ifdef __cplusplus
}
#endif

#endif
