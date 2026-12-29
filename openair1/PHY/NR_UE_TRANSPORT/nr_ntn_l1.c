/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "PHY/NR_UE_TRANSPORT/nr_transport_proto_ue.h"
#include "executables/nr-uesoftmodem.h"

void fix_ntn_epoch_hfn(PHY_VARS_NR_UE *UE, int hfn, int frame)
{
  if (!UE->nrUE_config.ntn_config.is_targetcell)
    return;
  UE->nrUE_config.ntn_config.is_targetcell = false;

  const int epoch_frame = UE->nrUE_config.ntn_config.epoch_sfn;
  const int diff1 = (frame - epoch_frame + 1024) % 1024;
  const int diff2 = (epoch_frame - frame + 1024) % 1024;

  int *epoch_hfn = &UE->nrUE_config.ntn_config.epoch_hfn;
  if (diff1 < diff2) { // epoch_frame in the past
    LOG_I(PHY, "epoch is %d frames in the past\n", diff1);
    if (epoch_frame <= frame)
      *epoch_hfn = hfn;
    else
      *epoch_hfn = hfn - 1;
  } else { // epoch_frame in the future
    LOG_I(PHY, "epoch is %d frames in the future\n", diff2);
    if (epoch_frame >= frame)
      *epoch_hfn = hfn;
    else
      *epoch_hfn = hfn + 1;
  }
  LOG_I(PHY, "setting epoch_hfn = %d\n", *epoch_hfn);
}

static int ntn_rx_to_tx_slots(int koffset, int mu)
{
  return get_nrUE_params()->ue_capability_rx2tx + (koffset << mu);
}

typedef struct {
  double distance; // metres
  double sat_speed; // satellite towards UE, m/s
  double ue_speed; // UE towards satellite, m/s
} ntn_link_t;

// The ephemeris is relative to the SIB19 epoch. The UE reports its position on the radio clock.
static ntn_link_t ntn_link(const PHY_VARS_NR_UE *UE, double ms_since_epoch, double ue_elapsed_s)
{
  const fapi_nr_ntn_config_t *ntn_config_params = &UE->nrUE_config.ntn_config;
  const position_t pos_sat_0 = ntn_config_params->pos_sat_0;
  const position_t vel_sat_0 = ntn_config_params->vel_sat_0;

  position_t pos_sat;
  position_t vel_sat;

  const double omega = ntn_config_params->omega;
  if (omega) {
    const double cos_wt = cos(omega * ms_since_epoch);
    const double sin_wt = sin(omega * ms_since_epoch);

    const position_t pos_sat_90 = ntn_config_params->pos_sat_90;
    pos_sat = (position_t){pos_sat_0.X * cos_wt + pos_sat_90.X * sin_wt,
                           pos_sat_0.Y * cos_wt + pos_sat_90.Y * sin_wt,
                           pos_sat_0.Z * cos_wt + pos_sat_90.Z * sin_wt};

    const position_t vel_sat_90 = ntn_config_params->vel_sat_90;
    vel_sat = (position_t){vel_sat_0.X * cos_wt + vel_sat_90.X * sin_wt,
                           vel_sat_0.Y * cos_wt + vel_sat_90.Y * sin_wt,
                           vel_sat_0.Z * cos_wt + vel_sat_90.Z * sin_wt};
  } else {
    pos_sat = (position_t){pos_sat_0.X + vel_sat_0.X * ms_since_epoch / 1000,
                           pos_sat_0.Y + vel_sat_0.Y * ms_since_epoch / 1000,
                           pos_sat_0.Z + vel_sat_0.Z * ms_since_epoch / 1000};
    vel_sat = vel_sat_0;
  }

  const position_t p = UE->position;
  const position_t v = UE->motion.velocity;
  const double w = UE->motion.omega;
  const double a = w ? cos(w * ue_elapsed_s) : 1;
  const double b = w ? sin(w * ue_elapsed_s) / w : ue_elapsed_s;
  const position_t pos_ue = {p.X * a + v.X * b, p.Y * a + v.Y * b, p.Z * a + v.Z * b};
  const double dv = -w * w * b;
  const position_t vel_ue = {v.X * a + p.X * dv, v.Y * a + p.Y * dv, v.Z * a + p.Z * dv};

  // calculate directional vector from SAT to UE
  const position_t dir_sat_ue = {pos_ue.X - pos_sat.X, pos_ue.Y - pos_sat.Y, pos_ue.Z - pos_sat.Z};

  // calculate distance between SAT and UE
  const double distance = sqrt(dir_sat_ue.X * dir_sat_ue.X + dir_sat_ue.Y * dir_sat_ue.Y + dir_sat_ue.Z * dir_sat_ue.Z);

  if (distance == 0)
    return (ntn_link_t){0};

  return (ntn_link_t){
      .distance = distance,
      .sat_speed = (vel_sat.X * dir_sat_ue.X + vel_sat.Y * dir_sat_ue.Y + vel_sat.Z * dir_sat_ue.Z) / distance,
      .ue_speed = -(vel_ue.X * dir_sat_ue.X + vel_ue.Y * dir_sat_ue.Y + vel_ue.Z * dir_sat_ue.Z) / distance,
  };
}

// calculate TA and Doppler based on the NTN-Config, if abs_subframe_tx < 0 then apply only Doppler
void apply_ntn_timing_advance_and_doppler(PHY_VARS_NR_UE *UE, const NR_DL_FRAME_PARMS *fp, int abs_subframe_tx)
{
  const fapi_nr_ntn_config_t *ntn_config_params = &UE->nrUE_config.ntn_config;

  // Handle terrestrial networks
  if (ntn_config_params->cell_specific_k_offset == 0) {
    if (abs_subframe_tx >= 0)
      UE->timing_advance_ntn = 0;
    UE->dl_Doppler_shift = 0;
    UE->ul_Doppler_shift = 0;
    return;
  }

  const int abs_subframe_epoch =
      ntn_config_params->epoch_subframe + ntn_config_params->epoch_sfn * 10 + ntn_config_params->epoch_hfn * 10240;
  const int ms_since_epoch = abs_subframe_tx < 0 ? 0 : abs_subframe_tx - abs_subframe_epoch;

  const position_t v = UE->motion.velocity;
  const bool moving = v.X != 0 || v.Y != 0 || v.Z != 0;
  // MAC clears the satellite state when SIB19 omits the ephemeris. Do not track motion relative to the Earth's centre.
  const position_t sat = ntn_config_params->pos_sat_0;
  const bool common_only = moving && sat.X == 0 && sat.Y == 0 && sat.Z == 0;
  const int samples_per_ms = fp->samples_per_subframe;
  const int mu = fp->numerology_index;
  const double lead_ms =
      abs_subframe_tx < 0 ? 0 : ntn_rx_to_tx_slots(ntn_config_params->cell_specific_k_offset, mu) / (double)(1 << mu);
  double rx_time = 0;
  if (moving) {
    int64_t timestamp = UE->proc.timestamp_rx;
    if (abs_subframe_tx >= 0)
      timestamp = UE->dl_time_origin + (int64_t)abs_subframe_tx * samples_per_ms - llrint(lead_ms * samples_per_ms);
    const int64_t rate = 1000LL * samples_per_ms;
    // Subtract whole seconds first to retain sample precision on radios using a Unix epoch.
    rx_time = (timestamp / rate - UE->motion.time) + (timestamp % rate) / (double)rate;
  }

  const double drift = ntn_config_params->N_common_ta_drift;
  const double variant = ntn_config_params->N_common_ta_drift_variant;
  const double common_rate = drift / 1e6 + variant * (2.0 * ms_since_epoch - lead_ms) / 1e9;
  // One-way common delay at each end of the scheduling interval (TS 38.213 clause 4.2).
  const double common_drift = drift * ms_since_epoch / 1e6;
  const double common_variant = variant * ((int64_t)ms_since_epoch * ms_since_epoch) / 1e9;
  const double feeder_ul = (ntn_config_params->N_common_ta_adj + common_drift + common_variant) / 2;
  const double feeder_dl = feeder_ul - common_rate * lead_ms / 2;
  const double dl_epoch = moving && abs_subframe_tx >= 0 ? ms_since_epoch - lead_ms + feeder_dl : ms_since_epoch;
  const ntn_link_t dl = common_only ? (ntn_link_t){0} : ntn_link(UE, dl_epoch, rx_time);
  ntn_link_t ul = dl;
  if (abs_subframe_tx >= 0) {
    double ta_ms;
    if (moving && !common_only) {
      // The downlink reaches the UE at the measured RX time. The uplink leaves it before the target slot by the total TA.
      ta_ms = feeder_dl + feeder_ul + 2000 * dl.distance / SPEED_OF_LIGHT;
      const double tx_offset_ms = (UE->N_TA_offset + UE->timing_advance) / (double)samples_per_ms;
      // Refine the transmit position without relying on a previous cell's timing advance.
      for (int i = 0; i < 2; i++) {
        const double tx_time = rx_time + (lead_ms - ta_ms - tx_offset_ms) / 1000;
        ul = ntn_link(UE, ms_since_epoch - feeder_ul, tx_time);
        ta_ms = feeder_dl + feeder_ul + 1000 * (dl.distance + ul.distance) / SPEED_OF_LIGHT;
      }
    } else {
      const double dl_delay_change = (common_rate / 2 - dl.sat_speed / SPEED_OF_LIGHT) * lead_ms;
      ta_ms = 2000 * dl.distance / SPEED_OF_LIGHT + ntn_config_params->N_common_ta_adj + common_drift + common_variant
              - dl_delay_change;
    }
    // A mismatched radio epoch can put the predicted transmission before its downlink reference.
    if (!(ta_ms >= 0 && ta_ms * samples_per_ms <= INT_MAX) || (moving && ta_ms >= lead_ms)) {
      if (abs_subframe_tx % 1000 == 0)
        LOG_E(PHY,
              "Ignoring NTN timing advance %.3f ms for a %.3f ms scheduling interval. Check the UE position and time\n",
              ta_ms,
              lead_ms);
      return;
    }
    UE->timing_advance_ntn = ta_ms * samples_per_ms;
  }

  const double dl_Doppler_shift = (dl.sat_speed + dl.ue_speed) / (SPEED_OF_LIGHT - dl.sat_speed) * fp->dl_CarrierFreq;
  const double ul_Doppler_shift = (ul.sat_speed + ul.ue_speed) / (SPEED_OF_LIGHT - ul.ue_speed) * fp->ul_CarrierFreq;

  UE->freq_offset -= dl_Doppler_shift - UE->dl_Doppler_shift;
  UE->dl_Doppler_shift = dl_Doppler_shift;
  UE->ul_Doppler_shift = ul_Doppler_shift;

  if (abs_subframe_tx < 0) {
    LOG_I(PHY,
          "satellite velocity towards UE = %f m/s, DL Doppler shift = %f kHz, UL Doppler shift = %f kHz\n",
          dl.sat_speed,
          dl_Doppler_shift / 1000,
          ul_Doppler_shift / 1000);
  }
}

// apply values based on the NTN-Config
void apply_ntn_config(PHY_VARS_NR_UE *UE,
                      const NR_DL_FRAME_PARMS *fp,
                      int hfn_rx,
                      int frame_rx,
                      int slot_rx,
                      int *duration_rx_to_tx,
                      int *timing_advance,
                      int *ntn_koffset,
                      bool *ntn_targetcell)
{
  // return if there is no pending update
  if (!UE->nrUE_config.ntn_config.params_changed)
    return;

  *ntn_targetcell = UE->nrUE_config.ntn_config.is_targetcell;

  // skip update if it is for the target cell
  if (UE->nrUE_config.ntn_config.is_targetcell)
    return;

  UE->nrUE_config.ntn_config.params_changed = false;

  const fapi_nr_ntn_config_t *ntn_config_params = &UE->nrUE_config.ntn_config;

  const int mu = fp->numerology_index;
  const int koffset = ntn_config_params->cell_specific_k_offset;

  *duration_rx_to_tx = ntn_rx_to_tx_slots(koffset, mu);
  if (koffset > *ntn_koffset)
    *timing_advance += get_samples_slot_duration(fp, slot_rx, (koffset - *ntn_koffset) << mu);
  else if (koffset < *ntn_koffset)
    *timing_advance -= get_samples_slot_duration(fp, slot_rx, (*ntn_koffset - koffset) << mu);
  *ntn_koffset = koffset;

  const int abs_subframe_tx = 10240 * hfn_rx + 10 * frame_rx + ((slot_rx + *duration_rx_to_tx) >> mu);
  apply_ntn_timing_advance_and_doppler(UE, fp, abs_subframe_tx);

  LOG_I(PHY,
        "k_offset: %dms, N_Common_Ta: %fms, drift: %fµs/s, variant: %fµs/s², "
        "timing_advance_ntn: %d samples, DL Doppler shift: %fkHz, UL Doppler shift: %fkHz\n",
        koffset << mu,
        ntn_config_params->N_common_ta_adj,
        ntn_config_params->N_common_ta_drift,
        ntn_config_params->N_common_ta_drift_variant,
        UE->timing_advance_ntn,
        UE->dl_Doppler_shift / 1000,
        UE->ul_Doppler_shift / 1000);
}
