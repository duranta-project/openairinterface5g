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
  if (!UE->nrUE_config.ntn_config.is_ntn)
    return;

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

static void get_service_link_geometry(const fapi_nr_ntn_config_t *ntn_config_params,
                                      position_t pos_ue,
                                      int ms_since_epoch,
                                      double *distance,
                                      double *vel_sat_ue)
{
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

  // calculate directional vector from SAT to UE
  const position_t dir_sat_ue = {pos_ue.X - pos_sat.X, pos_ue.Y - pos_sat.Y, pos_ue.Z - pos_sat.Z};

  *distance = sqrt(dir_sat_ue.X * dir_sat_ue.X + dir_sat_ue.Y * dir_sat_ue.Y + dir_sat_ue.Z * dir_sat_ue.Z);
  // Project the satellite velocity onto the direction towards the UE.
  *vel_sat_ue = *distance > 0 ? (vel_sat.X * dir_sat_ue.X + vel_sat.Y * dir_sat_ue.Y + vel_sat.Z * dir_sat_ue.Z) / *distance : 0;
}

// Common TA and the service-link round trip are both in ms. Keep the same
// calculation for serving-cell uplink timing and neighbour downlink prediction.
static double get_round_trip_ms(const fapi_nr_ntn_config_t *ntn, double distance, int ms)
{
  return 2000 * distance / SPEED_OF_LIGHT + ntn->N_common_ta_adj + ntn->N_common_ta_drift * ms / 1e6
         + ntn->N_common_ta_drift_variant * ((int64_t)ms * ms) / 1e9;
}

void nr_ntn_dl_prediction(const fapi_nr_ntn_config_t *ntn,
                          position_t position,
                          int64_t subframe,
                          double dl_freq,
                          double *delay_ms,
                          double *doppler_hz)
{
  const int64_t epoch = ntn->epoch_subframe + ntn->epoch_sfn * 10 + (int64_t)ntn->epoch_hfn * 10240;
  const int ms = subframe - epoch; // a future epoch gives a negative interval
  double distance, velocity;
  get_service_link_geometry(ntn, position, ms, &distance, &velocity);
  *delay_ms = get_round_trip_ms(ntn, distance, ms) / 2;
  *doppler_hz = (velocity / (SPEED_OF_LIGHT - velocity)) * dl_freq;
}

// calculate TA and Doppler based on the NTN-Config, if abs_subframe_tx < 0 then apply only Doppler
void apply_ntn_timing_advance_and_doppler(PHY_VARS_NR_UE *UE, const NR_DL_FRAME_PARMS *fp, int abs_subframe_tx)
{
  const fapi_nr_ntn_config_t *ntn_config_params = &UE->nrUE_config.ntn_config;

  // Preserve the total DL frequency correction when clearing the NTN Doppler shift.
  if (!ntn_config_params->is_ntn) {
    if (abs_subframe_tx >= 0)
      UE->timing_advance_ntn = 0;
    UE->freq_offset += UE->dl_Doppler_shift;
    UE->dl_Doppler_shift = 0;
    UE->ul_Doppler_shift = 0;
    return;
  }

  const int abs_subframe_epoch =
      ntn_config_params->epoch_subframe + ntn_config_params->epoch_sfn * 10 + ntn_config_params->epoch_hfn * 10240;
  const int ms_since_epoch = abs_subframe_tx < 0 ? 0 : abs_subframe_tx - abs_subframe_epoch;

  // Without ephemeris the UE can still apply the common TA, but cannot infer a range or Doppler shift.
  double distance = 0;
  double vel_sat_ue = 0;
  if (ntn_config_params->has_ephemeris)
    get_service_link_geometry(ntn_config_params, UE->position, ms_since_epoch, &distance, &vel_sat_ue);

  // calculate DL Doppler shift (moving source)
  const double dl_Doppler_shift = (vel_sat_ue / (SPEED_OF_LIGHT - vel_sat_ue)) * fp->dl_CarrierFreq;

  // calculate UL Doppler shift (moving target)
  const double ul_Doppler_shift = (vel_sat_ue / SPEED_OF_LIGHT) * fp->ul_CarrierFreq;

  if (abs_subframe_tx >= 0)
    UE->timing_advance_ntn = get_round_trip_ms(ntn_config_params, distance, ms_since_epoch) * fp->samples_per_subframe;

  UE->freq_offset -= dl_Doppler_shift - UE->dl_Doppler_shift;
  UE->dl_Doppler_shift = dl_Doppler_shift;
  UE->ul_Doppler_shift = ul_Doppler_shift;

  if (abs_subframe_tx < 0) {
    LOG_I(PHY,
          "satellite velocity towards UE = %f m/s, DL Doppler shift = %f kHz, UL Doppler shift = %f kHz\n",
          vel_sat_ue,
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

  *duration_rx_to_tx = get_nrUE_params()->ue_capability_rx2tx + (koffset << mu);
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
