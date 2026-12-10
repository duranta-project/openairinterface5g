/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef L2_SDAP_HEADERS_H
#define L2_SDAP_HEADERS_H

#include <stdint.h>

void l2_sdap_dl_header(const uint8_t *pdu, int *rdi, int *rqi, int *qfi);
void l2_sdap_ul_header(const uint8_t *pdu, int *dc, int *r, int *qfi);
extern const int l2_sdap_hdr_length;
extern const int l2_sdap_ul_data_pdu;

#endif
