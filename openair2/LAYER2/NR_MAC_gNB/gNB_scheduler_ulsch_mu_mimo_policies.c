/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "gNB_scheduler_ulsch_mu_mimo_policies.h"
#include "LAYER2/NR_MAC_gNB/mac_proto.h"
#include "executables/softmodem-common.h"
#include "common/utils/nr/nr_common.h"
#include "utils.h"
#include <openair2/UTIL/OPT/opt.h>
#include "LAYER2/nr_rlc/nr_rlc_oai_api.h"
#include <math.h>
#include "common/utils/alg/find.h"

// Computes cross correlation coefficient of a UE pair based on the SRS channel estimates
// Currently supports single layer UEs only
static float nr_srs_pair_correlation(const nr_srs_eff_channel_info_t *a, const nr_srs_eff_channel_info_t *b, float threshold)
{
  // Check if the measurements are valid
  if (!a->valid || !b->valid)
    return 1.0f;

  // Supports only single layer UEs
  if (a->num_layers != 1 || b->num_layers != 1)
    return 1.0f;

  // Check for number of PRGs and receive antennas
  if (a->num_rx != b->num_rx || a->num_prg != b->num_prg) {
    LOG_E(NR_MAC, "SRS geometry mismatch (rx antennas %u/%u, PRGs %u/%u)\n", a->num_rx, b->num_rx, a->num_prg, b->num_prg);
    return 1.0f;
  }

  const int nrx = a->num_rx;
  const int nprg = a->num_prg;
  float rho_max = 0.0f;

  // Compute cross-correlation per PRG
  int num_valid_prg = 0;
  for (int p = 0; p < nprg; p++) {
    int64_t cross_re = 0, cross_im = 0;
    int64_t norm_h_a = 0, norm_h_b = 0;

    for (int r = 0; r < nrx; r++) {
      // layer index is 0: rank 1
      const c16_t h_a = a->h_srs_eff[p][0][r];
      const c16_t h_b = b->h_srs_eff[p][0][r];
      // conj(h_a) * h_b
      cross_re += (int64_t)h_a.r * h_b.r + (int64_t)h_a.i * h_b.i;
      cross_im += (int64_t)h_a.r * h_b.i - (int64_t)h_a.i * h_b.r;
      norm_h_a += (int64_t)h_a.r * h_a.r + (int64_t)h_a.i * h_a.i;
      norm_h_b += (int64_t)h_b.r * h_b.r + (int64_t)h_b.i * h_b.i;
    }

    if (norm_h_a == 0 || norm_h_b == 0)
      continue;

    num_valid_prg++;

    //       || h_a^H * h_b ||
    // rho = -----------------
    //       ||h_a|| * ||h_b||
    const double numerator = (double)cross_re * cross_re + (double)cross_im * cross_im;
    const double denominator = (double)norm_h_a * (double)norm_h_b;
    double rho2 = numerator / denominator;
    if (rho2 > 1.0)
      rho2 = 1.0;

    const float rho = sqrtf((float)rho2);
    if (rho > rho_max)
      rho_max = rho;

    // Worst-PRG check with early-out: one aligned PRG is enough to reject.
    if (rho_max > threshold)
      return rho_max;
  }

  if (num_valid_prg == 0)
    return 1.0f;

  return rho_max;
}

static bool eq_partner_rnti(const void *value, const void *it)
{
  return *(const rnti_t *)value == ((const nr_mu_orthogonal_partner_t *)it)->partner_rnti;
}

// this UE's cached pairing entry for partner_rnti, NULL if none
static nr_mu_orthogonal_partner_t *nr_mu_list_find(seq_arr_t *list, rnti_t partner_rnti)
{
  elm_arr_t e = find_if(list, &partner_rnti, eq_partner_rnti);
  return e.found ? e.it : NULL;
}

static void nr_mu_list_remove(seq_arr_t *list, rnti_t partner_rnti)
{
  nr_mu_orthogonal_partner_t *p = nr_mu_list_find(list, partner_rnti);
  if (p)
    seq_arr_erase(list, p);
}

static void nr_mu_list_insert_or_update(seq_arr_t *list, rnti_t partner_rnti, bool orthogonal, float rho, fsn_t srs_time)
{
  if (!orthogonal) {
    nr_mu_list_remove(list, partner_rnti);
    return;
  }
  nr_mu_orthogonal_partner_t entry = {.partner_rnti = partner_rnti, .rho = rho, .srs_time = srs_time};
  nr_mu_orthogonal_partner_t *p = nr_mu_list_find(list, partner_rnti);
  if (p) {
    *p = entry;
    return;
  }
  if (seq_arr_size(list) < NR_MU_MIMO_MAX_TRACKED_PARTNERS) {
    seq_arr_push_back(list, &entry, sizeof(entry));
    return;
  }
  // full: keep the most orthogonal partners
  nr_mu_orthogonal_partner_t *worst = seq_arr_front(list);
  for (nr_mu_orthogonal_partner_t *it = worst; it != seq_arr_end(list); it = seq_arr_next(list, it))
    if (it->rho > worst->rho)
      worst = it;
  if (rho < worst->rho)
    *worst = entry;
}

void nr_mu_update_pair_cache(gNB_MAC_INST *mac, nr_cell_sched_t *cell, NR_UE_info_t *UE)
{
  const int max_age_slots = cell->ul_mu_mimo_srs_max_age_slots;
  const float threshold = cell->radio_config.ul_mu_mimo_corr_threshold;
  NR_UE_sched_ctrl_t *sched_ctrl = &UE->UE_sched_ctrl;
  const nr_srs_eff_channel_info_t *sig = &sched_ctrl->srs_eff_channel_info;

  FOR_EACH_CONNECTED_UE (&mac->UE_info, other) {
    if (other == UE || other->pcell != UE->pcell)
      continue;

    NR_UE_sched_ctrl_t *other_ctrl = &other->UE_sched_ctrl;
    const nr_srs_eff_channel_info_t *other_sig = &other_ctrl->srs_eff_channel_info;

    bool orthogonal = false;
    float rho = 1.0f;
    fsn_t older = {0};
    // the correlation compares two rank-1 channels: a multi-layer UE would need a subspace overlap metric
    if (sig->valid && other_sig->valid && sig->num_layers == 1 && other_sig->num_layers == 1) {
      const int gap = fsn_get_diff(other_sig->time, sig->time);
      // the pair is as old as the older of the two SRS reports
      older = gap > 0 ? sig->time : other_sig->time;
      if (abs(gap) <= max_age_slots) {
        rho = nr_srs_pair_correlation(sig, other_sig, threshold);
        orthogonal = rho < threshold;
      }
    }
    nr_mu_list_insert_or_update(&sched_ctrl->mu_orthogonal_partners, other->rnti, orthogonal, rho, older);
    nr_mu_list_insert_or_update(&other_ctrl->mu_orthogonal_partners, UE->rnti, orthogonal, rho, older);
  }
}

void nr_mu_invalidate_pair_cache(NR_UEs_t *UEs, rnti_t disconnected_rnti)
{
  FOR_EACH_CONNECTED_UE (UEs, other)
    nr_mu_list_remove(&other->UE_sched_ctrl.mu_orthogonal_partners, disconnected_rnti);
}

static bool mu_orthogonality_check(const nr_ul_candidate_t *a, const nr_ul_candidate_t *b, float *rho_out)
{
  if (a->sched_pusch.nrOfLayers + b->sched_pusch.nrOfLayers > a->UE->UE_sched_ctrl.srs_eff_channel_info.num_rx)
    return false;

  // Lookup if the pair is orthogonal
  seq_arr_t *list = &a->UE->UE_sched_ctrl.mu_orthogonal_partners;
  const nr_mu_orthogonal_partner_t *p = nr_mu_list_find(list, b->UE->rnti);
  if (!p)
    return false;
  *rho_out = p->rho;
  return true;
}
