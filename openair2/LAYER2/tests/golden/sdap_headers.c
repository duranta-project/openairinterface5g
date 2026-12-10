/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* the SDAP header structs of nr_sdap_entity.h, which is not C++ */

#include "sdap_headers.h"
#include "openair2/SDAP/nr_sdap/nr_sdap_entity.h"

void l2_sdap_dl_header(const uint8_t *pdu, int *rdi, int *rqi, int *qfi)
{
  const nr_sdap_dl_hdr_t *h = (const nr_sdap_dl_hdr_t *)pdu;
  *rdi = h->RDI;
  *rqi = h->RQI;
  *qfi = h->QFI;
}

void l2_sdap_ul_header(const uint8_t *pdu, int *dc, int *r, int *qfi)
{
  const nr_sdap_ul_hdr_t *h = (const nr_sdap_ul_hdr_t *)pdu;
  *dc = h->DC;
  *r = h->R;
  *qfi = h->QFI;
}

const int l2_sdap_hdr_length = SDAP_HDR_LENGTH;
const int l2_sdap_ul_data_pdu = SDAP_HDR_UL_DATA_PDU;
