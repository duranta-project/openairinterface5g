/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/* Per-channel and per-port beam IDs: config parsing and FAPI PDUs */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "common/config/config_load_configmodule.h"
#include "common/ran_context.h"
#include "common/utils/assertions.h"
#include "common/utils/oai_asn1.h"
#include "GNB_APP/gnb_config.h"
#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "LAYER2/NR_MAC_gNB/nr_mac_cell.h"
#include "LAYER2/NR_MAC_gNB/nr_mac_gNB.h"
#include "LAYER2/NR_MAC_gNB/nr_radio_config.h"
#include "NR_PHY_INTERFACE/NR_IF_Module.h"

// gnb_config.c, also declared by nr_unitary_defs.h, which defines globals and so is included once per test binary
void prepare_scc(NR_ServingCellConfigCommon_t *scc);
void fill_scc_sim(NR_ServingCellConfigCommon_t *scc, uint64_t *ssb_bitmap, int N_RB_DL, int N_RB_UL, int mu_dl, int mu_ul);
void fix_scc(NR_ServingCellConfigCommon_t *scc, uint64_t ssbmap);

#define MAX_TEST_BEAMS 64
#define MAX_TEST_PORTS 8

/* Write the @p n MACRLCs parameters @p keys = @p values in a ".conf" (libconfig) or ".yaml" file,
 * read its beam lists for @p pdsch_ports PDSCH and @p pusch_ports PUSCH logical antenna ports, and
 * return the number of ssb_beams entries, with the IDs of each channel in @p ids, @p cols per entry
 * (0 if absent). */
int parse_beam_lists(const char *ext,
                     const char *const *keys,
                     const char *const *values,
                     int n,
                     int pdsch_ports,
                     int pusch_ports,
                     int ids[NR_NUM_BEAM_CHANNELS][MAX_TEST_BEAMS * MAX_TEST_PORTS],
                     int cols[NR_NUM_BEAM_CHANNELS])
{
  char path[64];
  snprintf(path, sizeof(path), "test_beam_lists_XXXXXX%s", ext);
  const int fd = mkstemps(path, strlen(ext));
  AssertFatal(fd >= 0, "could not create %s\n", path);
  FILE *f = fdopen(fd, "w");
  const bool yaml = strcmp(ext, ".yaml") == 0;
  fprintf(f, yaml ? "MACRLCs:\n  - bf_method: predefined\n" : "MACRLCs = ({ bf_method = \"predefined\";");
  for (int i = 0; i < n; i++)
    fprintf(f, yaml ? "    %s: %s\n" : " %s = %s;", keys[i], values[i]);
  fprintf(f, yaml ? "" : " });\n");
  fclose(f);

  char *argv[] = {"test_nr_mac_gnb", "-O", path};
  configmodule_interface_t *cfg = load_configmodule(sizeofArray(argv), argv, 0);
  // the file is parsed when loaded: remove it before a death test aborts in read_beam_lists()
  unlink(path);
  AssertFatal(cfg, "could not load %s\n", path);
  nr_mac_config_t config = {.pdsch_AntennaPorts = {.N1 = pdsch_ports, .N2 = 1, .XP = 1}, .pusch_AntennaPorts = pusch_ports};
  read_beam_lists(cfg, "MACRLCs.[0]", &config);
  end_configmodule(cfg);

  const NR_beam_config_t *bc = &config.beam_config;
  AssertFatal(bc->num_spatial_beams == config.num_ssb_beams, "spatial beams are not the SSB beams\n");
  for (int i = 0; i < config.num_ssb_beams; i++)
    AssertFatal(config.ssb_beams[i] == bc->channel_beams[NR_BEAMS_SSB].ids[i], "ssb_beams[%d] differs from its SSB beam ID\n", i);
  for (int c = 0; c < NR_NUM_BEAM_CHANNELS; c++) {
    const nr_channel_beams_t *cb = &bc->channel_beams[c];
    cols[c] = cb->num_ports;
    for (int i = 0; i < config.num_ssb_beams * cb->num_ports; i++)
      ids[c][i] = cb->ids[i];
    free(cb->ids);
  }
  free(config.ssb_beams);
  return config.num_ssb_beams;
}

/* fill @p num_ports FAPI beam IDs of a @p channel PDU on spatial beam @p beam into @p out, the
 * spatial beams being @p ssb (@p num_beams, none if 0) and the channel's beam IDs @p ids, @p cols
 * per spatial beam (none if 0), with the RU flag (MSB) if @p to_ru */
void fill_beams(const int *ssb,
                int num_beams,
                int channel,
                const int *ids,
                int cols,
                bool to_ru,
                int beam,
                int num_ports,
                int *out)
{
  int32_t ssb_ids[num_beams + 1];
  int32_t table[num_beams * cols + 1];
  for (int i = 0; i < num_beams; i++)
    ssb_ids[i] = ssb[i];
  for (int i = 0; i < num_beams * cols; i++)
    table[i] = ids[i];
  NR_beam_info_t bi = {.config = {.bf_method = BF_METHOD_PREDEFINED, .beam_id_to_ru = to_ru, .num_spatial_beams = num_beams}};
  if (num_beams > 0)
    bi.config.channel_beams[NR_BEAMS_SSB] = (nr_channel_beams_t){.num_ports = 1, .ids = ssb_ids};
  if (cols > 0)
    bi.config.channel_beams[channel] = (nr_channel_beams_t){.num_ports = cols, .ids = table};
  nfapi_nr_dig_bf_interface_t beams[NFAPI_MAX_NUM_BG_IF + 1];
  fill_fapi_beams(&bi, channel, beam, num_ports, beams);
  for (int p = 0; p < num_ports; p++)
    out[p] = beams[p].beam_idx;
}

// common search spaces as configured by the gNB (gnb_config.c)
static void add_common_search_spaces(NR_ServingCellConfigCommon_t *scc)
{
  NR_PDCCH_ConfigCommon_t *pcc = scc->downlinkConfigCommon->initialDownlinkBWP->pdcch_ConfigCommon->choice.setup;
  pcc->commonSearchSpaceList = calloc_or_fail(1, sizeof(*pcc->commonSearchSpaceList));
  int candidates[NUM_PDCCH_AGG_LEVELS] = {[PDCCH_AGG_LEVEL4] = NR_SearchSpace__nrofCandidates__aggregationLevel4_n2};
  for (int id = 1; id <= 3; id++)
    asn1cSeqAdd(&pcc->commonSearchSpaceList->list, rrc_searchspace_config(true, id, 0, candidates));
  asn1cCallocOne(pcc->searchSpaceSIB1, 0);
  asn1cCallocOne(pcc->ra_SearchSpace, 1);
  asn1cCallocOne(pcc->pagingSearchSpace, 2);
  asn1cCallocOne(pcc->searchSpaceOtherSystemInformation, 3);
}

#define NUM_DL_PORTS 4
#define NUM_UL_PORTS 2
#define RU_BEAM(id) ((id) | 0x8000)

/* spatial beams 1 and 2, on SSB 0 and 1, and the beam IDs of their channels, e.g. PDCCH and SIB1 on
 * a wide beam, PDSCH and CSI-RS on one beam per layer, PUSCH and PRACH on one per receive port */
static const int32_t ssb_beam_ids[2] = {1, 2};
static const int32_t pdcch_beam_ids[2] = {11, 12};
static const int32_t pdsch_beam_ids[2][NUM_DL_PORTS] = {{21, 22, 23, 24}, {25, 26, 27, 28}};
static const int32_t pucch_beam_ids[2] = {31, 32};
static const int32_t pusch_beam_ids[2][NUM_UL_PORTS] = {{41, 42}, {43, 44}};

/// beam ID of port @p p of @p channel on spatial beam number @p row, the SSB beam ID unless @p per_channel
static int32_t expected_beam(bool per_channel, nr_beam_channel_t channel, int row, int p)
{
  if (!per_channel)
    return ssb_beam_ids[row];
  switch (channel) {
    case NR_BEAMS_PDCCH:
      return pdcch_beam_ids[row];
    case NR_BEAMS_PDSCH:
      return pdsch_beam_ids[row][p];
    case NR_BEAMS_PUCCH:
      return pucch_beam_ids[row];
    case NR_BEAMS_PUSCH:
      return pusch_beam_ids[row][p];
    default:
      return ssb_beam_ids[row];
  }
}

/* @return true if the @p n beam IDs are those of the first @p n ports of @p channel on a spatial
 * beam, the one numbered @p row if not negative */
static bool check_beams(const char *what,
                        bool per_channel,
                        nr_beam_channel_t channel,
                        int row,
                        const nfapi_nr_dig_bf_interface_t *beams,
                        int n)
{
  for (int r = 0; r < 2; r++) {
    if (row >= 0 && r != row)
      continue;
    bool ok = n > 0;
    for (int p = 0; ok && p < n; p++)
      ok = beams[p].beam_idx == RU_BEAM(expected_beam(per_channel, channel, r, p));
    if (ok)
      return true;
  }
  printf("%s: unexpected beam IDs", what);
  for (int p = 0; p < n; p++)
    printf(" 0x%x", beams[p].beam_idx);
  printf("\n");
  return false;
}

static int32_t *dup_ids(const int32_t *ids, int n)
{
  int32_t *d = calloc_or_fail(n, sizeof(*d));
  memcpy(d, ids, n * sizeof(*d));
  return d;
}

enum { SSB_PDUS, DCIS, SIB1_PDSCH_PDUS, PRACH_PDUS, UE_PDSCH_PDUS, NUM_PDU_COUNTS };

/* Two SSBs on spatial beams 1 and 2, with 4 PDSCH and 2 PUSCH logical antenna ports, and if
 * @p per_channel beam IDs for every other channel. Runs the SSB, SIB1 and PRACH schedulers and
 * builds UE PDSCHs, then checks the beam IDs of every FAPI PDU, counted per type in @p counts
 * (NUM_PDU_COUNTS). @return false on a wrong beam ID */
bool test_channel_beams_fapi(bool per_channel, int *counts)
{
  NR_ServingCellConfigCommon_t *scc = calloc_or_fail(1, sizeof(*scc));
  prepare_scc(scc);
  uint64_t sim_bitmap;
  fill_scc_sim(scc, &sim_bitmap, 106, 106, 1, 1);
  fix_scc(scc, 0x3);
  add_common_search_spaces(scc);

  nr_mac_config_t conf = {
      .pdsch_AntennaPorts = {.N1 = 2, .N2 = 1, .XP = 2},
      .pusch_AntennaPorts = NUM_UL_PORTS,
      .minRXTXTIME = 6,
      .num_dlharq = 16,
      .num_ulharq = 16,
      .maxMIMO_layers = 4,
      .timer_config = {.sr_TransMax = 64, .t300 = 400, .t301 = 400, .t310 = 2000, .n310 = 10, .t311 = 3000, .n311 = 1, .t319 = 400},
      .num_agg_level_candidates = {0, 4, 4, 2, 0},
      .num_ssb_beams = 2,
      .ssb_beams = dup_ids(ssb_beam_ids, 2),
      // both SSBs are in the same slot
      .beam_config = {.beams_per_period = 2,
                      .beam_duration = 1,
                      .bf_method = BF_METHOD_PREDEFINED,
                      .beam_id_to_ru = true,
                      .num_spatial_beams = 2},
  };
  nr_channel_beams_t *cb = conf.beam_config.channel_beams;
  cb[NR_BEAMS_SSB] = (nr_channel_beams_t){.num_ports = 1, .ids = dup_ids(ssb_beam_ids, 2)};
  if (per_channel) {
    cb[NR_BEAMS_PDCCH] = (nr_channel_beams_t){.num_ports = 1, .ids = dup_ids(pdcch_beam_ids, 2)};
    cb[NR_BEAMS_PDSCH] = (nr_channel_beams_t){.num_ports = NUM_DL_PORTS, .ids = dup_ids(&pdsch_beam_ids[0][0], 2 * NUM_DL_PORTS)};
    cb[NR_BEAMS_PUCCH] = (nr_channel_beams_t){.num_ports = 1, .ids = dup_ids(pucch_beam_ids, 2)};
    cb[NR_BEAMS_PUSCH] = (nr_channel_beams_t){.num_ports = NUM_UL_PORTS, .ids = dup_ids(&pusch_beam_ids[0][0], 2 * NUM_UL_PORTS)};
  }
  for (int i = 0; i < 2 * NUM_DL_PORTS; i++)
    conf.spatial_stream_index[i] = i;

  const nr_rlc_configuration_t rlc_config = {0};
  RC.nb_nr_macrlc_inst = 1;
  gNB_MAC_INST *mac = mac_top_init_gNB(ngran_gNB, &rlc_config);
  nr_cell_sched_t *cell = nr_mac_cell_alloc(mac, scc);
  nr_mac_cell_config_scc(cell, scc, &conf);
  const plmn_id_t plmn = {.mcc = 1, .mnc = 1, .mnc_digit_length = 2};
  nr_mac_configure_sib1(cell, &plmn, 12345678, 1);

  NR_beam_info_t *bi = &cell->beam_info;
  NR_Sched_Rsp_t *rsp = calloc_or_fail(1, sizeof(*rsp));
  nfapi_nr_dl_tti_request_body_t *dl = &rsp->DL_req.dl_tti_request_body;
  const int slots_per_frame = cell->frame_structure.numb_slots_frame;
  memset(counts, 0, NUM_PDU_COUNTS * sizeof(*counts));
  for (int frame = 0; frame < 4; frame++) {
    for (int slot = 0; slot < slots_per_frame; slot++) {
      reset_sched_response(rsp, frame, slot, 0, 0);
      for (int b = 0; b < bi->config.beams_per_period; b++) {
        memset(cell->common_channels.vrb_map[b], 0, sizeof(uint16_t) * MAX_BWP_SIZE);
        memset(cell->common_channels.vrb_map_UL[b], 0, sizeof(uint16_t) * MAX_BWP_SIZE * cell->vrb_map_UL_size);
        memset(bi->beam_allocation[b], 0xff, sizeof(*bi->beam_allocation[b]) * bi->beam_allocation_size);
      }
      clear_nr_nfapi_information(cell, frame, slot);
      schedule_nr_mib(cell, frame, slot, &rsp->DL_req);
      schedule_nr_sib1(cell, frame, slot, &rsp->DL_req, &rsp->TX_req);
      for (int i = 0; i < dl->nPDUs; i++) {
        nfapi_nr_dl_tti_request_pdu_t *pdu = &dl->dl_tti_pdu_list[i];
        bool ok = true;
        if (pdu->PDUType == NFAPI_NR_DL_TTI_SSB_PDU_TYPE) {
          const nfapi_nr_dl_tti_ssb_pdu_rel15_t *s = &pdu->ssb_pdu.ssb_pdu_rel15;
          const nfapi_nr_tx_precoding_and_beamforming_t *pb = &s->precoding_and_beamforming;
          ok = pb->dig_bf_interfaces == 1
               && check_beams("SSB", per_channel, NR_BEAMS_SSB, s->SsbBlockIndex, pb->prgs_list[0].dig_bf_interface_list, 1);
          counts[SSB_PDUS]++;
        } else if (pdu->PDUType == NFAPI_NR_DL_TTI_PDCCH_PDU_TYPE) {
          const nfapi_nr_dl_tti_pdcch_pdu_rel15_t *p = &pdu->pdcch_pdu.pdcch_pdu_rel15;
          for (int d = 0; ok && d < p->numDlDci; d++) {
            const nfapi_nr_tx_precoding_and_beamforming_t *pb = &p->dci_pdu[d].precodingAndBeamforming;
            ok = pb->dig_bf_interfaces == 1
                 && check_beams("DCI", per_channel, NR_BEAMS_PDCCH, -1, pb->prgs_list[0].dig_bf_interface_list, 1);
            counts[DCIS]++;
          }
        } else if (pdu->PDUType == NFAPI_NR_DL_TTI_PDSCH_PDU_TYPE) {
          // scheduled with DCI 1_0: on the PDCCH beam
          const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *p = &pdu->pdsch_pdu.pdsch_pdu_rel15;
          const nfapi_nr_tx_precoding_and_beamforming_t *pb = &p->precodingAndBeamforming;
          const nfapi_nr_dig_bf_interface_t *beams = pb->prgs_list[0].dig_bf_interface_list;
          ok = pb->dig_bf_interfaces == p->param_v4.spatialStreamsCw[0].numSpatialStreamIndices
               && check_beams("SIB1 PDSCH", per_channel, NR_BEAMS_PDCCH, -1, beams, pb->dig_bf_interfaces);
          counts[SIB1_PDSCH_PDUS]++;
        }
        if (!ok) {
          printf("%d.%d DL PDU type %d: wrong beams\n", frame, slot, pdu->PDUType);
          return false;
        }
      }

      nfapi_nr_ul_tti_request_t *ul = &cell->UL_tti_req_ahead[ul_buffer_index(frame, slot, slots_per_frame, cell->UL_tti_req_ahead_size)];
      ul->n_pdus = 0;
      schedule_nr_prach(mac, cell, frame, slot);
      for (int i = 0; i < ul->n_pdus; i++) {
        if (ul->pdus_list[i].pdu_type != NFAPI_NR_UL_CONFIG_PRACH_PDU_TYPE)
          continue;
        const nfapi_nr_ul_beamforming_t *b = &ul->pdus_list[i].prach_pdu.beamforming;
        const nfapi_nr_dig_bf_interface_t *beams = b->prgs_list[0].dig_bf_interface_list;
        /* per-port PUSCH beams: the ports of each concurrent beam, like the spatial stream indices,
         * otherwise one ID per concurrent beam; a beam without occasion here is left 0 */
        const int per_beam = per_channel ? NUM_UL_PORTS : 1;
        const int num_beams = ul->pdus_list[i].prach_pdu.param_v4.numSpatialStreamIndices / NUM_UL_PORTS;
        bool ok = b->dig_bf_interface == num_beams * per_beam;
        int num_filled = 0;
        for (int k = 0; ok && k < num_beams; k++) {
          if (beams[k * per_beam].beam_idx == 0)
            continue;
          ok = check_beams("PRACH", per_channel, NR_BEAMS_PUSCH, -1, &beams[k * per_beam], per_beam);
          num_filled++;
        }
        if (!ok || num_filled == 0) {
          printf("%d.%d PRACH: %d beam IDs for %d beam(s)\n", frame, slot, b->dig_bf_interface, num_beams);
          return false;
        }
        counts[PRACH_PDUS]++;
      }
    }
  }

  /* UE PDSCH on spatial beam 2: with DCI 1_1 one beam ID per logical port, on the 4 ports of a
   * precoded PDSCH or a 1-port one, with DCI 1_0 the PDCCH beam */
  NR_UE_info_t *UE = calloc_or_fail(1, sizeof(*UE));
  UE->current_DL_BWP.scs = 1;
  UE->sc_info.dl_bw_tbslbrm = 106;
  for (int fmt = 0; fmt < 2; fmt++) {
    UE->current_DL_BWP.dci_format = fmt ? NR_DL_DCI_FORMAT_1_1 : NR_DL_DCI_FORMAT_1_0;
    const nr_beam_channel_t channel = fmt ? NR_BEAMS_PDSCH : NR_BEAMS_PDCCH;
    for (int n = 1; n <= NUM_DL_PORTS; n += NUM_DL_PORTS - 1) {
      const NR_sched_pdsch_t sched = {
          .alloc_type = PDSCH_TYPE1,
          .bwp_info = {.bwpStart = 0, .bwpSize = 106},
          .rbSize = 10,
          .mcs = 9,
          .R = 6160,
          .Qm = 4,
          .tb_size = 500,
          .nrOfLayers = 1,
          .tda_info = {.startSymbolIndex = 2, .nrOfSymbols = 12},
          .ant_port_idx = {.numSpatialStreamIndices = n, .spatialStreamIndices = {0, 1, 2, 3}},
      };
      nfapi_nr_dl_tti_request_pdu_t pdu = {0};
      const nfapi_nr_dl_tti_pdsch_pdu_rel15_t *p = prepare_pdsch_pdu(&pdu, cell, UE, &sched, NULL, false, 0, 0x1234, 2, 1, 0);
      const nfapi_nr_tx_precoding_and_beamforming_t *pb = &p->precodingAndBeamforming;
      const nfapi_nr_dig_bf_interface_t *beams = pb->prgs_list[0].dig_bf_interface_list;
      if (pb->dig_bf_interfaces != n || !check_beams("UE PDSCH", per_channel, channel, 1, beams, n)) {
        printf("%d-port PDSCH, DCI 1_%d: %d beam IDs\n", n, fmt, pb->dig_bf_interfaces);
        return false;
      }
      counts[UE_PDSCH_PDUS]++;
    }
  }
  free(UE);
  free(rsp);
  return true;
}
