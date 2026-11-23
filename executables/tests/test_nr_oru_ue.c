/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*
 * O-RU UE south side against UEs on its FD channel. Flat: DL/UL reciprocity, antenna
 * mapping, silence, PRACH and its configuration check. CDL: per-RE reciprocity for each UE
 * antenna. Per-UE
 * channel models. The O-RU codebook folded into the channel.
 */

#include <assert.h>
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "executables/nr-oru-ue.h"
#include <pthread.h>
#include "common/utils/shm_iq_channel/shm_fd_iq_channel.h"
#include "common/utils/LOG/log.h"

#define FFT 512
#define N_RB 24
#define N_RE (N_RB * 12)
#define SPS 14
#define SPF 20

static unsigned seed = 1;

static void fill_random(c16_t *x, int n)
{
  for (int i = 0; i < n; i++)
    x[i] = (c16_t){rand_r(&seed) % 8001 - 4000, rand_r(&seed) % 8001 - 4000};
}

static double complex cx(c16_t v)
{
  return v.r + I * v.i;
}

// y = g x over n entries: g by least squares; true when the residual is within rounding.
static bool scaled(const c16_t *x, const c16_t *y, int n, double complex *g)
{
  double complex num = 0;
  double den = 0;
  for (int i = 0; i < n; i++) {
    num += cx(y[i]) * conj(cx(x[i]));
    den += cabs(cx(x[i])) * cabs(cx(x[i]));
  }
  *g = num / den;
  double worst = 0;
  for (int i = 0; i < n; i++)
    worst = fmax(worst, cabs(cx(y[i]) - *g * cx(x[i])));
  return worst <= 2;
}

static bool silent(const c16_t *y, int n)
{
  for (int i = 0; i < n; i++)
    if (y[i].r || y[i].i)
      return false;
  return true;
}

// Per RE gains y[k] / x[k]
static void gains(const c16_t *x, const c16_t *y, double complex *g)
{
  for (int k = 0; k < N_RE; k++)
    g[k] = cx(y[k]) / cx(x[k]);
}

static void wait_ready(oru_ue_t *ues, int ue)
{
  for (int i = 0; i < 5000 && !oru_ue_channel_ready(ues, ue); i++)
    usleep(1000);
  assert(oru_ue_channel_ready(ues, ue));
}

typedef struct {
  oru_ue_t *ues;
  uint64_t end;
} nudge_t;

static void *nudge(void *arg)
{
  nudge_t *n = arg;
  usleep(20000);
  oru_ue_dl_publish(n->ues, n->end);
  return NULL;
}

// Connects as UE ue; connecting needs a moving current symbol, so the O-RU publishes up to end
// meanwhile.
static ShmFDIQChannel *attach(oru_ue_t *ues, const char *name, int ue, uint64_t end)
{
  nudge_t n = {ues, end};
  pthread_t t;
  pthread_create(&t, NULL, nudge, &n);
  ShmFDIQChannel *ch = shm_fd_iq_channel_connect(name, 2000);
  pthread_join(t, NULL);
  assert(ch);
  wait_ready(ues, ue);
  return ch;
}

// DL symbol with one stream per port over the whole carrier
static void dl_ports(oru_ue_t *ues, uint64_t symbol, const c16_t *const *x, int nb_ports)
{
  oru_ue_run_t runs[nb_ports];
  for (int p = 0; p < nb_ports; p++)
    runs[p] = (oru_ue_run_t){.port = p, .re = 0, .len = N_RE, .iq = x[p]};
  oru_ue_dl_symbol(ues, symbol, runs, nb_ports);
}

// UL symbol at each port p into out[p] (NULL: skipped)
static bool ul_ports(oru_ue_t *ues, int frame, int slot, int symbol, c16_t *const *out, int nb_ports)
{
  c16_t *ul = aligned_alloc(32, (oru_ue_ul_samples(ues) * sizeof(c16_t) + 31) & ~31);
  const bool ok = oru_ue_ul_read(ues, frame, slot, symbol, ul);
  for (int p = 0; ok && p < nb_ports; p++)
    if (out[p])
      oru_ue_ul_port(ues, ul, p, 0, N_RE, out[p]);
  free(ul);
  return ok;
}

// Two UEs on a flat channel model: one at 0 dB, one at -6 dB.
static void per_ue_gain(const NR_DL_FRAME_PARMS *fp)
{
  char name[64];
  snprintf(name, sizeof(name), "test_nr_oru_ue_gain_%d", getpid());
  const oru_ue_channel_model_t models[2] = {{.type = ORU_UE_CHANNEL_MODEL_FLAT, .seed = 1},
                                           {.type = ORU_UE_CHANNEL_MODEL_FLAT, .gain_db = -6, .seed = 2}};
  const oru_ue_config_t cfg = {.channel_name = name, .num_ues = 2, .ue_nb_rx = 1, .ue_nb_tx = 1, .models = models, .txru_rows = 1};
  oru_ue_t *ues = oru_ue_create(&cfg, fp, 1);
  const uint64_t first_slot = 3000 * SPF;
  oru_ue_start(ues, first_slot * SPS);
  ShmFDIQChannel *a = attach(ues, name, 0, first_slot * SPS + 1);
  ShmFDIQChannel *b = attach(ues, name, 1, first_slot * SPS + 2);
  const uint64_t sym = (first_slot + 1) * SPS;
  c16_t x[N_RE] __attribute__((aligned(32)));
  fill_random(x, N_RE);
  const c16_t *re[1] = {x};
  dl_ports(ues, sym, re, 1);
  oru_ue_dl_publish(ues, sym + 1);
  c16_t y[N_RE];
  c16_t *dst[1] = {y};
  double complex g;
  assert(shm_fd_iq_channel_rx(a, sym, 0, 1, dst) == CHANNEL_NO_ERROR);
  assert(scaled(x, y, N_RE, &g) && fabs(cabs(g) - 1) < 0.01);
  assert(shm_fd_iq_channel_rx(b, sym, 1, 1, dst) == CHANNEL_NO_ERROR);
  assert(scaled(x, y, N_RE, &g) && fabs(cabs(g) - pow(10, -6.0 / 20)) < 0.01);
  shm_fd_iq_channel_destroy(a);
  shm_fd_iq_channel_destroy(b);
  oru_ue_destroy(ues);
}

// CDL-A, not moving: the model thread's updates leave it as it is.
static void reciprocity(const NR_DL_FRAME_PARMS *fp)
{
  char name[64];
  snprintf(name, sizeof(name), "test_nr_oru_ue_cdl_%d", getpid());
  const oru_ue_channel_model_t model = {.type = ORU_UE_CHANNEL_MODEL_CDL_A, .delay_spread_ns = 300, .speed_mps = 0, .seed = 3};
  const oru_ue_config_t cfg = {.channel_name = name,
                               .num_ues = 1,
                               .ue_nb_rx = 2,
                               .ue_nb_tx = 2,
                               .models = &model,
                               .txru_rows = 1,
                               .txru_cols = 2,
                               .txru_dv = 0.5,
                               .txru_dh = 0.5};
  oru_ue_t *ues = oru_ue_create(&cfg, fp, 2);
  const uint64_t first_slot = 2000 * SPF;
  oru_ue_start(ues, first_slot * SPS);
  ShmFDIQChannel *c = attach(ues, name, 0, first_slot * SPS + 1);
  // Constant REs: the gains are the channel itself (no division by small values)
  c16_t x[N_RE] __attribute__((aligned(32))), zero[N_RE] __attribute__((aligned(32)));
  for (int k = 0; k < N_RE; k++)
    x[k] = (c16_t){3000, -2000};
  memset(zero, 0, sizeof(zero));
  // DL from each TXRU alone, UL from each UE antenna alone in the next slot
  const uint64_t sym = (first_slot + 1) * SPS;
  for (int a = 0; a < 2; a++) {
    const c16_t *re[2] = {a == 0 ? x : zero, a == 1 ? x : zero};
    dl_ports(ues, sym + a, re, 2);
  }
  const uint64_t ul_slot = first_slot + 2;
  for (int t = 0; t < 2; t++) {
    const c16_t *up[2] = {t == 0 ? x : zero, t == 1 ? x : zero};
    assert(shm_fd_iq_channel_tx(c, ul_slot * SPS + t, 0, 2, up) == CHANNEL_NO_ERROR);
  }
  oru_ue_dl_publish(ues, (ul_slot + 1) * SPS);
  double complex dl[2][2][N_RE]; // [UE antenna][TXRU]
  c16_t y[2][N_RE];
  c16_t *dst[2] = {y[0], y[1]};
  double power = 0;
  for (int a = 0; a < 2; a++) {
    assert(shm_fd_iq_channel_rx(c, sym + a, 0, 2, dst) == CHANNEL_NO_ERROR);
    gains(x, y[0], dl[0][a]);
    gains(x, y[1], dl[1][a]);
    for (int k = 0; k < N_RE; k++)
      power += pow(cabs(dl[0][a][k]), 2) + pow(cabs(dl[1][a][k]), 2);
  }
  // Unit average power per UE antenna and TXRU
  assert(fabs(power / (4 * N_RE) - 1) < 0.01);
  c16_t a0[N_RE] __attribute__((aligned(32))), a1[N_RE] __attribute__((aligned(32)));
  c16_t *ant[2] = {a0, a1};
  double spread = 0, worst = 0;
  for (int t = 0; t < 2; t++) {
    assert(ul_ports(ues, (ul_slot / SPF) % 1024, ul_slot % SPF, t, ant, 2));
    for (int a = 0; a < 2; a++) {
      double complex ul[N_RE];
      gains(x, ant[a], ul);
      for (int k = 0; k < N_RE; k++) {
        worst = fmax(worst, cabs(ul[k] - dl[t][a][k]));
        spread = fmax(spread, cabs(dl[t][a][k] - dl[t][a][0]));
      }
    }
  }
  assert(spread > 0.1); // frequency selective
  assert(worst < 0.002); // rounding of the two products
  shm_fd_iq_channel_destroy(c);
  oru_ue_destroy(ues);
}

static void fill_small(c16_t *x, int n, int amplitude)
{
  for (int i = 0; i < n; i++)
    x[i] = (c16_t){rand_r(&seed) % (2 * amplitude + 1) - amplitude, rand_r(&seed) % (2 * amplitude + 1) - amplitude};
}

// Error power of y against ref, without the mean error (the truncating fixed-point products leave
// a constant offset of about half an LSB per product summed), and ref's power
static void error_power(const double complex *ref, const c16_t *y, int n, double *err, double *power)
{
  double complex mean = 0;
  for (int k = 0; k < n; k++)
    mean += (cx(y[k]) - ref[k]) / n;
  for (int k = 0; k < n; k++) {
    *err += pow(cabs(cx(y[k]) - ref[k] - mean), 2);
    *power += pow(cabs(ref[k]), 2);
  }
}

static double nmse(const double complex *ref, const c16_t *y, int n)
{
  double err = 0, power = 0;
  error_power(ref, y, n, &err, &power);
  assert(power > 0);
  return err / power;
}

// The codebook folded into the channel: 2 ports on 32 TXRUs (DL weights W, UL weights V, full
// scale) give what the TXRU-domain channel gives with the beamforming done explicitly, for 2 UEs
// of 2 antennas: DL, UL in PRB runs, PRACH. Port 0 is a beam on UE 0 (30 dB at one RE), which the
// coefficients must hold without clipping.
static void codebook_ports(const NR_DL_FRAME_PARMS *fp)
{
  enum { NTX = 32, NP = 2, NU = 2, NANT = 2, SIG = 150 };
  const oru_ue_channel_model_t models[NU] = {{.type = ORU_UE_CHANNEL_MODEL_CDL_C, .delay_spread_ns = 100, .seed = 5},
                                             {.type = ORU_UE_CHANNEL_MODEL_CDL_A, .delay_spread_ns = 300, .seed = 6}};
  oru_ue_config_t cfg = {.num_ues = NU, .ue_nb_rx = NANT, .ue_nb_tx = NANT, .models = models, .txru_rows = 4, .txru_dv = 0.5, .txru_dh = 0.5};
  char name_txru[64], name_ports[64];
  snprintf(name_txru, sizeof(name_txru), "test_nr_oru_ue_txru_%d", getpid());
  snprintf(name_ports, sizeof(name_ports), "test_nr_oru_ue_ports_%d", getpid());
  cfg.channel_name = name_txru;
  oru_ue_t *txru = oru_ue_create(&cfg, fp, NTX);
  const uint64_t first_slot = 4000 * SPF;
  oru_ue_start(txru, first_slot * SPS);
  ShmFDIQChannel *ct = attach(txru, name_txru, 0, first_slot * SPS + 1);
  wait_ready(txru, 1);

  // UE 0's channel from each TXRU at RE K0: one TXRU at a time, a symbol each
  enum { K0 = N_RE / 3 };
  static c16_t one[N_RE] __attribute__((aligned(32))), none[N_RE] __attribute__((aligned(32)));
  for (int k = 0; k < N_RE; k++)
    one[k] = (c16_t){4000, 0};
  const uint64_t probe = (first_slot + 1) * SPS;
  for (int t = 0; t < NTX; t++) {
    const c16_t *xp[NTX];
    for (int i = 0; i < NTX; i++)
      xp[i] = i == t ? one : none;
    dl_ports(txru, probe + t, xp, NTX);
  }
  oru_ue_dl_publish(txru, (first_slot + 4) * SPS);
  double complex h0[NTX];
  for (int t = 0; t < NTX; t++) {
    c16_t y[NANT][N_RE];
    c16_t *d[NANT] = {y[0], y[1]};
    assert(shm_fd_iq_channel_rx(ct, probe + t, 0, NANT, d) == CHANNEL_NO_ERROR);
    h0[t] = cx(y[0][K0]);
  }
  // Port 0: equal gain on UE 0 at K0, DL and UL; port 1: arbitrary phase ramps
  static c16_t W[NP][NTX], V[NP][NTX];
  for (int t = 0; t < NTX; t++) {
    const double phase0 = -carg(h0[t]), phase_w = 2 * M_PI * 2 * t / 5.0, phase_v = -2 * M_PI * 3 * t / 7.0;
    W[0][t] = V[0][t] = (c16_t){lround(32767 * cos(phase0)), lround(32767 * sin(phase0))};
    W[1][t] = (c16_t){lround(32767 * cos(phase_w)), lround(32767 * sin(phase_w))};
    V[1][t] = (c16_t){lround(32767 * cos(phase_v)), lround(32767 * sin(phase_v))};
  }
  cfg.channel_name = name_ports;
  cfg.ports = (oru_ue_ports_t){.nb_ports = NP, .dl = &W[0][0], .ul = &V[0][0]};
  oru_ue_t *ports = oru_ue_create(&cfg, fp, NTX);
  oru_ue_start(ports, first_slot * SPS);
  ShmFDIQChannel *cp = attach(ports, name_ports, 0, first_slot * SPS + 1);
  wait_ready(ports, 1);

  // DL: port streams s_p, and their TXRU signals x_t = sum_p W[p][t] s_p
  static c16_t sp[NP][N_RE] __attribute__((aligned(32))), x[NTX][N_RE] __attribute__((aligned(32)));
  for (int p = 0; p < NP; p++)
    fill_small(sp[p], N_RE, SIG);
  const c16_t *xp[NTX];
  for (int t = 0; t < NTX; t++) {
    xp[t] = x[t];
    for (int k = 0; k < N_RE; k++) {
      double complex v = 0;
      for (int p = 0; p < NP; p++)
        v += cx(W[p][t]) / 32768 * cx(sp[p][k]);
      x[t][k] = (c16_t){lround(creal(v)), lround(cimag(v))};
    }
  }
  const uint64_t sym = (first_slot + 5) * SPS;
  dl_ports(txru, sym, xp, NTX);
  // Each port in two PRB runs
  oru_ue_run_t runs[2 * NP];
  for (int p = 0; p < NP; p++) {
    runs[2 * p] = (oru_ue_run_t){.port = p, .re = 0, .len = N_RE / 2, .iq = sp[p]};
    runs[2 * p + 1] = (oru_ue_run_t){.port = p, .re = N_RE / 2, .len = N_RE / 2, .iq = sp[p] + N_RE / 2};
  }
  oru_ue_dl_symbol(ports, sym, runs, 2 * NP);
  // UL from both antennas of both UEs, and UE 1's PRACH
  const uint64_t ul_slot = first_slot + 6;
  static c16_t u[NU * NANT][N_RE] __attribute__((aligned(32)));
  for (int i = 0; i < NU * NANT; i++)
    fill_small(u[i], N_RE, SIG);
  const c16_t *up[NU * NANT] = {u[0], u[1], u[2], u[3]};
  assert(shm_fd_iq_channel_tx(ct, ul_slot * SPS, 0, NU * NANT, up) == CHANNEL_NO_ERROR);
  assert(shm_fd_iq_channel_tx(cp, ul_slot * SPS, 0, NU * NANT, up) == CHANNEL_NO_ERROR);
  fd_channel_prach_t prach = {.ue = 1, .dftlen = 1536, .k = 1500, .n_zc = 139};
  fill_small(prach.bins, 139, SIG);
  assert(shm_fd_iq_channel_tx_msg(ct, ul_slot * SPS, &prach, sizeof(prach)) == CHANNEL_NO_ERROR);
  assert(shm_fd_iq_channel_tx_msg(cp, ul_slot * SPS, &prach, sizeof(prach)) == CHANNEL_NO_ERROR);
  oru_ue_dl_publish(txru, (ul_slot + 1) * SPS);
  oru_ue_dl_publish(ports, (ul_slot + 1) * SPS);

  for (int c = 0; c < NU; c++) {
    c16_t yt[NANT][N_RE], yp[NANT][N_RE];
    c16_t *dt[NANT] = {yt[0], yt[1]}, *dp[NANT] = {yp[0], yp[1]};
    assert(shm_fd_iq_channel_rx(ct, sym, c * NANT, NANT, dt) == CHANNEL_NO_ERROR);
    assert(shm_fd_iq_channel_rx(cp, sym, c * NANT, NANT, dp) == CHANNEL_NO_ERROR);
    for (int r = 0; r < NANT; r++) {
      double complex ref[N_RE];
      for (int k = 0; k < N_RE; k++)
        ref[k] = cx(yt[r][k]);
      assert(nmse(ref, yp[r], N_RE) < 1e-4);
    }
  }

  static c16_t zt[NTX][N_RE] __attribute__((aligned(32))), zp[NP][N_RE] __attribute__((aligned(32)));
  c16_t *ztp[NTX];
  for (int a = 0; a < NTX; a++)
    ztp[a] = zt[a];
  const int frame = (ul_slot / SPF) % 1024, slot = ul_slot % SPF;
  assert(ul_ports(txru, frame, slot, 0, ztp, NTX));
  // Each port in two PRB runs
  c16_t *ul = aligned_alloc(32, oru_ue_ul_samples(ports) * sizeof(c16_t));
  assert(oru_ue_ul_read(ports, frame, slot, 0, ul));
  for (int p = 0; p < NP; p++) {
    oru_ue_ul_port(ports, ul, p, 0, N_RE / 2, zp[p]);
    oru_ue_ul_port(ports, ul, p, N_RE / 2, N_RE / 2, zp[p] + N_RE / 2);
  }
  free(ul);
  // Against the ports' total: a port beside the beam is weaker, not less accurate in absolute terms
  double err = 0, power = 0;
  for (int p = 0; p < NP; p++) {
    double complex ref[N_RE];
    for (int k = 0; k < N_RE; k++) {
      ref[k] = 0;
      for (int a = 0; a < NTX; a++)
        ref[k] += cx(V[p][a]) / 32768 * cx(zt[a][k]);
    }
    error_power(ref, zp[p], N_RE, &err, &power);
  }
  assert(err / power < 1e-5);

  static c16_t rt[NTX][NR_PRACH_SEQ_LEN_L], rp[NP][NR_PRACH_SEQ_LEN_L];
  int antennas[NTX];
  for (int a = 0; a < NTX; a++)
    antennas[a] = a;
  oru_ue_prach(txru, frame, slot, 1500, 1536, 139, NTX, antennas, rt);
  const int port_of[NP] = {0, 1};
  oru_ue_prach(ports, frame, slot, 1500, 1536, 139, NP, port_of, rp);
  err = power = 0;
  for (int p = 0; p < NP; p++) {
    double complex ref[139];
    for (int j = 0; j < 139; j++) {
      ref[j] = 0;
      for (int a = 0; a < NTX; a++)
        ref[j] += cx(V[p][a]) / 32768 * cx(rt[a][j]);
    }
    error_power(ref, rp[p], 139, &err, &power);
  }
  assert(err / power < 1e-5);

  shm_fd_iq_channel_destroy(ct);
  shm_fd_iq_channel_destroy(cp);
  oru_ue_destroy(txru);
  oru_ue_destroy(ports);
}

int main(void)
{
  logInit();
  const NR_DL_FRAME_PARMS fp = {.ofdm_symbol_size = FFT,
                                .N_RB_DL = N_RB,
                                .N_RB_UL = N_RB,
                                .symbols_per_slot = SPS,
                                .slots_per_frame = SPF,
                                .numerology_index = 1,
                                .dl_CarrierFreq = 3500000000};
  char name[64];
  snprintf(name, sizeof(name), "test_nr_oru_ue_%d", getpid());
  const oru_ue_channel_model_t models[2] = {{.type = ORU_UE_CHANNEL_MODEL_FLAT, .seed = 1}, {.type = ORU_UE_CHANNEL_MODEL_FLAT, .seed = 2}};
  const oru_ue_config_t cfg = {.channel_name = name, .num_ues = 2, .ue_nb_rx = 2, .ue_nb_tx = 1, .models = models, .txru_rows = 1};
  oru_ue_t *ues = oru_ue_create(&cfg, &fp, 2);
  const uint64_t first_slot = 1000 * SPF;
  oru_ue_start(ues, first_slot * SPS);
  ShmFDIQChannel *c = attach(ues, name, 0, first_slot * SPS + 1);

  // DL: UE antenna r receives TXRU r through the UE's gain and phase
  c16_t x[2][N_RE] __attribute__((aligned(32)));
  fill_random(x[0], N_RE);
  fill_random(x[1], N_RE);
  const c16_t *re[2] = {x[0], x[1]};
  const uint64_t dl_symbol = (first_slot + 1) * SPS + 3;
  dl_ports(ues, dl_symbol, re, 2);
  oru_ue_dl_publish(ues, (first_slot + 2) * SPS);
  c16_t y[2][N_RE];
  c16_t *dst[2] = {y[0], y[1]};
  assert(shm_fd_iq_channel_rx(c, dl_symbol, 0, 2, dst) == CHANNEL_NO_ERROR);
  double complex g[2];
  for (int r = 0; r < 2; r++) {
    assert(scaled(x[r], y[r], N_RE, &g[r]));
    assert(fabs(cabs(g[r]) - 1) < 0.01);
  }
  assert(cabs(g[0] - g[1]) > 0.01); // a phase per antenna pair
  // A symbol nobody wrote is silent
  assert(shm_fd_iq_channel_rx(c, dl_symbol + 2, 0, 2, dst) == CHANNEL_NO_ERROR);
  assert(silent(y[0], N_RE) && silent(y[1], N_RE));

  // UL: the UE's TX antenna 0 (its RX antenna 0) reaches TXRU 0 through the same gain and phase
  const uint64_t ul_slot = first_slot + 3;
  c16_t u[N_RE] __attribute__((aligned(32)));
  fill_random(u, N_RE);
  const c16_t *up = u;
  assert(shm_fd_iq_channel_tx(c, ul_slot * SPS + 4, 0, 1, &up) == CHANNEL_NO_ERROR);
  // PRACH: the sequence from bin 1500 on, wrapping
  fd_channel_prach_t prach = {.ue = 0, .dftlen = 1536, .k = 1500, .n_zc = 139};
  fill_random(prach.bins, 139);
  const c16_t *seq = prach.bins;
  assert(shm_fd_iq_channel_tx_msg(c, ul_slot * SPS, &prach, sizeof(prach)) == CHANNEL_NO_ERROR);
  oru_ue_dl_publish(ues, (ul_slot + 1) * SPS);
  const int frame = (ul_slot / SPF) % 1024, slot = ul_slot % SPF;
  c16_t a0[N_RE] __attribute__((aligned(32))), a1[N_RE] __attribute__((aligned(32)));
  c16_t *ant[2] = {a0, a1};
  assert(ul_ports(ues, frame, slot, 4, ant, 2));
  // The carrier's REs from the lowest subcarrier
  double complex gu;
  assert(scaled(u, a0, N_RE, &gu));
  assert(cabs(gu - g[0]) < 0.01);
  assert(silent(a1, N_RE));
  // A second read gives the same symbol; a symbol the UE did not post is silent
  assert(ul_ports(ues, frame, slot, 4, ant, 2) && scaled(u, a0, N_RE, &gu) && cabs(gu - g[0]) < 0.01);
  assert(ul_ports(ues, frame, slot, 5, ant, 2) && silent(a0, N_RE));

  // PRACH through the same channel
  c16_t rxsigF[2][NR_PRACH_SEQ_LEN_L];
  const int ports[2] = {0, 1};
  oru_ue_prach(ues, frame, slot, 1500, 1536, 139, 2, ports, rxsigF);
  double complex gp;
  assert(scaled(seq, rxsigF[0], 139, &gp));
  assert(cabs(gp - g[0]) < 0.01);
  assert(silent(rxsigF[1], 139));
  const int no_port[2] = {-1, 1};
  oru_ue_prach(ues, frame, slot, 1500, 1536, 139, 2, no_port, rxsigF);
  assert(silent(rxsigF[0], 139) && silent(rxsigF[1], 139));
  oru_ue_prach(ues, frame, slot, 100, 1536, 139, 2, ports, rxsigF); // the O-RU expects another PRACH
  assert(silent(rxsigF[0], 139));

  shm_fd_iq_channel_destroy(c);
  oru_ue_destroy(ues);

  reciprocity(&fp);
  per_ue_gain(&fp);
  codebook_ports(&fp);
  printf("test_nr_oru_ue: OK\n");
  return 0;
}
