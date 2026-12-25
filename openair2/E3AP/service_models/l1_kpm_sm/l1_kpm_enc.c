/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**
 * @file l1_kpm_enc.c
 * @brief Encoder for L1-KPM indications (ASN.1, JSON or Protobuf, selected at runtime).
 *
 * The payloads follow E3SM-L1-KPM version 1: the slot fields at the root, the
 * fields of the cell in cells[0]. The ASN.1 path assembles the PDU on the stack and
 * aliases the constant shm-name string into the OCTET STRING, so the indication hot
 * path allocates nothing; the JSON path builds a json-c object.
 */
#include "l1_kpm_enc.h"
#include "../../e3_log.h"
#include "l1_kpm_sm.h"
#include "l1_kpm_streams.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../e3_agent.h" /* e3_get_encoding() */
#include "E3SM_L1KPM-CellData.h"
#include "E3SM_L1KPM-Delivery.h"
#include "E3SM_L1KPM-Indication.h"
#include "E3SM_L1KPM-InlineInfo.h"
#include "E3SM_L1KPM-RanFunctionData.h"
#include "E3SM_L1KPM-SharedMemoryInfo.h"
#include "E3SM_L1KPM-ShmRef.h"
#include "E3SM_L1KPM-StreamDescriptor.h"
#include "aper_encoder.h"
#ifdef E3_SM_HAVE_JSON
#include <json-c/json.h>
#endif
#ifdef E3_SM_HAVE_PROTOBUF
#include "e3sm_l1_kpm.pb-c.h"
#endif

#define L1_KPM_SHM_NAME_LEN (sizeof(E3_RB_SHM_NAME) - 1u)

/* A RAN FUNCTION DATA IE with the 80 stream descriptors takes at most 8322
 * octets in APER (E3SM-L1-KPM clause 8.7.3). */
#define L1_KPM_RFD_MAX_BYTES 16384u

/* The identifiers this gNB can fill. The others are listed as "unavailable". */
static bool l1_kpm_stream_available(uint16_t id)
{
  switch (id) {
    case L1_KPM_TID_IQ_SAMPLES:
    case L1_KPM_TID_TIMESTAMP:
    case L1_KPM_TID_SFN:
    case L1_KPM_TID_SLOT:
    case L1_KPM_TID_CELL_ID:
    case L1_KPM_TID_N_RX_ANT:
    case L1_KPM_TID_VALID_SYMBOL_MASK:
      return true;
    default:
      return false;
  }
}

#ifdef E3_SM_HAVE_PROTOBUF
static int l1_kpm_enc_indication_protobuf(const e3_ran_buffers_slot_info_t *slot, uint8_t *out_buf, size_t out_buf_size);
#endif

int l1_kpm_enc_indication(const e3_ran_buffers_slot_info_t *slot, uint8_t *out_buf, size_t out_buf_size)
{
  if (!slot || !out_buf || out_buf_size == 0) {
    return -1;
  }

  if (e3_get_encoding() == E3_ENCODING_ASN1) {
    E3SM_L1KPM_ShmRef_t shm_ref;
    memset(&shm_ref, 0, sizeof(shm_ref));
    shm_ref.shmName.buf = (uint8_t *)E3_RB_SHM_NAME;
    shm_ref.shmName.size = (int)L1_KPM_SHM_NAME_LEN;
    shm_ref.bufferIndex = (long)slot->fh_buffer_index;
    shm_ref.writeIndex = (long)slot->fh_write_index;

    long cell_id_value = (long)slot->cell_id;
    long n_rx_ant_value = (long)slot->n_rx_ant;
    long valid_mask_value = (long)slot->valid_symbol_mask;
    E3SM_L1KPM_CellData_t cell;
    memset(&cell, 0, sizeof(cell));
    cell.cellId = &cell_id_value;
    cell.nRxAnt = &n_rx_ant_value;
    cell.iqSamples = &shm_ref;
    cell.validSymbolMask = &valid_mask_value;

    E3SM_L1KPM_CellData_t *cell_array[1] = {&cell};
    struct E3SM_L1KPM_Indication__cells cells;
    memset(&cells, 0, sizeof(cells));
    cells.list.array = cell_array;
    cells.list.count = 1;
    cells.list.size = 1;

    long timestamp_value = (long)slot->timestamp_ns;
    long sfn_value = (long)slot->sfn;
    long slot_value = (long)slot->slot;
    long n_cells_value = 1;
    E3SM_L1KPM_Indication_t pdu;
    memset(&pdu, 0, sizeof(pdu));
    pdu.timestamp = &timestamp_value;
    pdu.sfn = &sfn_value;
    pdu.slot = &slot_value;
    pdu.nCells = &n_cells_value;
    pdu.cells = &cells;

    asn_enc_rval_t encode_result = aper_encode_to_buffer(&asn_DEF_E3SM_L1KPM_Indication, NULL, &pdu, out_buf, out_buf_size);

    if (encode_result.encoded == -1) {
      return -1;
    }
    /* aper_encode_to_buffer returns BITS — ceiling-divide to bytes. */
    const size_t bytes = (size_t)((encode_result.encoded + 7) / 8);
    if (bytes > out_buf_size) {
      return -1;
    }
    return (int)bytes;
  } else if (e3_get_encoding() == E3_ENCODING_PROTOBUF) {
#ifdef E3_SM_HAVE_PROTOBUF
    return l1_kpm_enc_indication_protobuf(slot, out_buf, out_buf_size);
#else
    KPM_LOG_E("protobuf encoding not compiled in\n");
    return -1;
#endif
  } else {
#ifdef E3_SM_HAVE_JSON
    /* ATTRIBUTION: this JSON payload follows NVIDIA Aerial's public E3 message
     * schema v1.2.1 (indicationMessage.protocolData), Copyright (c) 2026 NVIDIA
     * CORPORATION & AFFILIATES, SPDX-License-Identifier: Apache-2.0. See
     *   https://github.com/NVIDIA/aerial-sample-apps (dapps/docs/e3_message_schemas.json)
     */
    struct json_object *root = json_object_new_object();
    struct json_object *cells = json_object_new_array();
    struct json_object *cell = json_object_new_object();
    struct json_object *iq = json_object_new_object();
    if (!root || !cells || !cell || !iq) {
      json_object_put(root);
      json_object_put(cells);
      json_object_put(cell);
      json_object_put(iq);
      return -1;
    }
    json_object_object_add(iq, "shm_name", json_object_new_string(E3_RB_SHM_NAME));
    json_object_object_add(iq, "fh_buffer_index", json_object_new_uint64(slot->fh_buffer_index));
    json_object_object_add(iq, "fh_write_index", json_object_new_uint64(slot->fh_write_index));
    json_object_object_add(cell, "cell_id", json_object_new_uint64(slot->cell_id));
    json_object_object_add(cell, "n_rx_ant", json_object_new_uint64(slot->n_rx_ant));
    json_object_object_add(cell, "valid_symbol_mask", json_object_new_uint64(slot->valid_symbol_mask));
    json_object_object_add(cell, "iq_samples", iq);
    json_object_array_add(cells, cell);
    json_object_object_add(root, "timestamp", json_object_new_uint64(slot->timestamp_ns));
    json_object_object_add(root, "sfn", json_object_new_uint64(slot->sfn));
    json_object_object_add(root, "slot", json_object_new_uint64(slot->slot));
    json_object_object_add(root, "n_cells", json_object_new_uint64(1));
    json_object_object_add(root, "cells", cells);

    /* NOSLASHESCAPE keeps the shm name as "/e3_ran_buffers": json-c escapes
     * '/' by default, which is valid JSON but changes the bytes a dApp sees. */
    size_t len = 0;
    const char *text = json_object_to_json_string_length(root, JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE, &len);
    if (!text || len >= out_buf_size) {
      json_object_put(root);
      return -1;
    }
    memcpy(out_buf, text, len);
    json_object_put(root);
    return (int)len;
#else
    KPM_LOG_E("JSON encoding not compiled in (json-c missing at build time)\n");
    return -1;
#endif
  }
}

#ifdef E3_SM_HAVE_PROTOBUF
static int l1_kpm_enc_indication_protobuf(const e3_ran_buffers_slot_info_t *slot, uint8_t *out_buf, size_t out_buf_size)
{
  E3sm__L1kpm__V1__L1KPMShmRef shm = E3SM__L1KPM__V1__L1_KPMSHM_REF__INIT;
  shm.has_shm_name = 1;
  shm.shm_name.data = (uint8_t *)E3_RB_SHM_NAME;
  shm.shm_name.len = L1_KPM_SHM_NAME_LEN;
  shm.has_buffer_index = 1;
  shm.buffer_index = slot->fh_buffer_index;
  shm.has_write_index = 1;
  shm.write_index = slot->fh_write_index;

  E3sm__L1kpm__V1__L1KPMCellData cell = E3SM__L1KPM__V1__L1_KPMCELL_DATA__INIT;
  cell.has_cell_id = 1;
  cell.cell_id = slot->cell_id;
  cell.has_n_rx_ant = 1;
  cell.n_rx_ant = slot->n_rx_ant;
  cell.iq_samples = &shm;
  cell.has_valid_symbol_mask = 1;
  cell.valid_symbol_mask = slot->valid_symbol_mask;

  E3sm__L1kpm__V1__L1KPMCellData *cells[1] = {&cell};
  E3sm__L1kpm__V1__L1KPMIndication pdu = E3SM__L1KPM__V1__L1_KPMINDICATION__INIT;
  pdu.has_timestamp = 1;
  pdu.timestamp = (int64_t)slot->timestamp_ns;
  pdu.has_sfn = 1;
  pdu.sfn = slot->sfn;
  pdu.has_slot = 1;
  pdu.slot = slot->slot;
  pdu.n_cells = 1;
  pdu.cells = cells;

  size_t sz = e3sm__l1kpm__v1__l1_kpmindication__get_packed_size(&pdu);
  if (sz > out_buf_size) {
    return -1;
  }
  e3sm__l1kpm__v1__l1_kpmindication__pack(&pdu, out_buf);
  return (int)sz;
}
#endif

/* ---- RAN function data ---- */

/* APER: one stream descriptor for each identifier of the specification. The
 * strings are constants, aliased into the OCTET STRINGs, so freeing the arrays is
 * all the cleanup there is. */
static int l1_kpm_enc_ran_function_data_asn1(const char *name,
                                             int version,
                                             const char *description,
                                             uint8_t **encoded_data,
                                             size_t *encoded_size)
{
  const size_t n = L1_KPM_NUM_STREAMS;
  E3SM_L1KPM_StreamDescriptor_t *descs = calloc(n, sizeof(*descs));
  E3SM_L1KPM_StreamDescriptor_t **ptrs = calloc(n, sizeof(*ptrs));
  E3SM_L1KPM_Delivery_t *deliveries = calloc(n, sizeof(*deliveries));
  E3SM_L1KPM_SharedMemoryInfo_t *shm_infos = calloc(n, sizeof(*shm_infos));
  E3SM_L1KPM_InlineInfo_t *inline_infos = calloc(n, sizeof(*inline_infos));
  uint8_t *buffer = malloc(L1_KPM_RFD_MAX_BYTES);
  int rc = -1;
  if (!descs || !ptrs || !deliveries || !shm_infos || !inline_infos || !buffer) {
    goto out;
  }

  for (size_t i = 0; i < n; ++i) {
    const l1_kpm_stream_def_t *def = &g_l1_kpm_streams[i];
    E3SM_L1KPM_StreamDescriptor_t *d = &descs[i];
    d->telemetryId = def->id;
    d->streamId.buf = (uint8_t *)def->stream_id;
    d->streamId.size = (int)strlen(def->stream_id);
    d->dataType.buf = (uint8_t *)def->data_type;
    d->dataType.size = (int)strlen(def->data_type);
    if (!l1_kpm_stream_available(def->id)) {
      d->status = E3SM_L1KPM_StreamStatus_unavailable;
    } else {
      d->status = E3SM_L1KPM_StreamStatus_available;
      E3SM_L1KPM_Delivery_t *delivery = &deliveries[i];
      if (def->id == L1_KPM_TID_IQ_SAMPLES) {
        E3SM_L1KPM_SharedMemoryInfo_t *shm = &shm_infos[i];
        shm->memoryKey.buf = (uint8_t *)E3_RB_SHM_NAME;
        shm->memoryKey.size = (int)L1_KPM_SHM_NAME_LEN;
        shm->memorySizeBytes = (long)E3_RB_FH_BUFFER_BYTES;
        shm->numRows = E3_RB_NUM_FH_ROWS;
        delivery->present = E3SM_L1KPM_Delivery_PR_sharedMemory;
        delivery->choice.sharedMemory = shm;
      } else {
        E3SM_L1KPM_InlineInfo_t *inl = &inline_infos[i];
        inl->keyword.buf = (uint8_t *)def->stream_id;
        inl->keyword.size = (int)strlen(def->stream_id);
        delivery->present = E3SM_L1KPM_Delivery_PR_protocolData;
        delivery->choice.protocolData = inl;
      }
      d->delivery = delivery;
    }
    ptrs[i] = d;
  }

  E3SM_L1KPM_RanFunctionData_t rf;
  memset(&rf, 0, sizeof(rf));
  rf.name.buf = (uint8_t *)name;
  rf.name.size = (int)strlen(name);
  rf.version = version;
  rf.description.buf = (uint8_t *)description;
  rf.description.size = (int)strlen(description);
  rf.streams.list.array = ptrs;
  rf.streams.list.count = (int)n;
  rf.streams.list.size = (int)n;

  asn_enc_rval_t r = aper_encode_to_buffer(&asn_DEF_E3SM_L1KPM_RanFunctionData, NULL, &rf, buffer, L1_KPM_RFD_MAX_BYTES);
  if (r.encoded == -1) {
    goto out;
  }
  *encoded_size = (size_t)((r.encoded + 7) / 8);
  *encoded_data = malloc(*encoded_size);
  if (!*encoded_data) {
    *encoded_size = 0;
    goto out;
  }
  memcpy(*encoded_data, buffer, *encoded_size);
  rc = 0;

out:
  free(descs);
  free(ptrs);
  free(deliveries);
  free(shm_infos);
  free(inline_infos);
  free(buffer);
  return rc;
}

#ifdef E3_SM_HAVE_JSON
/* JSON (also sent on a Protobuf session): the object of clause 8.6.3. */
static int l1_kpm_enc_ran_function_data_json(const char *name,
                                             int version,
                                             const char *description,
                                             uint8_t **encoded_data,
                                             size_t *encoded_size)
{
  struct json_object *root = json_object_new_object();
  struct json_object *streams = json_object_new_array();
  if (!root || !streams) {
    json_object_put(root);
    json_object_put(streams);
    return -1;
  }
  json_object_object_add(root, "name", json_object_new_string(name));
  json_object_object_add(root, "version", json_object_new_int(version));
  json_object_object_add(root, "description", json_object_new_string(description));

  for (size_t i = 0; i < L1_KPM_NUM_STREAMS; ++i) {
    const l1_kpm_stream_def_t *def = &g_l1_kpm_streams[i];
    const bool available = l1_kpm_stream_available(def->id);
    struct json_object *s = json_object_new_object();
    if (!s) {
      json_object_put(root);
      json_object_put(streams);
      return -1;
    }
    json_object_object_add(s, "telemetryIdentifier", json_object_new_int(def->id));
    json_object_object_add(s, "stream_id", json_object_new_string(def->stream_id));
    json_object_object_add(s, "data_type", json_object_new_string(def->data_type));
    json_object_object_add(s, "status", json_object_new_string(available ? "available" : "unavailable"));
    if (available) {
      struct json_object *delivery = json_object_new_object();
      if (def->id == L1_KPM_TID_IQ_SAMPLES) {
        struct json_object *info = json_object_new_object();
        json_object_object_add(info, "memory_key", json_object_new_string(E3_RB_SHM_NAME));
        json_object_object_add(info, "memory_size_bytes", json_object_new_uint64(E3_RB_FH_BUFFER_BYTES));
        json_object_object_add(info, "num_rows", json_object_new_int(E3_RB_NUM_FH_ROWS));
        json_object_object_add(delivery, "transport_type", json_object_new_string("shared_memory"));
        json_object_object_add(delivery, "shared_memory_info", info);
      } else {
        json_object_object_add(delivery, "transport_type", json_object_new_string("protocolData"));
        json_object_object_add(delivery, "keyword", json_object_new_string(def->stream_id));
      }
      json_object_object_add(s, "delivery_method", delivery);
    }
    json_object_array_add(streams, s);
  }
  json_object_object_add(root, "streams", streams);

  size_t len = 0;
  const char *text = json_object_to_json_string_length(root, JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOSLASHESCAPE, &len);
  if (!text) {
    json_object_put(root);
    return -1;
  }
  *encoded_data = malloc(len);
  if (!*encoded_data) {
    json_object_put(root);
    return -1;
  }
  memcpy(*encoded_data, text, len);
  *encoded_size = len;
  json_object_put(root);
  return 0;
}
#endif

int l1_kpm_enc_ran_function_data(const char *name,
                                 int version,
                                 const char *description,
                                 uint8_t **encoded_data,
                                 size_t *encoded_size)
{
  if (!name || !description || !encoded_data || !encoded_size) {
    return -1;
  }
  *encoded_data = NULL;
  *encoded_size = 0;

  if (e3_get_encoding() == E3_ENCODING_ASN1) {
    return l1_kpm_enc_ran_function_data_asn1(name, version, description, encoded_data, encoded_size);
  }
#ifdef E3_SM_HAVE_JSON
  return l1_kpm_enc_ran_function_data_json(name, version, description, encoded_data, encoded_size);
#else
  KPM_LOG_E("JSON encoding not compiled in (json-c missing at build time)\n");
  return -1;
#endif
}
