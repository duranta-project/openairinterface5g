/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "PHY/NR_TRANSPORT/nr_transport_proto.h"
#include "PHY/CODING/nrSmallBlock/nr_small_block_defs.h"
#include "PHY/NR_TRANSPORT/nr_ulsch.h"
#include "PHY/nr_phy_common/inc/nr_phy_common.h"

typedef struct {
  uint64_t payload;
  int crc_result; // 0 = pass 1 = fail 2 = not present
} nr_uci_decoder_result_t;

// Value of a CSI part 1 field: bit k of the decoded payload is a_k, the first bit of a field is its MSB
static uint32_t csi_part1_field(uint64_t payload, int offset, int size)
{
  uint32_t v = 0;
  for (int i = 0; i < size; i++)
    v = (v << 1) | ((payload >> (offset + i)) & 1);
  return v;
}

// Size of each CSI part 2 entry from decoded CSI part 1 (SCF 222.10 UCI part 1 to part 2 correspondence)
static bool csi_part2_size_lookup(uint64_t csi1_payload,
                                  int csi1_len,
                                  const nfapi_nr_uci_p1top2_maps_v7 *p1p2_map,
                                  const nfapi_nr_uci_config_t *uci_cfg,
                                  uint16_t part2_bits[NFAPI_NR_MAX_NUM_UCI_PART2])
{
  if (p1p2_map->num_part2s == 0) {
    LOG_E(NR_PHY, "Dynamic CSI part 2 size without UCI part 1 to part 2 correspondence\n");
    return false;
  }
  if (p1p2_map->num_part2s > NFAPI_NR_MAX_NUM_UCI_PART2) {
    LOG_E(NR_PHY, "Number of CSI part 2 entries %d exceeds maximum %d\n", p1p2_map->num_part2s, NFAPI_NR_MAX_NUM_UCI_PART2);
    return false;
  }
  for (int i = 0; i < p1p2_map->num_part2s; i++) {
    const nfapi_nr_uci_part1_to_part2_t *p = &p1p2_map->p1top2[i];
    if (p->part2_size_map_index >= uci_cfg->num_uci2_maps) {
      LOG_E(NR_PHY, "CSI part 2 map index %d out of range (%d maps)\n", p->part2_size_map_index, uci_cfg->num_uci2_maps);
      return false;
    }
    const nfapi_nr_uci_part2_map_t *m = &uci_cfg->uci2_maps[p->part2_size_map_index];
    // the PDU parameters must describe the same index layout as the map
    if (p->num_part1_params != m->num_part1_params) {
      LOG_E(NR_PHY,
            "CSI part 2 entry %d: %d part 1 parameters, map %d expects %d\n",
            i,
            p->num_part1_params,
            p->part2_size_map_index,
            m->num_part1_params);
      return false;
    }
    uint32_t idx = 0;
    for (int j = 0; j < p->num_part1_params; j++) {
      if (p->param_sizes[j] != m->sizes_part1_params[j]) {
        LOG_E(NR_PHY,
              "CSI part 2 entry %d: part 1 parameter %d size %d, map %d expects %d\n",
              i,
              j,
              p->param_sizes[j],
              p->part2_size_map_index,
              m->sizes_part1_params[j]);
        return false;
      }
      if (p->param_offsets[j] + p->param_sizes[j] > csi1_len) {
        LOG_E(NR_PHY,
              "CSI part 2 entry %d: part 1 parameter %d (offset %d, size %d) exceeds CSI part 1 length %d\n",
              i,
              j,
              p->param_offsets[j],
              p->param_sizes[j],
              csi1_len);
        return false;
      }
      idx = (idx << p->param_sizes[j]) | csi_part1_field(csi1_payload, p->param_offsets[j], p->param_sizes[j]);
    }
    part2_bits[i] = m->map[idx]; // idx < 2^(sum of sizes) since sizes match the map
  }
  return true;
}

// CSI part 2 size from decoded CSI part 1, or -1 if it can't be determined
static int nr_get_csi_part2_size(uint64_t csi1_payload,
                                 const nfapi_nr_pusch_pdu_t *pusch_pdu,
                                 const nfapi_nr_uci_config_t *uci_cfg,
                                 const NR_gNB_PUSCH *pusch)
{
  const nfapi_nr_uci_p1top2_maps_v7 *p1p2_map = &pusch_pdu->bc_ext_v7.uci_p1top2_map;
  uint16_t part2_bits[NFAPI_NR_MAX_NUM_UCI_PART2] = {0};
  if (!csi_part2_size_lookup(csi1_payload, pusch_pdu->pusch_uci.csi_part1_bit_length, p1p2_map, uci_cfg, part2_bits))
    return -1;
  uint32_t O = 0;
  for (int i = 0; i < p1p2_map->num_part2s; i++)
    O += part2_bits[i];

  // CSI part 2 omission (TS 38.214 5.2.3) is not supported: the UE would omit part of CSI part 2
  // if its uncapped coded size exceeds the alpha budget (TS 38.212 6.3.2.4.1.3)
  const rate_match_info_uci_t *uci_info = &pusch->uci_info;
  const nr_csip2_dynamic_t *csip2_info = &pusch->csip2_info;
  const double beta = get_beta_offset_csi(pusch_pdu->pusch_uci.beta_offset_csi2);
  const double alpha = get_alpha_scaling_value(pusch_pdu->pusch_uci.alpha_scaling);
  const uint32_t sub = uci_info->Q_dash_CSI1 + (uci_info->O_ack > 2 ? uci_info->Q_dash_ACK : 0);
  const int64_t cap = (int64_t)ceil(alpha * csip2_info->s1) - sub;
  if (O > 0 && get_Qd_first_term(O, beta, csip2_info->sumKr, csip2_info->s1) > cap) {
    LOG_E(NR_PHY, "CSI part 2 (%u bits) exceeds the alpha budget: omission not supported\n", O);
    return -1;
  }
  if (O > 64) { // limit of uci_on_pusch_decoded_helper() payload
    LOG_E(NR_PHY, "CSI part 2 size %u not supported\n", O);
    return -1;
  }
  return O;
}

/*
 * Unpacks the first n_bits bits of a UCI payload held in a 64-bit integer into a byte array, LSB first:
 *   out[0] = bits 0..7, out[1] = bits 8..15, ...
 * In the last byte only the valid bits are kept, the unused upper bits are left as 0.
 *
 * in:      payload word, bit 0 = first UCI bit of this field
 *          on return it is shifted right by exactly n_bits, so the bits left in it are the ones
 *          following this field (callers decoding several fields packed in one word rely on this)
 * out:     output buffer of n_bytes bytes
 */
void set_uci_payload(uint64_t *in, int n_bits, int n_bytes, uint8_t *out, int frame, int slot)
{
  AssertFatal(n_bits >= 1 && n_bits <= 64, "n_bits out of range: %d\n", n_bits);
  for (int i = 0; i < n_bytes; i++) {
    if (i == n_bytes - 1) {
      // last byte: may be partially filled, keep only the remaining valid bits
      int bit_left = n_bits - (i * 8);  // remaining bits, 1–8 on last iteration
      uint8_t mask = (bit_left == 8) ? 0xFF : (uint8_t)((1u << bit_left) - 1);
      out[i] = (uint8_t)(*in & mask);
      *in >>= bit_left;  // shift only the remaining bits on last iteration
    } else {
      // full byte: take the 8 least significant bits, then drop them
      out[i] = (uint8_t)(*in & 0xFF);
      *in >>= 8;
    }
    LOG_D(NR_PHY, "[UCI] %d.%d payload byte[%d] = 0x%02x\n", frame, slot, i, out[i]);
  }
}

/*
 * y_valid: for 1-bit UCI, the LLRs at y placeholder positions (TS 38.212 Table 5.3.3.1-1)
 * are unscrambled with the sequence of the previous bit (TS 38.211 6.3.1.1) and can be
 * combined with c0. The demultiplexing does this for HARQ-ACK only. It can't be easily done for
 * a dynamic CSI part 2, whose size is unknown when the LLRs are unscrambled. CSI part 1 is
 * never 1 bit, and a 1-bit static CSI part 2 is not expected, so this is not handled there.
 */
static nr_uci_decoder_result_t uci_on_pusch_decoded_helper(const int16_t *llrs, int n_bits, int E, int Qm, bool y_valid)
{
  nr_uci_decoder_result_t res = {0};
  if (n_bits > 11) {
    // Polar decoding
    AssertFatal(n_bits <= 64, "Polar decoded seems to be capped to 64 bits\n");
    int decoderState = polar_decoder_int16(llrs, &res.payload, 0, NR_POLAR_UCI_PUSCH_MESSAGE_TYPE, n_bits, E);
    res.payload = reverse_bits(res.payload, n_bits);
    res.crc_result = decoderState > 0;
  } else {
    int N = n_bits == 1 ? Qm : (n_bits == 2 ? 3 * Qm : 32); // 5.3.3 of 38.212
    int8_t decoder_input[N];
    nr_rate_matching_smallcodeblock_rx(llrs, E, N, decoder_input);
    // when y placeholder LLRs are not unscrambled with the previous bit's sequence: don't combine them with c0
    if (n_bits == 1 && Qm > 1 && !y_valid)
      decoder_input[1] = 0;
    res.crc_result = 2;
    if (n_bits > 2)
      res.payload = decodeSmallBlock(decoder_input, n_bits);
    else
      res.payload = decode_1_2_uci_bit(decoder_input, n_bits, Qm);
  }
  return res;
}

void nr_uci_decoding(PHY_VARS_gNB *phy_vars_gNB, nfapi_nr_uci_indication_t *uci_ind, int nb_pusch, const int *ULSCH_ids, int sfn, int slot)
{
  for (uint8_t pusch_id = 0; pusch_id < nb_pusch; pusch_id++) {
    uint8_t ULSCH_id = ULSCH_ids[pusch_id];
    NR_gNB_ULSCH_t *ulsch = &phy_vars_gNB->ulsch[ULSCH_id];
    nfapi_nr_pusch_pdu_t *pusch_pdu = &ulsch->harq_process->ulsch_pdu;
    if (!(pusch_pdu->pdu_bit_map & PUSCH_PDU_BITMAP_PUSCH_UCI))
      continue;
    nfapi_nr_pusch_uci_t *pusch_uci = &pusch_pdu->pusch_uci;
    NR_gNB_PUSCH *pusch = &phy_vars_gNB->pusch_vars[ULSCH_id];
    uci_ind->sfn = sfn;
    uci_ind->slot = slot;
    nfapi_nr_uci_t *uci = uci_ind->uci_list + uci_ind->num_ucis;
    uci->pdu_type = NFAPI_NR_UCI_PUSCH_PDU_TYPE;
    uci->pdu_size = sizeof(nfapi_nr_uci_pusch_pdu_t);
    nfapi_nr_uci_pusch_pdu_t *pusch_ind = &uci->pusch_pdu;
    pusch_ind->handle = pusch_pdu->handle;
    pusch_ind->rnti = pusch_pdu->rnti;
    pusch_ind->ul_cqi = get_pusch_cqi(pusch, sfn, slot);
    pusch_ind->timing_advance = get_pusch_ta(phy_vars_gNB, get_phy_stats(phy_vars_gNB, ulsch->rnti), pusch, sfn, slot);
    pusch_ind->rssi = pusch->DTX ? 0 : get_pusch_rssi(pusch, pusch_pdu->param_v4.numSpatialStreamIndices);
    pusch_ind->pduBitmap = 0;
    int bytes = 0;
    if (pusch_uci->harq_ack_bit_length > 0) {
      pusch_ind->pduBitmap |= 2; // Bit 1: HARQ
      nr_uci_decoder_result_t ack_res = uci_on_pusch_decoded_helper(pusch->ack_llrs,
                                                                    pusch_uci->harq_ack_bit_length,
                                                                    pusch->uci_info.E_uci_ACK_actual,
                                                                    pusch_pdu->qam_mod_order,
                                                                    true);
      pusch_ind->harq.harq_crc = ack_res.crc_result;
      pusch_ind->harq.harq_bit_len = pusch_uci->harq_ack_bit_length;
      bytes = (pusch_uci->harq_ack_bit_length + 7) / 8;
      set_uci_payload(&ack_res.payload, pusch_uci->harq_ack_bit_length, bytes, pusch_ind->harq.harq_payload, sfn, slot);
    }
    int csi2_bits = pusch_uci->csi_part2_bit_length == NFAPI_NR_DYNAMIC_CSI_PART2 ? 0 : pusch_uci->csi_part2_bit_length;
    bool csi2_failed = false;
    if (pusch_uci->csi_part1_bit_length > 0) {
      pusch_ind->pduBitmap |= 4; // Bit 2: CSI Part 1
      nr_uci_decoder_result_t csi1_res = uci_on_pusch_decoded_helper(pusch->csi1_llrs,
                                                                     pusch_uci->csi_part1_bit_length,
                                                                     pusch->uci_info.E_uci_CSI1,
                                                                     pusch_pdu->qam_mod_order,
                                                                     false);
      // set_uci_payload() shifts the payload out, keep it for the CSI part 2 size
      const uint64_t csi1_payload = csi1_res.payload;
      pusch_ind->csi_part1.csi_part1_crc = csi1_res.crc_result;
      pusch_ind->csi_part1.csi_part1_bit_len = pusch_uci->csi_part1_bit_length;
      bytes = (pusch_uci->csi_part1_bit_length + 7) / 8;
      set_uci_payload(&csi1_res.payload, pusch_uci->csi_part1_bit_length, bytes, pusch_ind->csi_part1.csi_part1_payload, sfn, slot);

      if (pusch_uci->csi_part2_bit_length == NFAPI_NR_DYNAMIC_CSI_PART2) {
        // CSI part 1 CRC failure: CSI part 2 size unknown
        int o2 = csi1_res.crc_result == 1 ? -1
                                          : nr_get_csi_part2_size(csi1_payload,
                                                                  pusch_pdu,
                                                                  &phy_vars_gNB->gNB_config.uci_config,
                                                                  pusch);
        if (o2 < 0) {
          csi2_failed = true;
        } else {
          nr_pusch_csi2_late_demux(pusch, pusch_pdu, o2, phy_vars_gNB->frame_parms.symbols_per_slot);
          csi2_bits = o2;
        }
      }
    }
    if (csi2_failed) {
      pusch_ind->pduBitmap |= 8; // Bit 3: CSI Part 2
      pusch_ind->csi_part2.csi_part2_crc = 1;
      pusch_ind->csi_part2.csi_part2_bit_len = 0;
    } else if (csi2_bits > 0) {
      pusch_ind->pduBitmap |= 8; // Bit 3: CSI Part 2
      nr_uci_decoder_result_t csi2_res = uci_on_pusch_decoded_helper(pusch->csi2_llrs,
                                                                     csi2_bits,
                                                                     pusch->uci_info.E_uci_CSI2,
                                                                     pusch_pdu->qam_mod_order,
                                                                     false);
      pusch_ind->csi_part2.csi_part2_crc = csi2_res.crc_result;
      pusch_ind->csi_part2.csi_part2_bit_len = csi2_bits;
      bytes = (csi2_bits + 7) / 8;
      set_uci_payload(&csi2_res.payload, csi2_bits, bytes, pusch_ind->csi_part2.csi_part2_payload, sfn, slot);
    }
    uci_ind->num_ucis += 1;
  }
}
