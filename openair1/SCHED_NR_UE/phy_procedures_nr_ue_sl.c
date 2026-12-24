/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE

#include "PHY/defs_nr_UE.h"
#include <openair1/PHY/TOOLS/phy_scope_interface.h>
#include "common/utils/LOG/log.h"
#include "utils/nr/nr_common.h"
#include "UTIL/OPT/opt.h"
#include "intertask_interface.h"
#include "T.h"
#include "PHY/MODULATION/modulation_UE.h"
#include "PHY/NR_UE_ESTIMATION/nr_estimation.h"
#include "PHY/NR_UE_TRANSPORT/nr_transport_proto_ue.h"
#include "PHY/CODING/nrPolar_tools/nr_polar_psbch_defs.h"
#include "openair1/PHY/nr_phy_common/inc/nr_phy_common.h"
#include "executables/nr-uesoftmodem.h"

void nr_fill_sl_rx_indication(sl_nr_rx_indication_t *rx_ind,
                              uint8_t pdu_type,
                              PHY_VARS_NR_UE *ue,
                              uint16_t n_pdus,
                              void *typeSpecific,
                              uint16_t rx_slss_id)
{
  if (n_pdus > 1) {
    LOG_E(NR_PHY, "In %s: multiple number of SL PDUs not supported yet...\n", __FUNCTION__);
  }

  sl_nr_ue_phy_params_t *sl_phy_params = &ue->sl->phy;

  switch (pdu_type) {
    case SL_NR_RX_PDU_TYPE_SLSCH:
    case SL_NR_RX_PDU_TYPE_SLSCH_PSFCH: {
      const sl_nr_slsch_pdu_t *rx_slsch = &rx_ind->rx_indication_body[n_pdus - 1].rx_slsch_pdu;
      if (rx_slsch->ack_nack)
        ue->sl->phy.pssch.rx_ok++;
      else {
        LOG_D(NR_MAC, "%4d.%2d Received Incorrect SLSCH (NACK)\n", rx_ind->sfn, rx_ind->slot);
        ue->sl->phy.pssch.rx_errors[0]++;
      }
    } break;
    case FAPI_NR_RX_PDU_TYPE_SSB: {
      sl_nr_ssb_pdu_t *ssb_pdu = &rx_ind->rx_indication_body[n_pdus - 1].ssb_pdu;
      if (typeSpecific) {
        uint8_t *psbch_decoded_output = (uint8_t *)typeSpecific;
        memcpy(ssb_pdu->psbch_payload, psbch_decoded_output, 4); // 4 bytes of PSBCH payload bytes
        ssb_pdu->rsrp_dbm = sl_phy_params->psbch.rsrp_dBm_per_RE;
        ssb_pdu->rx_slss_id = rx_slss_id;
        ssb_pdu->decode_status = true;
        LOG_D(NR_PHY,
              "SL-IND: SSB to MAC. rsrp:%d, slssid:%d, payload:%x\n",
              ssb_pdu->rsrp_dbm,
              ssb_pdu->rx_slss_id,
              *((uint32_t *)(ssb_pdu->psbch_payload)));
      } else
        ssb_pdu->decode_status = false;
    } break;
    default:
      break;
  }

  rx_ind->rx_indication_body[n_pdus - 1].pdu_type = pdu_type;
  rx_ind->number_pdus = n_pdus;
}

// TS 38.331 section 6.3.5, SL-ResourcePool: at most 27 subchannels and a PSFCH period of 4.
#define PSFCH_MAX_RESULTS (4 * 27)

static sl_nr_psfch_pdu_t nr_decode_psfch(PHY_VARS_NR_UE *ue,
                                         const UE_nr_rxtx_proc_t *proc,
                                         nr_phy_data_t *phy_data,
                                         c16_t rxdataF[][ue->sl->phy.sl_frame_params.samples_per_slot_wCP],
                                         sl_nr_psfch_result_t *results)
{
  NR_DL_FRAME_PARMS *fp = &ue->sl->phy.sl_frame_params;
  AssertFatal(phy_data->num_psfch_pdus <= PSFCH_MAX_RESULTS, "Too many PSFCH results: %u\n", phy_data->num_psfch_pdus);
  sl_nr_psfch_pdu_t rx_psfch = {.num_results = phy_data->num_psfch_pdus, .results = results};
  bool symbol_demodulated[NR_SYMBOLS_PER_SLOT] = {false};

  LOG_D(NR_PHY,
        "%4d.%2d PSFCH RX: processing %u HARQ feedback resource(s)\n",
        proc->frame_rx,
        proc->nr_slot_rx,
        rx_psfch.num_results);
  for (int k = 0; k < rx_psfch.num_results; k++) {
    sl_nr_tx_rx_config_psfch_pdu_t *psfch_pdu = &phy_data->psfch_pdu_list[k];
    if (!symbol_demodulated[psfch_pdu->start_symbol_index]) {
    nr_slot_fep(ue,
                fp,
                proc->frame_rx,
                proc->nr_slot_rx,
                psfch_pdu->start_symbol_index,
                rxdataF,
                link_type_sl,
                0,
                ue->common_vars.rxdata);
      symbol_demodulated[psfch_pdu->start_symbol_index] = true;
    }
    const int guard_symbol = psfch_pdu->start_symbol_index + psfch_pdu->nr_of_symbols;
    if (guard_symbol < fp->symbols_per_slot && !symbol_demodulated[guard_symbol]) {
      nr_slot_fep(ue, fp, proc->frame_rx, proc->nr_slot_rx, guard_symbol, rxdataF, link_type_sl, 0, ue->common_vars.rxdata);
      symbol_demodulated[guard_symbol] = true;
    }
    sl_nr_psfch_result_t *result = &rx_psfch.results[k];
    result->peer_id = psfch_pdu->peer_id;
    result->harq_pid = psfch_pdu->harq_pid;
    result->ack_nack = nr_ue_decode_psfch0(ue, proc->frame_rx, proc->nr_slot_rx, fp->samples_per_slot_wCP, rxdataF, psfch_pdu);
    LOG_D(NR_PHY,
          "%4d.%2d PSFCH[%d]: peer=%u HARQ=%u decoded=%d (0=ACK, 1=NACK)\n",
          proc->frame_rx,
          proc->nr_slot_rx,
          k,
          result->peer_id,
          result->harq_pid,
          result->ack_nack);
  }

  return rx_psfch;
}

static void nr_indicate_psfch(PHY_VARS_NR_UE *ue,
                              const UE_nr_rxtx_proc_t *proc,
                              nr_phy_data_t *phy_data,
                              const sl_nr_psfch_pdu_t *rx_psfch)
{
  sl_nr_rx_indication_t rx_indication = {.sfn = proc->frame_rx, .slot = proc->nr_slot_rx, .number_pdus = 1};
  rx_indication.rx_indication_body[0].pdu_type = SL_NR_RX_PDU_TYPE_PSFCH;
  rx_indication.rx_indication_body[0].rx_psfch_pdu = *rx_psfch;
  nr_sidelink_indication_t sl_indication = {.module_id = ue->Mod_id,
                                            .hfn_rx = proc->hfn_rx,
                                            .frame_rx = proc->frame_rx,
                                            .slot_rx = proc->nr_slot_rx,
                                            .hfn_tx = proc->hfn_tx,
                                            .frame_tx = proc->frame_tx,
                                            .slot_tx = proc->nr_slot_tx,
                                            .slot_type = SIDELINK_SLOT_TYPE_RX,
                                            .rx_ind = &rx_indication,
                                            .phy_data = phy_data};
  if (ue->if_inst && ue->if_inst->sl_indication)
    ue->if_inst->sl_indication(&sl_indication);
}

extern int dmrs_pscch_mask[2];

static void nr_psbch_symbol_process(PHY_VARS_NR_UE *ue,
                                    const UE_nr_rxtx_proc_t *proc,
                                    const int symbol,
                                    const c16_t rxdataF[][ue->frame_parms.ofdm_symbol_size],
                                    uint8_t *log2_maxh,
                                    int *psbch_e_rx_offset,
                                    int16_t psbch_e_rx[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2],
                                    int16_t psbch_unClipped[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2],
                                    c16_t dl_ch_estimates_time[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size])
{
  sl_nr_ue_phy_params_t *sl_phy_params = &ue->sl->phy;
  NR_DL_FRAME_PARMS *fp = &sl_phy_params->sl_frame_params;
  int slss_id = sl_phy_params->sl_config.sl_sync_source.rx_slss_id;

  __attribute__((aligned(32))) c16_t dl_ch_estimates[fp->nb_antennas_rx][fp->ofdm_symbol_size];
  start_meas(&sl_phy_params->channel_estimation_stats);
  for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
    nr_pbch_channel_estimation(fp,
                               &ue->sl->phy,
                               dl_ch_estimates[aarx],
                               proc,
                               symbol,
                               0,
                               0,
                               fp->ssb_start_subcarrier,
                               rxdataF[aarx],
                               true,
                               slss_id);
    if (symbol == 12) {
      freq2time(ue->frame_parms.ofdm_symbol_size, (int16_t *)&dl_ch_estimates[aarx], (int16_t *)&dl_ch_estimates_time[aarx]);
    }
  }
  stop_meas(&sl_phy_params->channel_estimation_stats);

  if (symbol == 12)
    UEscopeCopy(ue,
                psbchDlChEstimateTime,
                (void *)dl_ch_estimates_time,
                sizeof(c16_t),
                fp->nb_antennas_rx,
                fp->ofdm_symbol_size,
                0);

  nr_generate_psbch_llr(fp, rxdataF, dl_ch_estimates, symbol, log2_maxh, psbch_e_rx_offset, psbch_e_rx, psbch_unClipped);

  ue->adjust_rxgain = nr_sl_psbch_rsrp_measurements(ue, sl_phy_params, fp, symbol, rxdataF, false);
}

static unsigned int get_psbch_symbol_bitmap(const int num_symbols)
{
  unsigned int b = 0;
  for (int s = 0; s < num_symbols;) {
    b |= (0x1 << s);
    s = (s == 0) ? 5 : s + 1;
  }
  return b;
}

static bool is_psbch_symbol(const unsigned bitmap, const unsigned int symbol)
{
  return ((bitmap >> symbol) & 1U) != 0;
}

static int nr_psbch_process(PHY_VARS_NR_UE *ue,
                            nr_phy_data_t *phy_data,
                            const UE_nr_rxtx_proc_t *proc,
                            const int symbol,
                            const c16_t rxdataF[][ue->frame_parms.ofdm_symbol_size],
                            uint8_t *log2_maxh,
                            int *psbch_e_rx_offset,
                            int16_t psbch_e_rx[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2],
                            int16_t psbch_unClipped[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2],
                            c16_t dl_ch_estimates_time[ue->frame_parms.nb_antennas_rx][ue->frame_parms.ofdm_symbol_size])
{
  sl_nr_ue_phy_params_t *sl_phy_params = &ue->sl->phy;
  NR_DL_FRAME_PARMS *fp = &sl_phy_params->sl_frame_params;
  const unsigned int numsymb = (fp->Ncp) ? SL_NR_NUM_SYMBOLS_SSB_EXT_CP : SL_NR_NUM_SYMBOLS_SSB_NORMAL_CP;
  const unsigned int symbol_bitmap = get_psbch_symbol_bitmap(numsymb);
  if (!is_psbch_symbol(symbol_bitmap, symbol)) {
    return INT_MAX;
  }

  const unsigned int last_symbol = numsymb - 1;
  int sampleShift = INT_MAX;

  nr_psbch_symbol_process(
      ue, proc, symbol, rxdataF, log2_maxh, psbch_e_rx_offset, psbch_e_rx, psbch_unClipped, dl_ch_estimates_time);

  if (symbol == last_symbol) {
    const int slss_id = sl_phy_params->sl_config.sl_sync_source.rx_slss_id;
    uint8_t decoded_pdu[4] = {0};
    const int psbchSuccess = nr_psbch_decode(ue, psbch_e_rx, proc, *psbch_e_rx_offset, slss_id, phy_data, decoded_pdu);

    /* SV: Is this needed? */
    if (ue->no_timing_correction == 0 && psbchSuccess == 0) {
      LOG_D(NR_PHY, "start adjust sync slot = %d no timing %d\n", proc->nr_slot_rx, ue->no_timing_correction);
      sampleShift = nr_adjust_synch_ue(fp, ue, dl_ch_estimates_time, proc->frame_rx, proc->nr_slot_rx, 16384);
    }
  }

  UEscopeCopy(ue, psbchRxdataF_comp, psbch_unClipped, sizeof(c16_t), fp->nb_antennas_rx, *psbch_e_rx_offset / 2, 0);
  UEscopeCopy(ue, psbchLlr, psbch_e_rx, sizeof(int16_t), fp->nb_antennas_rx, *psbch_e_rx_offset, 0);

  return sampleShift;
}


extern int dmrs_pscch_mask[2];

int nr_slsch_procedures(PHY_VARS_NR_UE *ue,
                        int frame_rx,
                        int slot_rx,
                        const UE_nr_rxtx_proc_t *proc,
                        nr_phy_data_t *phy_data,
                        bool dtx,
                        const sl_nr_psfch_pdu_t *rx_psfch) {


  sl_nr_rx_config_pssch_pdu_t *slsch_pdu = &phy_data->nr_sl_pssch_pdu;
    sl_nr_rx_config_pssch_sci_pdu_t *pssch_pdu = &phy_data->nr_sl_pssch_sci_pdu;

  if (slsch_pdu->harq_pid >= ue->sl->max_nb_slsch) {
    LOG_W(NR_PHY, "Ignoring SLSCH with out-of-range sidelink process ID %u\n", slsch_pdu->harq_pid);
    return 0;
  }

  const int SLSCH_id = slsch_pdu->harq_pid;
  nr_slsch_rx_t *slsch = &ue->sl->slsch[SLSCH_id];
  if (!slsch->active || slsch->frame != frame_rx || slsch->slot != slot_rx)
    return 0;
  int harq_pid = slsch_pdu->harq_pid;
  uint16_t nb_re_dmrs;
  uint16_t start_symbol = 1;
  uint16_t number_symbols = pssch_pdu->pssch_numsym;
  nr_slsch_rx_harq_t *harq_process = &slsch->harq_process;
  if (slsch_pdu->new_data_indicator) {
    harq_process->harq_to_be_cleared = true;
    harq_process->processedSegments = 0;
    harq_process->round = 0;
  }
  const bool previously_decoded = !harq_process->harq_to_be_cleared && harq_process->C > 0
                                  && harq_process->processedSegments == harq_process->C;
  if (!slsch_pdu->new_data_indicator && !previously_decoded)
    harq_process->round++;
  uint8_t number_dmrs_symbols = 0;
  for (int l = start_symbol; l < start_symbol + number_symbols; l++)
    number_dmrs_symbols += ((pssch_pdu->dmrs_symbol_position)>>l)&0x01;

  nb_re_dmrs = 6;

  uint32_t rb_size                   = pssch_pdu->l_subch*pssch_pdu->subchannel_size;
  int sci1_dmrs_overlap = pssch_pdu->dmrs_symbol_position & dmrs_pscch_mask[pssch_pdu->pscch_numsym-2];
  int sci2_re = get_NREsci2(pssch_pdu->sci2_alpha_times_100,
                            pssch_pdu->sci2_len,
                            pssch_pdu->sci2_beta_offset,
                            pssch_pdu->pssch_numsym,
                            pssch_pdu->pscch_numsym,
                            pssch_pdu->pscch_numrbs,
                            pssch_pdu->l_subch,
                            pssch_pdu->subchannel_size,
                            pssch_pdu->targetCodeRate);

  int num_CSI_REs = 0;
  uint16_t sci1_re = pssch_pdu->pscch_numsym * pssch_pdu->pscch_numrbs * NR_NB_SC_PER_RB;
  uint32_t G = nr_get_G_SL(rb_size,
                           number_symbols,
                           nb_re_dmrs,
                           number_dmrs_symbols, // number of dmrs symbols irrespective of single or double symbol dmrs
                           sci1_dmrs_overlap,
                           sci1_re,
                           pssch_pdu->pscch_numrbs,
                           sci2_re,
                           num_CSI_REs,
                           pssch_pdu->mod_order,
                           pssch_pdu->num_layers);

  AssertFatal(G>0,"G is 0 : rb_size %u, number_symbols %d, nb_re_dmrs %d, number_dmrs_symbols %d, qam_mod_order %u, nrOfLayer %u\n",
              rb_size,
              number_symbols,
              nb_re_dmrs,
              number_dmrs_symbols, // number of dmrs symbols irrespective of single or double symbol dmrs
              pssch_pdu->mod_order,
              pssch_pdu->num_layers);
  LOG_D(NR_PHY,"slot %d rb_size %d, number_symbols %d, nb_re_dmrs %d, dmrs symbol positions %d, number_dmrs_symbols %d, qam_mod_order %d, nrOfLayer %d\n",
        slot_rx,
        rb_size,
        number_symbols,
        nb_re_dmrs,
        pssch_pdu->dmrs_symbol_position,
        number_dmrs_symbols, // number of dmrs symbols irrespective of single or double symbol dmrs
        pssch_pdu->mod_order,
        pssch_pdu->num_layers);
  // Compare the RX PSSCH allocation with the TX side. rb_size uses num_subch (pool
  // total); the TX uses l_subch (SCI-signalled grant, l_subch*subchannel_size). They
  // must match -- if num_subch != l_subch the RX reads the wrong RBs.
  LOG_D(NR_PHY,
        "PSSCH alloc RX: startrb=%d subchannel_size=%d num_subch=%d l_subch=%d => rb_size(num_subch*sc)=%d vs l_subch*sc=%d | tb_size=%d numsym=%d pscch_numsym=%d G=%u mcs=%d mcs_table=%d Qm=%d rv=%d ndi=%d harq_pid=%d\n",
        pssch_pdu->startrb, pssch_pdu->subchannel_size, pssch_pdu->num_subch, pssch_pdu->l_subch,
        pssch_pdu->num_subch * pssch_pdu->subchannel_size, pssch_pdu->l_subch * pssch_pdu->subchannel_size,
        slsch_pdu->tb_size, number_symbols, pssch_pdu->pscch_numsym,
        G, slsch_pdu->mcs, slsch_pdu->mcs_table, pssch_pdu->mod_order, slsch_pdu->rv_index, slsch_pdu->ndi, slsch_pdu->harq_pid);

  //----------------------------------------------------------
  //--------------------- SLSCH decoding ---------------------
  //----------------------------------------------------------


  LOG_D(NR_PHY, "%4d.%2d Calling nr_slsch_decoding\n", frame_rx, slot_rx);
  // Avoid another LDPC decode when this HARQ process and NDI have already
  // produced a valid TB. MAC applies the TS 38.321 receiving-process rules to
  // NDI and suppresses duplicate delivery while still generating feedback.
  int nbDecode = harq_process->C;
  if (!previously_decoded && !dtx) {
    nbDecode = nr_slsch_decoding(ue,
                                 SLSCH_id,
                                 ue->sl->pssch_vars[proc->nr_slot_rx % ue->sl->pssch_num_actors].slsch_llrs,
                                 slsch_pdu,
                                 pssch_pdu,
                                 frame_rx,
                                 slot_rx,
                                 harq_pid,
                                 G);
  }

  const bool decode_ok = previously_decoded || (!dtx && harq_process->C > 0 && nbDecode == harq_process->C);
  if (decode_ok)
    harq_process->round = 0;

  sl_nr_rx_indication_t sl_rx_indication = {0};
  if (decode_ok && slsch->frame == frame_rx && slsch->slot == slot_rx)
    slsch->active = false;
  LOG_D(NR_PHY,
        "%4d.%2d SLSCH %sreceived ok%s\n",
        proc->frame_rx,
        proc->nr_slot_rx,
        decode_ok ? "" : "not ",
        previously_decoded ? " (previously decoded HARQ TB)" : "");
  sl_rx_indication.sfn = proc->frame_rx;
  sl_rx_indication.slot = proc->nr_slot_rx;
  sl_nr_slsch_pdu_t *rx_slsch = &sl_rx_indication.rx_indication_body[0].rx_slsch_pdu;
  rx_slsch->pdu = harq_process->b;
  rx_slsch->pdu_length = slsch_pdu->tb_size;
  rx_slsch->harq_pid = harq_pid;
  rx_slsch->ack_nack = decode_ok ? 1 : 0;
  nr_fill_sl_rx_indication(&sl_rx_indication, SL_NR_RX_PDU_TYPE_SLSCH, ue, 1, NULL, 0);
  /* Bind SCI-2 identity and feedback request to this decoded transport block.
   * MAC must not consult mutable last-SCI state when it later schedules PSFCH. */
  rx_slsch->source_id = slsch_pdu->source_id;
  rx_slsch->dest_id = slsch_pdu->dest_id;
  rx_slsch->cast_type = slsch_pdu->cast_type;
  rx_slsch->ndi = slsch_pdu->ndi;
  rx_slsch->harq_feedback = slsch_pdu->harq_feedback;
  rx_slsch->second_stage_sci_format = slsch_pdu->second_stage_sci_format;
  rx_slsch->pssch_start_subchannel = slsch_pdu->pssch_start_subchannel;
  rx_slsch->pssch_num_subchannels = slsch_pdu->pssch_num_subchannels;
  if (rx_psfch && rx_psfch->num_results > 0) {
    sl_rx_indication.rx_indication_body[1].pdu_type = SL_NR_RX_PDU_TYPE_PSFCH;
    sl_rx_indication.rx_indication_body[1].rx_psfch_pdu = *rx_psfch;
    sl_rx_indication.number_pdus = 2;
  }
  nr_sidelink_indication_t sl_indication = {.module_id = ue->Mod_id,
                                            .hfn_rx = proc->hfn_rx,
                                            .frame_rx = proc->frame_rx,
                                            .slot_rx = proc->nr_slot_rx,
                                            .hfn_tx = proc->hfn_tx,
                                            .frame_tx = proc->frame_tx,
                                            .slot_tx = proc->nr_slot_tx,
                                            .slot_type = SIDELINK_SLOT_TYPE_RX,
                                            .rx_ind = &sl_rx_indication,
                                            .phy_data = phy_data};
  if (ue->if_inst && ue->if_inst->sl_indication)
    ue->if_inst->sl_indication(&sl_indication);

  return nbDecode;
}

/* Periodic sidelink PHY counters.  Printed from the UE main thread, next to
 * the normal UE MAC statistics, so the counters are read in one place. */
void nr_sl_print_phy_stats(PHY_VARS_NR_UE *ue, int frame_rx, int nr_slot_rx, bool *stats_printed)
{
  sl_nr_ue_phy_params_t *sl_phy_params = &ue->sl->phy;

  if ((frame_rx & 127) != 0) {
    *stats_printed = false;
    return;
  }
  if (*stats_printed)
    return;
  *stats_printed = true;

      LOG_I(NR_PHY,"============================================\n");

      LOG_A(NR_PHY,"[UE%d] %d:%d PSBCH Stats: TX %u, RX ok %u, RX not ok %u\n",
                                                      ue->Mod_id, frame_rx, nr_slot_rx,
                                                      sl_phy_params->psbch.num_psbch_tx,
                                                      sl_phy_params->psbch.rx_ok,
                                                      sl_phy_params->psbch.rx_errors);

      LOG_A(NR_PHY,"[UE%d] %d:%d PSCCH Stats: TX %u, RX ok %u\n",
                                                      ue->Mod_id, frame_rx, nr_slot_rx,
                                                      sl_phy_params->pscch.num_pscch_tx,
                                                      sl_phy_params->pscch.rx_ok);

      LOG_A(NR_PHY,"[UE%d] %d:%d PSSCH/SCI2 Stats: TX %u, RX ok %u, RX not ok %u\n",
                                                      ue->Mod_id, frame_rx, nr_slot_rx,
                                                      sl_phy_params->pssch.num_pssch_sci2_tx,
                                                      sl_phy_params->pssch.rx_sci2_ok,
                                                      sl_phy_params->pssch.rx_sci2_errors);
      LOG_A(NR_PHY,"[UE%d] %d:%d PSSCH Stats: TX %u, RX ok %u, RX not ok (%u/%u/%u/%u)\n",
                                                      ue->Mod_id, frame_rx, nr_slot_rx,
                                                      sl_phy_params->pssch.num_pssch_tx,
                                                      sl_phy_params->pssch.rx_ok,
                                                      sl_phy_params->pssch.rx_errors[0],
                                                      sl_phy_params->pssch.rx_errors[1],
                                                      sl_phy_params->pssch.rx_errors[2],
                                                      sl_phy_params->pssch.rx_errors[3]);
      LOG_A(NR_PHY, "[UE%d] %d:%d PSFCH Stats: TX %u\n",
                                                      ue->Mod_id, frame_rx, nr_slot_rx,
                                                      sl_phy_params->psfch.num_psfch_tx
                                                      );
      LOG_I(NR_PHY,"============================================\n");
  }
    
/* Sidelink counterpart of pbch_processing(). */
int psbch_processing(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, nr_phy_data_t *phy_data)
{
  if (phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSBCH)
    return INT_MAX;

  int sampleShift = INT_MAX;
  const int frame_rx = proc->frame_rx;
  const int nr_slot_rx = proc->nr_slot_rx;
  NR_DL_FRAME_PARMS *fp = &ue->sl->phy.sl_frame_params;
  const uint32_t rxdataF_sz = fp->samples_per_slot_wCP;
  __attribute__((aligned(32))) c16_t rxdataF[fp->nb_antennas_rx][rxdataF_sz];

    LOG_D(NR_PHY, " ----- PSBCH RX TTI: frame.slot %d.%d ------  \n", frame_rx % 1024, nr_slot_rx);

    __attribute__((aligned(32))) struct complex16 dl_ch_estimates_time[fp->nb_antennas_rx][fp->ofdm_symbol_size];

    int16_t psbch_e_rx[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2] = {0};
    int16_t psbch_unClippled[SL_NR_POLAR_PSBCH_E_NORMAL_CP + 2] = {0};
  uint8_t log2_maxh = 0;
    int e_rx_offset = 0;
    const int num_symbols = fp->Ncp ? SL_NR_NUM_SYMBOLS_SSB_EXT_CP : SL_NR_NUM_SYMBOLS_SSB_NORMAL_CP;
    const unsigned int symbol_bitmap = get_psbch_symbol_bitmap(num_symbols);
    for (int sym = 0; sym < num_symbols; sym++) {
      if (!is_psbch_symbol(symbol_bitmap, sym))
        continue;
      nr_slot_fep(ue, fp, frame_rx, proc->nr_slot_rx, sym, rxdataF, link_type_sl, 0, ue->common_vars.rxdata);
      __attribute__((aligned(32))) c16_t rxdataF_symb[fp->nb_antennas_rx][fp->ofdm_symbol_size];
      for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
        memcpy(rxdataF_symb[aarx], &rxdataF[aarx][sym * fp->ofdm_symbol_size], sizeof(c16_t) * fp->ofdm_symbol_size);
      }
    const int symbol_shift = nr_psbch_process(
        ue, phy_data, proc, sym, rxdataF_symb, &log2_maxh, &e_rx_offset, psbch_e_rx, psbch_unClippled, dl_ch_estimates_time);
    if (symbol_shift != INT_MAX)
      sampleShift = symbol_shift;
    }

  return sampleShift;
  }

/* Sidelink counterpart of pdcch_processing(): decodes SCI-1A, which the MAC
 * callback answers with the PSSCH reception request for this slot. */
void pscch_processing(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, nr_phy_data_t *phy_data)
{
  if (phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSCCH
      && phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSCCH_PSFCH)
    return;

  const sl_nr_rx_config_pscch_pdu_t *pdu = &phy_data->nr_sl_pscch_pdu;
  NR_DL_FRAME_PARMS *fp = &ue->sl->phy.sl_frame_params;
  const int first_symbol = NR_PSCCH_FIRST_SYMBOL;
  const int end_symbol = first_symbol + pdu->pscch_numsym;
  const int llr_per_symbol = pdu->pscch_numrbs * NR_PSCCH_DATA_RE_PER_RB;
  const int llr_per_candidate = pdu->pscch_numsym * llr_per_symbol;
  const int num_regs = pdu->pscch_numrbs * pdu->pscch_numsym;

  c16_t llr[pdu->num_subch][llr_per_candidate];
  __attribute__((aligned(32))) c16_t rxdataF[fp->nb_antennas_rx][fp->samples_per_slot_wCP];

  start_meas_nr_ue_phy(ue, DLSCH_RX_PDCCH_STATS);
  for (int symbol = first_symbol; symbol < end_symbol; symbol++) {
    nr_slot_fep(ue, fp, proc->frame_rx, proc->nr_slot_rx, symbol, rxdataF, link_type_sl, 0, ue->common_vars.rxdata);

    __attribute__((aligned(32))) c16_t rx_symbol[fp->nb_antennas_rx][fp->ofdm_symbol_size];
    for (int ant = 0; ant < fp->nb_antennas_rx; ant++)
      memcpy(rx_symbol[ant], &rxdataF[ant][symbol * fp->ofdm_symbol_size], sizeof(rx_symbol[ant]));

    for (int subch = 0; subch < pdu->num_subch; subch++) {
      const int start_rb = pdu->pscch_startrb + subch * pdu->subchannel_size;
      c16_t *symbol_llr = &llr[subch][(symbol - first_symbol) * llr_per_symbol];
      const nr_control_rx_params_t params = {
          .n_rb = pdu->pscch_numrbs,
          .rb_offset = start_rb,
          .scrambling_id = pdu->pscch_dmrs_scrambling_id,
          .contiguous_rbs = true,
      };
      nr_rx_control_symbol(ue, proc, symbol, fp, &params, llr_per_symbol, rx_symbol, symbol_llr);
    }
  }

  UEscopeCopy(ue, pdcchLlr, llr, sizeof(c16_t), 1, sizeof(llr) / sizeof(c16_t), 0);

  sl_nr_sci_indication_t sci_ind = {.sfn = proc->frame_rx, .slot = proc->nr_slot_rx};
  for (int subch = 0; subch < pdu->num_subch; subch++) {
    uint64_t payload[2] = {0};
    if (!nr_decode_sci_candidate(llr[subch], num_regs, pdu->sci_1a_length, payload))
      continue;
    if (sci_ind.number_of_SCIs == SL_NR_SCI_IND_MAX_PDU) {
      LOG_W(NR_PHY, "SCI indication is full; additional PSCCH results are omitted\n");
      break;
    }
    sl_nr_sci_indication_pdu_t *sci = &sci_ind.sci_pdu[sci_ind.number_of_SCIs++];
    *sci = (sl_nr_sci_indication_pdu_t){.sci_format_type = SL_SCI_FORMAT_1A_ON_PSCCH,
                                        .subch_index = subch,
                                        .sci_payloadlen = pdu->sci_1a_length,
                                        .Nid = nr_sl_sci1_nid(payload[0], pdu->sci_1a_length)};
    memcpy(sci->sci_payloadBits, payload, 8);
  }

  nr_sidelink_indication_t indication = {.module_id = ue->Mod_id,
                                         .hfn_rx = proc->hfn_rx,
                                         .frame_rx = proc->frame_rx,
                                         .slot_rx = proc->nr_slot_rx,
                                         .hfn_tx = proc->hfn_tx,
                                         .frame_tx = proc->frame_tx,
                                         .slot_tx = proc->nr_slot_tx,
                                         .slot_type = SIDELINK_SLOT_TYPE_RX,
                                         .sci_ind = &sci_ind,
                                         .phy_data = phy_data};
  ue->if_inst->sl_indication(&indication);
  stop_meas_nr_ue_phy(ue, DLSCH_RX_PDCCH_STATS);
}

/* HARQ feedback for PSSCH this UE transmitted.  A PSCCH occasion that also
 * carries PSFCH keeps its action when no SCI was decoded; the PSFCH of a slot
 * that also carries PSSCH is decoded together with it. */
void psfch_processing(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, nr_phy_data_t *phy_data)
{
  if (phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSFCH
      && phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSCCH_PSFCH)
    return;
  if (phy_data->psfch_pdu_list == NULL || phy_data->num_psfch_pdus == 0)
    return;

  NR_DL_FRAME_PARMS *fp = &ue->sl->phy.sl_frame_params;
  const uint32_t rxdataF_sz = fp->samples_per_slot_wCP;
  __attribute__((aligned(32))) c16_t rxdataF[fp->nb_antennas_rx][rxdataF_sz];

  sl_nr_psfch_result_t results[PSFCH_MAX_RESULTS];
  sl_nr_psfch_pdu_t decoded_psfch = nr_decode_psfch(ue, proc, phy_data, rxdataF, results);
  free(phy_data->psfch_pdu_list);
  phy_data->psfch_pdu_list = NULL;
  phy_data->num_psfch_pdus = 0;
  nr_indicate_psfch(ue, proc, phy_data, &decoded_psfch);
}

/* Absolute slot (slot + frame * slots_per_frame) of the PSFCH occasion that
 * answers the PSSCH of this slot, or -1 when none has to be held for.  The TX
 * actor can only be held while it is still pending, so an occasion closer than
 * the RX-to-TX distance is answered without waiting for the decode, as the
 * normal UE does for a DLSCH whose k1 is below that distance.  Both the hold
 * taken in UE_dl_preprocessing() and the matching join must use this result. */
int nr_sl_psfch_feedback_abs_slot(const nr_phy_data_t *phy_data, const UE_nr_rxtx_proc_t *proc, int slots_per_frame)
{
  const int32_t offset = phy_data->nr_sl_pssch_sci_pdu.psfch_feedback_slot_offset;
  if (offset == -1)
    return -1;
  AssertFatal(offset >= 3 /* mac->rx2tx_capability */, "need offset (%d) > mac->rx2tx_capability\n", offset);
  return proc->nr_slot_rx + offset + proc->frame_rx * slots_per_frame;
  }

/* Sidelink counterpart of pdsch_processing(): runs on a DL actor, so every
 * buffer it writes belongs either to this slot's phy_data or to the actor's
 * own PSSCH scratch. */
void pssch_processing(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, nr_phy_data_t *phy_data)
{
  if (phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSSCH_SCI
      && phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSSCH_SLSCH
      && phy_data->sl_rx_action != SL_NR_CONFIG_TYPE_RX_PSSCH_SLSCH_PSFCH)
    return;

  const int frame_rx = proc->frame_rx;
  const int nr_slot_rx = proc->nr_slot_rx;
  NR_DL_FRAME_PARMS *fp = &ue->sl->phy.sl_frame_params;
  const int pssch_id = nr_slot_rx % ue->sl->pssch_num_actors;
  nr_pssch_rx_t *pssch_vars = &ue->sl->pssch_vars[pssch_id];
  const uint32_t rxdataF_sz = fp->samples_per_slot_wCP;
  __attribute__((aligned(32))) c16_t rxdataF[fp->nb_antennas_rx][rxdataF_sz];
  /* Latch PSFCH presence when it is actually decoded, not from the action
   * present at function entry: the SCI-2 indication callback replaces it. */
  bool decoded_combined_psfch = false;
  bool psfch_bundled_with_slsch = false;
  sl_nr_psfch_pdu_t decoded_psfch = {0};
  sl_nr_psfch_result_t psfch_results[PSFCH_MAX_RESULTS];

    LOG_D(NR_PHY,
          "%4d.%2d RX_PSSCH=1 RX_PSFCH=%d\n",
          frame_rx,
          nr_slot_rx,
          phy_data->sl_rx_action == SL_NR_CONFIG_TYPE_RX_PSSCH_SLSCH_PSFCH ? 1 : 0);
    sl_nr_rx_config_pssch_sci_pdu_t *pssch_pdu = &phy_data->nr_sl_pssch_sci_pdu;
    LOG_D(NR_PHY,"sci2_len = %d\n",pssch_pdu->sci2_len);
    LOG_D(NR_PHY,"sci2_beta_offset = %d\n",pssch_pdu->sci2_beta_offset);
    LOG_D(NR_PHY,"sci2_alpha_times_100= %d\n",pssch_pdu->sci2_alpha_times_100);
    LOG_D(NR_PHY,"pssch_targetCodeRate = %d\n",pssch_pdu->targetCodeRate);
    LOG_D(NR_PHY,"pssch_num_layers = %d\n",pssch_pdu->num_layers);
    LOG_D(NR_PHY,"dmrs_symbol_position = %d\n",pssch_pdu->dmrs_symbol_position);
    int num_dmrs = 0;
    /* PSSCH-specific processing is conditional because a combined configuration
     * may contain only PSFCH resources. */
    if (pssch_pdu->pssch_numsym > 0) {
    for (int s = 0; s < pssch_pdu->pssch_numsym; s++)
      num_dmrs += (pssch_pdu->dmrs_symbol_position >> s) & 1;
    LOG_D(NR_PHY,"num_dmrs = %d\n",num_dmrs);
    LOG_D(NR_PHY,"Nid = %x\n",pssch_pdu->Nid);

    LOG_D(NR_PHY,"startrb = %d\n",pssch_pdu->startrb);
    LOG_D(NR_PHY,"pscch_numsym = %d\n",pssch_pdu->pscch_numsym);
    LOG_D(NR_PHY,"pscch_numrbs = %d\n",pssch_pdu->pscch_numrbs);
    LOG_D(NR_PHY,"num_subch= %d\n",pssch_pdu->num_subch);
    LOG_D(NR_PHY,"subchannel_size = %d\n",pssch_pdu->subchannel_size);
    LOG_D(NR_PHY,"l_subch = %d\n",pssch_pdu->l_subch);
    LOG_D(NR_PHY,"pssch_numsym = %d\n",pssch_pdu->pssch_numsym);
    LOG_D(NR_PHY,"sense_pssch = %d\n",pssch_pdu->sense_pssch);
    int sci2_re = get_NREsci2(pssch_pdu->sci2_alpha_times_100,
                              pssch_pdu->sci2_len,
                              pssch_pdu->sci2_beta_offset,
                              pssch_pdu->pssch_numsym,
                              pssch_pdu->pscch_numsym,
                              pssch_pdu->pscch_numrbs,
                              pssch_pdu->l_subch,
                              pssch_pdu->subchannel_size,
                              pssch_pdu->targetCodeRate);

    uint32_t rb_size = pssch_pdu->l_subch * pssch_pdu->subchannel_size;
    int sci1_dmrs_overlap = pssch_pdu->dmrs_symbol_position & dmrs_pscch_mask[pssch_pdu->pscch_numsym-2];

    int num_CSI_REs = 0;
    uint16_t sci1_re = pssch_pdu->pscch_numsym * pssch_pdu->pscch_numrbs * NR_NB_SC_PER_RB;
    uint16_t start_symbol = 1;
    uint16_t number_symbols = pssch_pdu->pssch_numsym;
    uint8_t number_dmrs_symbols = 0;
    for (int l = start_symbol; l < start_symbol + number_symbols; l++)
      number_dmrs_symbols += ((pssch_pdu->dmrs_symbol_position)>>l)&0x01;
    uint32_t G = nr_get_G_SL(rb_size,
                             pssch_pdu->pssch_numsym,
                             num_dmrs,
                             number_dmrs_symbols, // number of dmrs symbols irrespective of single or double symbol dmrs
                             sci1_dmrs_overlap,
                             sci1_re,
                             pssch_pdu->pscch_numrbs,
                             sci2_re,
                             num_CSI_REs,
                             pssch_pdu->mod_order,
                             pssch_pdu->num_layers);
    // FEP from symbol 1: PSSCH (SCI-2 + SLSCH) also occupies the PSCCH symbols on the
    // non-PSCCH REs, and SCI-2 starts at symbol 1, so symbols 1..pscch_numsym must be
    // demodulated too (previously started at 1+pscch_numsym, so the SCI-2 REs were
    // read back as zero and SCI-2 never decoded).
    LOG_D(NR_PHY,"Starting slot FEP for SLSCH (symbol %d to %d) pscch_numsym %d pssch_numsym %d REs with SCI2 %d G %d\n",
          1, pssch_pdu->pssch_numsym,
          pssch_pdu->pscch_numsym, pssch_pdu->pssch_numsym, sci2_re, G);
    for (int sym=1; sym<=pssch_pdu->pssch_numsym;sym++) {
      nr_slot_fep(ue, fp, proc->frame_rx, proc->nr_slot_rx, sym, rxdataF, link_type_sl, 0, ue->common_vars.rxdata);
    }

    nr_rx_pssch(ue,
                proc,
                phy_data,
                rxdataF_sz,
                rxdataF,
		pssch_vars->slsch_llrs,
                pssch_id,
                frame_rx,
                nr_slot_rx,
                0);
    } // pssch_numsym > 0
    // Decode feedback independently from SLSCH and report its configured
    // peer/HARQ identity to MAC.
    if (phy_data->psfch_pdu_list != NULL && phy_data->num_psfch_pdus > 0) {
      /* Decode now while the slot samples are available, but defer the MAC
       * callback until SLSCH processing has completed.  The callback runs the
       * scheduler on this same phy_data object and can replace sl_rx_action. */
      decoded_psfch = nr_decode_psfch(ue, proc, phy_data, rxdataF, psfch_results);
      decoded_combined_psfch = true;
      free(phy_data->psfch_pdu_list);
      phy_data->psfch_pdu_list = NULL;
      phy_data->num_psfch_pdus = 0;
    } else {
      LOG_D(NR_PHY, "%4d.%2d PSFCH: not present in this slot\n", frame_rx, nr_slot_rx);
    }
    if (pssch_pdu->pssch_numsym > 0) {
    pssch_vars->pssch_power_tot = 0;
    pssch_vars->pssch_noise_power_tot = 0;
    for (int aarx = 0; aarx < fp->nb_antennas_rx; aarx++) {
      pssch_vars->pssch_power[aarx] /= num_dmrs;
      pssch_vars->pssch_power_tot += pssch_vars->pssch_power[aarx];
      pssch_vars->pssch_noise_power[aarx] /= num_dmrs;
      pssch_vars->pssch_noise_power_tot += pssch_vars->pssch_noise_power[aarx];
    }
    if (dB_fixed_x10(pssch_vars->pssch_power_tot) < dB_fixed_x10(pssch_vars->pssch_noise_power_tot) + ue->sl->pssch_thres) {

      LOG_D(NR_PHY,
            "PSSCH not detected in %d.%d (%d,%d,%d)\n",
            frame_rx,
            nr_slot_rx,
            dB_fixed_x10(pssch_vars->pssch_power_tot),
            dB_fixed_x10(pssch_vars->pssch_noise_power_tot),
            ue->sl->pssch_thres);
      pssch_vars->pssch_power_tot = pssch_vars->pssch_noise_power_tot;
      pssch_vars->DTX = 1;
      //  stats->ulsch_stats.DTX++;
      //pssch_DTX++;
      //  continue;
    } else {
      pssch_vars->DTX = 0;
    }
    } // pssch_numsym > 0 (power accumulation / SNR / DTX)

  // SLSCH decode: mirrors the gNB design where DLSCH decode is gated on
  // dlsch[0].active (set by the FAPI handler only when MAC issues a valid grant).
  // Here sl_rx_action plays the same role: nr-ue.c resets it to 0 before each
  // slot indication, and sl_handle_scheduled_response() advances it to
  // RX_PSSCH_SLSCH only when MAC issues an SLSCH grant in response to a
  // successful SCI2 indication.  When SCI2 CRC fails the grant is never issued,
  // sl_rx_action stays RX_PSSCH_SCI, and nr_sl_pssch_pdu remains unpopulated
  // (tb_size=0, harq_pid=0) - so this block is correctly not entered.
  if (phy_data->sl_rx_action == SL_NR_CONFIG_TYPE_RX_PSSCH_SLSCH
      || phy_data->sl_rx_action == SL_NR_CONFIG_TYPE_RX_PSSCH_SLSCH_PSFCH) {
      int totalDecode = nr_slsch_procedures(ue,
                                            frame_rx,
                                            nr_slot_rx,
                                            proc,
                                            phy_data,
                                            pssch_vars->DTX,
                                          decoded_combined_psfch ? &decoded_psfch : NULL);
    psfch_bundled_with_slsch = decoded_combined_psfch;
      LOG_D(NR_PHY,
            "Total %d decoded PSSCH detected in %d.%d (%d,%d,%d)\n",
            totalDecode,
            frame_rx,
            nr_slot_rx,
            dB_fixed_x10(pssch_vars->pssch_power_tot),
            dB_fixed_x10(pssch_vars->pssch_noise_power_tot),
            ue->sl->pssch_thres);
  }

  if (decoded_combined_psfch && !psfch_bundled_with_slsch) {
    nr_indicate_psfch(ue, proc, phy_data, &decoded_psfch);
  }
  UEscopeCopy(ue, commonRxdataF, rxdataF, sizeof(int32_t), fp->nb_antennas_rx, rxdataF_sz, 0);

  /* DLSCH-style release of the TX actor that has to answer this PSSCH with
   * PSFCH.  The matching hold is taken when the slot is preprocessed. */
  const int feedback_slot_and_frame = nr_sl_psfch_feedback_abs_slot(phy_data, proc, fp->slots_per_frame);
  if (feedback_slot_and_frame >= 0)
    dynamic_barrier_join(&ue->process_slot_tx_barriers[feedback_slot_and_frame % NUM_PROCESS_SLOT_TX_BARRIERS]);
}

void phy_procedures_nrUE_SL_TX(PHY_VARS_NR_UE *ue, const UE_nr_rxtx_proc_t *proc, nr_phy_data_tx_t *phy_data, c16_t **txp)
{
  int slot_tx = proc->nr_slot_tx;
  int frame_tx = proc->frame_tx;
  bool was_symbol_used[NR_SYMBOLS_PER_SLOT] = {false};
  const char *sl_tx_actions[] = {"PSBCH", "PSCCH_PSSCH", "PSCCH_PSSCH_PSFCH", "PSFCH"};

  sl_nr_ue_phy_params_t *sl_phy_params = &ue->sl->phy;
  NR_DL_FRAME_PARMS *fp = &sl_phy_params->sl_frame_params;

  const int samplesF_per_slot = NR_SYMBOLS_PER_SLOT * fp->ofdm_symbol_size;
  c16_t txdataF_buf[fp->nb_antennas_tx * samplesF_per_slot] __attribute__((aligned(32)));
  // With no TX action, the modulator clears time samples without reading txdataF.
  if (phy_data->sl_tx_action)
    memset(txdataF_buf, 0, sizeof(txdataF_buf));
  c16_t *txdataF[fp->nb_antennas_tx]; /* workaround to be compatible with current txdataF usage in all tx procedures. */
  for (int i = 0; i < fp->nb_antennas_tx; ++i)
    txdataF[i] = &txdataF_buf[i * samplesF_per_slot];

  LOG_D(NR_PHY, "****** start Sidelink TX-Chain for AbsSubframe %d.%d ******\n", frame_tx, slot_tx);

  start_meas(&sl_phy_params->phy_proc_sl_tx);

  if (phy_data->sl_tx_action == SL_NR_CONFIG_TYPE_TX_PSBCH) {
    sl_nr_tx_config_psbch_pdu_t *psbch_vars = &phy_data->psbch_vars;
    nr_tx_psbch(ue, frame_tx, slot_tx, psbch_vars, txdataF);
    sl_phy_params->psbch.num_psbch_tx++;
    const int num_symbols = fp->Ncp ? SL_NR_NUM_SYMBOLS_SSB_EXT_CP : SL_NR_NUM_SYMBOLS_SSB_NORMAL_CP;
    for (int symbol = 0; symbol < num_symbols; symbol++)
      was_symbol_used[symbol] = true;
  }
  else if (phy_data->sl_tx_action == SL_NR_CONFIG_TYPE_TX_PSCCH_PSSCH ||
           phy_data->sl_tx_action == SL_NR_CONFIG_TYPE_TX_PSCCH_PSSCH_PSFCH) {
    phy_data->pscch_Nid = nr_generate_sci(&phy_data->nr_sl_pssch_pscch_pdu, txdataF[0], AMP, fp, slot_tx) &0xFFFF;
      LOG_D(NR_PHY, "(%d.%d) Sending %s, pscch_NID %d\n", frame_tx, slot_tx, sl_tx_actions[phy_data->sl_tx_action - SL_NR_CONFIG_TYPE_TX_PSBCH], phy_data->pscch_Nid);
    {
      const sl_nr_tx_config_pscch_pssch_pdu_t *t = &phy_data->nr_sl_pssch_pscch_pdu;
      LOG_D(NR_PHY,
            "PSSCH alloc TX: startrb=%d subchannel_size=%d num_subch=%d l_subch=%d => rb_size=%d | tb_size=%d pssch_numsym=%d startsym=%d dmrs_pos=%d mcs=%d mcs_table=%d Qm=%d rv=%d ndi=%d harq_pid=%d\n",
            t->startrb, t->subchannel_size, t->num_subch, t->l_subch, t->l_subch * t->subchannel_size,
            t->tb_size, t->pssch_numsym, t->pssch_startsym, t->dmrs_symbol_position, t->mcs,
            t->mcs_table, t->mod_order, t->rv_index, t->ndi, t->harq_pid);
    }

    nr_ue_slsch_procedures(ue, phy_data->nr_sl_pssch_pscch_pdu.harq_pid, frame_tx, slot_tx, phy_data, txdataF);

    sl_phy_params->pscch.num_pscch_tx ++;
    sl_phy_params->pssch.num_pssch_sci2_tx ++;
    sl_phy_params->pssch.num_pssch_tx ++;
    const sl_nr_tx_config_pscch_pssch_pdu_t *pdu = &phy_data->nr_sl_pssch_pscch_pdu;
    const int end_symbol = pdu->pssch_startsym + pdu->pssch_numsym;
    AssertFatal(end_symbol < fp->symbols_per_slot, "Invalid PSSCH last symbol %d\n", end_symbol);
    // Include the leading repetition generated by the SL mapper.
    for (int symbol = pdu->pssch_startsym; symbol <= end_symbol; symbol++)
      was_symbol_used[symbol] = true;
  }

  if (phy_data->sl_tx_action == SL_NR_CONFIG_TYPE_TX_PSCCH_PSSCH_PSFCH
      || phy_data->sl_tx_action == SL_NR_CONFIG_TYPE_TX_PSFCH) {
      for (int k = 0; k < phy_data->nr_sl_pssch_pscch_pdu.num_psfch_pdus; k++) {
        sl_nr_tx_rx_config_psfch_pdu_t *psfch_pdu = &phy_data->nr_sl_pssch_pscch_pdu.psfch_pdu_list[k];
      LOG_D(NR_PHY, "PSFCH start_symbol_index %d, sl_bwp_start %d, sequence_hop_flag %d, \
            second_hop_prb %d, prb %d, nr_of_symbols %d, initial_cyclic_shift %d, hopping_id %d, \
            group_hop_flag %d, freq_hop_flag %d, bit_len_harq %d\n",
            psfch_pdu->start_symbol_index, psfch_pdu->sl_bwp_start,
            psfch_pdu->sequence_hop_flag, psfch_pdu->second_hop_prb, psfch_pdu->prb,
            psfch_pdu->nr_of_symbols, psfch_pdu->initial_cyclic_shift, psfch_pdu->hopping_id,
            psfch_pdu->group_hop_flag, psfch_pdu->freq_hop_flag, psfch_pdu->bit_len_harq);
        nr_generate_psfch0(txdataF,
                          fp,
                          AMP,
                          slot_tx,
                          psfch_pdu);
        const int first_symbol = psfch_pdu->start_symbol_index - (psfch_pdu->nr_of_symbols == 1);
        const int end_symbol = psfch_pdu->start_symbol_index + psfch_pdu->nr_of_symbols;
        AssertFatal(first_symbol >= 0 && end_symbol <= fp->symbols_per_slot, "Invalid PSFCH symbol range\n");
        for (int symbol = first_symbol; symbol < end_symbol; symbol++)
          was_symbol_used[symbol] = true;
      }
      sl_phy_params->psfch.num_psfch_tx ++;
      free(phy_data->nr_sl_pssch_pscch_pdu.psfch_pdu_list);
      phy_data->nr_sl_pssch_pscch_pdu.psfch_pdu_list = NULL;
  }
    
  // The modulator also clears unused symbols, including idle slots and guards.
  LOG_D(NR_PHY, "Sending Uplink data \n");
  nr_tx_rotation_and_ofdm_mod(proc->nr_slot_tx,
                              fp,
                              fp->nb_antennas_tx,
                              txdataF,
                              txp,
                              link_type_sl,
                              was_symbol_used,
                              ue->no_phase_pre_comp);

  LOG_D(NR_PHY, "****** end Sidelink TX-Chain for AbsSubframe %d.%d ******\n", frame_tx, slot_tx);
  stop_meas(&sl_phy_params->phy_proc_sl_tx);
}
