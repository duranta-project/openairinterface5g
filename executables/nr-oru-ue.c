/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#define _GNU_SOURCE
#include "nr-oru-ue.h"
#include <complex.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "common/utils/shm_iq_channel/shm_fd_iq_channel.h"
#include "openair1/SIMULATION/TOOLS/cdl_channel.h"
#include "PHY/MODULATION/nr_modulation.h"
#include "PHY/TOOLS/tools_defs.h"
#include "common/utils/LOG/log.h"
#include "common/utils/assertions.h"
#include "common/utils/system.h"

// Q12: 18 dB of headroom above unit gain for fading peaks, less what the ports can add (ues->shift)
#define CHANNEL_SHIFT 12
#define MAX_UE_ANT 8

// A UE's channel through the ports: DL G[ue_nb_rx][nb_ports][n_re], then, unless the UL weights
// are the DL ones, UL G[ue_nb_tx][nb_ports][n_re] (otherwise the first ue_nb_tx DL rows)
typedef struct {
  c16_t *h[2]; ///< the active one is read, the other rewritten once its readers are gone
  int active;
  int readers[2]; ///< readers holding h[b] (acquire_model())
  bool built;
  cdl_channel_t *cdl;
  double scale; ///< CDL: to Q12 at unit average power per TXRU, fixed at the first computation
  struct timespec updated;
} ue_model_t;

struct oru_ue {
  oru_ue_config_t cfg;
  NR_DL_FRAME_PARMS fp;
  int nb_txru;
  int n_re;
  int nb_ports;
  int shift; ///< channel coefficients in Q(shift): CHANNEL_SHIFT less the ports' and gains' headroom
  cd_t *w_dl; ///< [nb_ports][nb_txru]
  cd_t *w_ul; ///< [nb_ports][nb_txru], w_dl if equal
  ShmFDIQChannel *channel;
  bool started;
  oru_ue_channel_model_t *params; ///< [num_ues]
  ue_model_t *models; ///< [num_ues]
  double (*txru_pos)[3];
  double (*ue_pos)[3];
  double *txru_slant; ///< NULL: single polarization
  double *ue_slant;
  pthread_mutex_t publish_lock;
  uint64_t published; ///< the channel's current symbol
  bool dl_late_warned;
  bool prach_warned;
  pthread_t model_thread;
  volatile int stop;
};

static double uniform(struct drand48_data *rng)
{
  double u;
  drand48_r(rng, &u);
  return u;
}

static int16_t sat16(int32_t v)
{
  return v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : v;
}

static size_t dl_size(const oru_ue_t *ues)
{
  return (size_t)ues->cfg.ue_nb_rx * ues->nb_ports * ues->n_re;
}

static size_t model_size(const oru_ue_t *ues)
{
  const int ul_rows = ues->w_ul == ues->w_dl ? 0 : ues->cfg.ue_nb_tx;
  return (size_t)(ues->cfg.ue_nb_rx + ul_rows) * ues->nb_ports * ues->n_re;
}

// UE c's G (DL first) for reading, NULL until built; give it back with release_model(). The
// model thread does not rewrite a buffer while it has readers.
static const c16_t *acquire_model(oru_ue_t *ues, int c, int *b)
{
  ue_model_t *m = &ues->models[c];
  if (!__atomic_load_n(&m->built, __ATOMIC_ACQUIRE))
    return NULL;
  for (;;) {
    const int a = __atomic_load_n(&m->active, __ATOMIC_SEQ_CST);
    __atomic_add_fetch(&m->readers[a], 1, __ATOMIC_SEQ_CST);
    // Still active: the model thread will see this reader before rewriting it
    if (__atomic_load_n(&m->active, __ATOMIC_SEQ_CST) == a) {
      *b = a;
      return m->h[a];
    }
    __atomic_sub_fetch(&m->readers[a], 1, __ATOMIC_SEQ_CST);
  }
}

static void release_model(oru_ue_t *ues, int c, int b)
{
  __atomic_sub_fetch(&ues->models[c].readers[b], 1, __ATOMIC_SEQ_CST);
}

// Model thread: the inactive buffer, once its last reader is gone
static c16_t *spare_model(ue_model_t *m)
{
  const int b = !m->active;
  while (__atomic_load_n(&m->readers[b], __ATOMIC_SEQ_CST))
    sched_yield();
  return m->h[b];
}

static void activate_spare(ue_model_t *m)
{
  __atomic_store_n(&m->active, !m->active, __ATOMIC_SEQ_CST);
}

static const c16_t *ul_part(const oru_ue_t *ues, const c16_t *h)
{
  return ues->w_ul == ues->w_dl ? h : h + dl_size(ues);
}

static void quantize(const cd_t *G, size_t n, double scale, c16_t *h)
{
  for (size_t i = 0; i < n; i++)
    h[i] = (c16_t){sat16(lround(G[i].r * scale)), sat16(lround(G[i].i * scale))};
}

// H[r][t] = a exp(j phi_r) if t = r % nb_txru, else 0, folded into the ports
static void flat_model(oru_ue_t *ues, ue_model_t *m, const oru_ue_channel_model_t *p, struct drand48_data *rng)
{
  const int nb_rx = ues->cfg.ue_nb_rx, P = ues->nb_ports, ntx = ues->nb_txru;
  const double amplitude = (1 << ues->shift) * pow(10, p->gain_db / 20);
  double complex hr[nb_rx];
  for (int r = 0; r < nb_rx; r++)
    hr[r] = amplitude * cexp(I * 2 * M_PI * uniform(rng));
  c16_t *h = spare_model(m);
  for (int ul = 0; ul < 2; ul++) {
    if (ul && ues->w_ul == ues->w_dl)
      break;
    const cd_t *w = ul ? ues->w_ul : ues->w_dl;
    const int rows = ul ? ues->cfg.ue_nb_tx : nb_rx;
    c16_t *g = ul ? h + dl_size(ues) : h;
    for (int r = 0; r < rows; r++) {
      for (int q = 0; q < P; q++) {
        const cd_t wt = w[q * ntx + r % ntx];
        const double complex v = hr[r] * (wt.r + I * wt.i);
        const c16_t c = {sat16(lround(creal(v))), sat16(lround(cimag(v)))};
        c16_t *row = g + ((size_t)r * P + q) * ues->n_re;
        for (int k = 0; k < ues->n_re; k++)
          row[k] = c;
      }
    }
  }
  activate_spare(m);
}

static void cdl_update(oru_ue_t *ues, ue_model_t *m, double gain_db)
{
  const channel_path_t *paths;
  const int np = cdl_channel_paths(m->cdl, &paths);
  const int ntx = ues->nb_txru, P = ues->nb_ports;
  const antenna_array_t tx = {ntx, (const double(*)[3])ues->txru_pos, ANTENNA_PATTERN_TR38901, ues->txru_slant};
  const antenna_array_t rx = {ues->cfg.ue_nb_rx, (const double(*)[3])ues->ue_pos, ANTENNA_PATTERN_ISOTROPIC, ues->ue_slant};
  const antenna_array_t rx_ul = {ues->cfg.ue_nb_tx, (const double(*)[3])ues->ue_pos, ANTENNA_PATTERN_ISOTROPIC, ues->ue_slant};
  const double scs = 15e3 * (1 << ues->fp.numerology_index);
  const double f0 = -ues->n_re / 2 * scs;
  if (m->scale == 0) {
    // Unit average power per UE antenna and TXRU, whatever the ports
    const size_t n = (size_t)rx.num_elements * ntx * ues->n_re;
    cd_t *H = malloc(n * sizeof(*H));
    cd_t *identity = calloc((size_t)ntx * ntx, sizeof(*identity));
    AssertFatal(H && identity, "OOM\n");
    for (int t = 0; t < ntx; t++)
      identity[t * ntx + t] = (cd_t){1, 0};
    beam_channel_response(paths, np, &tx, identity, ntx, &rx, f0, scs, ues->n_re, H);
    double power = 0;
    for (size_t i = 0; i < n; i++)
      power += H[i].r * H[i].r + H[i].i * H[i].i;
    m->scale = (1 << ues->shift) * pow(10, gain_db / 20) / sqrt(power / n);
    free(identity);
    free(H);
  }
  cd_t *G = malloc(dl_size(ues) * sizeof(*G));
  AssertFatal(G, "OOM\n");
  beam_channel_response(paths, np, &tx, ues->w_dl, P, &rx, f0, scs, ues->n_re, G);
  c16_t *h = spare_model(m);
  quantize(G, dl_size(ues), m->scale, h);
  if (ues->w_ul != ues->w_dl) {
    const size_t n = (size_t)rx_ul.num_elements * P * ues->n_re;
    beam_channel_response(paths, np, &tx, ues->w_ul, P, &rx_ul, f0, scs, ues->n_re, G);
    quantize(G, n, m->scale, h + dl_size(ues));
  }
  free(G);
  activate_spare(m);
}

static double seconds_since(const struct timespec *t)
{
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (now.tv_sec - t->tv_sec) + (now.tv_nsec - t->tv_nsec) * 1e-9;
}

static const char *model_name(oru_ue_channel_model_type_t t)
{
  static const char *names[] = {"flat", "CDL-A", "CDL-B", "CDL-C", "CDL-D", "CDL-E"};
  return t <= ORU_UE_CHANNEL_MODEL_CDL_E ? names[t] : "?";
}

static void build_model(oru_ue_t *ues, int c)
{
  ue_model_t *m = &ues->models[c];
  const oru_ue_channel_model_t *p = &ues->params[c];
  struct drand48_data rng;
  srand48_r(p->seed, &rng);
  cdl_channel_free(m->cdl);
  m->cdl = NULL;
  m->scale = 0;
  if (p->type == ORU_UE_CHANNEL_MODEL_FLAT) {
    flat_model(ues, m, p, &rng);
    LOG_I(PHY, "[oru-ue] UE %d: flat channel model, %.1f dB\n", c, p->gain_db);
    return;
  }
  const double aod = (uniform(&rng) * 120 - 60) * M_PI / 180;
  const double zod = (90 + uniform(&rng) * 10 - 5) * M_PI / 180;
  const double heading = uniform(&rng) * 2 * M_PI;
  const double velocity[3] = {p->speed_mps * cos(heading), p->speed_mps * sin(heading), 0};
  long seed;
  lrand48_r(&rng, &seed);
  const cdl_channel_config_t cdl = {.model = (cdl_model_t)(p->type - ORU_UE_CHANNEL_MODEL_CDL_A),
                                    .delay_spread_s = p->delay_spread_ns * 1e-9,
                                    .carrier_hz = ues->fp.dl_CarrierFreq,
                                    .seed = seed};
  m->cdl = cdl_channel_create(&cdl);
  cdl_channel_set_geometry(m->cdl, aod, zod, velocity);
  cdl_update(ues, m, p->gain_db);
  clock_gettime(CLOCK_MONOTONIC, &m->updated);
  LOG_I(PHY,
        "[oru-ue] UE %d: %s channel model, DS %.0f ns, %.1f m/s, %.1f dB, AoD %.0f deg\n",
        c,
        model_name(p->type),
        p->delay_spread_ns,
        p->speed_mps,
        p->gain_db,
        aod * 180 / M_PI);
}

// Builds the UEs' channel models, then moves their CDL on; rests 1 ms per round.
static void *model_thread(void *arg)
{
  oru_ue_t *ues = arg;
  for (int c = 0; c < ues->cfg.num_ues && !ues->stop; c++) {
    build_model(ues, c);
    __atomic_store_n(&ues->models[c].built, true, __ATOMIC_RELEASE);
  }
  while (!ues->stop) {
    for (int c = 0; c < ues->cfg.num_ues && !ues->stop; c++) {
      ue_model_t *m = &ues->models[c];
      if (m->cdl) {
        cdl_channel_advance(m->cdl, seconds_since(&m->updated));
        clock_gettime(CLOCK_MONOTONIC, &m->updated);
        cdl_update(ues, m, ues->params[c].gain_db);
      }
    }
    usleep(1000);
  }
  return NULL;
}

// Q15 port weights as doubles; NULL: port p = TXRU p
static cd_t *port_weights(const c16_t *w, int nb_ports, int nb_txru)
{
  cd_t *d = calloc((size_t)nb_ports * nb_txru, sizeof(*d));
  AssertFatal(d, "OOM\n");
  for (int p = 0; p < nb_ports; p++)
    for (int t = 0; t < nb_txru; t++)
      if (w)
        d[p * nb_txru + t] = (cd_t){w[p * nb_txru + t].r / 32768.0, w[p * nb_txru + t].i / 32768.0};
      else
        d[p * nb_txru + t] = (cd_t){p == t, 0};
  return d;
}

oru_ue_t *oru_ue_create(const oru_ue_config_t *cfg, const NR_DL_FRAME_PARMS *fp, int nb_txru)
{
  AssertFatal(cfg->num_ues >= 1, "%d UEs\n", cfg->num_ues);
  AssertFatal(cfg->ue_nb_rx >= 1 && cfg->ue_nb_rx <= MAX_UE_ANT && cfg->ue_nb_tx >= 1 && cfg->ue_nb_tx <= cfg->ue_nb_rx,
              "UE antennas %d RX / %d TX: 1 to %d, TX among the RX ones\n",
              cfg->ue_nb_rx,
              cfg->ue_nb_tx,
              MAX_UE_ANT);
  AssertFatal(fp->N_RB_DL == fp->N_RB_UL, "O-RU with UEs: TDD carrier, %d DL / %d UL RBs\n", fp->N_RB_DL, fp->N_RB_UL);
  const int txru_cols = cfg->txru_cols ? cfg->txru_cols : nb_txru / cfg->txru_rows;
  AssertFatal(cfg->txru_rows >= 1 && cfg->txru_rows * txru_cols == nb_txru,
              "TXRU array %d x %d for %d TXRUs\n",
              cfg->txru_rows,
              txru_cols,
              nb_txru);
  for (int c = 0; c < cfg->num_ues; c++)
    AssertFatal(cfg->models[c].type <= ORU_UE_CHANNEL_MODEL_CDL_E, "UE %d channel model %d\n", c, cfg->models[c].type);
  oru_ue_t *ues = calloc(1, sizeof(*ues));
  AssertFatal(ues, "OOM\n");
  ues->cfg = *cfg;
  ues->fp = *fp;
  ues->nb_txru = nb_txru;
  ues->n_re = fp->N_RB_DL * NR_NB_SC_PER_RB;
  const oru_ue_ports_t *ports = &cfg->ports;
  ues->nb_ports = ports->dl || ports->ul ? ports->nb_ports : nb_txru;
  AssertFatal(ues->nb_ports >= 1, "%d O-RU ports\n", ues->nb_ports);
  ues->w_dl = port_weights(ports->dl, ues->nb_ports, nb_txru);
  const bool same = ports->dl == ports->ul
                    || (ports->dl && ports->ul && !memcmp(ports->dl, ports->ul, (size_t)ues->nb_ports * nb_txru * sizeof(c16_t)));
  if (same) {
    ues->w_ul = ues->w_dl;
  } else {
    ues->w_ul = port_weights(ports->ul, ues->nb_ports, nb_txru);
  }
  ues->cfg.ports = (oru_ue_ports_t){0};
  // Coherent bound of a coefficient at unit gain per TXRU: the ports' largest sum |w|, the largest
  // positive gain. Its bits come out of the coefficients' resolution so that they never clip.
  double bound = 1;
  for (int p = 0; p < ues->nb_ports; p++) {
    double sum_dl = 0, sum_ul = 0;
    for (int t = 0; t < nb_txru; t++) {
      sum_dl += hypot(ues->w_dl[p * nb_txru + t].r, ues->w_dl[p * nb_txru + t].i);
      sum_ul += hypot(ues->w_ul[p * nb_txru + t].r, ues->w_ul[p * nb_txru + t].i);
    }
    bound = fmax(bound, fmax(sum_dl, sum_ul));
  }
  double max_gain_db = 0;
  for (int c = 0; c < cfg->num_ues; c++)
    max_gain_db = fmax(max_gain_db, cfg->models[c].gain_db);
  const int headroom = (int)ceil(log2(bound * pow(10, max_gain_db / 20)) - 1e-9);
  ues->shift = CHANNEL_SHIFT - (headroom > 0 ? headroom : 0);
  AssertFatal(ues->shift >= 4, "ports and gains up to %.1f dB: too much for the channel's resolution\n", 20 * log10(bound) + max_gain_db);
  pthread_mutex_init(&ues->publish_lock, NULL);
  ues->params = malloc(cfg->num_ues * sizeof(*ues->params));
  ues->models = calloc(cfg->num_ues, sizeof(*ues->models));
  AssertFatal(ues->params && ues->models, "OOM\n");
  memcpy(ues->params, cfg->models, cfg->num_ues * sizeof(*ues->params));
  ues->cfg.models = ues->params;
  for (int c = 0; c < cfg->num_ues; c++)
    for (int b = 0; b < 2; b++)
      ues->models[c].h[b] = malloc16_clear_or_fail(model_size(ues) * sizeof(c16_t));
  ues->txru_pos = calloc(nb_txru, sizeof(*ues->txru_pos));
  const int nb_ue_ant = max(cfg->ue_nb_rx, cfg->ue_nb_tx);
  ues->ue_pos = calloc(nb_ue_ant, sizeof(*ues->ue_pos));
  AssertFatal(ues->txru_pos && ues->ue_pos, "OOM\n");
  antenna_array_upa_positions(1, nb_ue_ant, 0.5, 0.5, ues->ue_pos);
  if (cfg->cross_pol) {
    AssertFatal(cfg->txru_rows % 2 == 0, "cross-polarized TXRUs need an even number of rows, not %d\n", cfg->txru_rows);
    const int rows = cfg->txru_rows / 2;
    double(*half)[3] = calloc(rows * txru_cols, sizeof(*half));
    ues->txru_slant = calloc(nb_txru, sizeof(*ues->txru_slant));
    ues->ue_slant = calloc(nb_ue_ant, sizeof(*ues->ue_slant));
    AssertFatal(half && ues->txru_slant && ues->ue_slant, "OOM\n");
    antenna_array_upa_positions(rows, txru_cols, cfg->txru_dv, cfg->txru_dh, half);
    for (int t = 0; t < nb_txru; t++) {
      memcpy(ues->txru_pos[t], half[t % (rows * txru_cols)], sizeof(half[0]));
      ues->txru_slant[t] = (t < rows * txru_cols ? 45 : -45) * M_PI / 180;
    }
    free(half);
    for (int a = 0; a < nb_ue_ant; a++)
      ues->ue_slant[a] = (a % 2) * M_PI / 2;
  } else {
    antenna_array_upa_positions(cfg->txru_rows, txru_cols, cfg->txru_dv, cfg->txru_dh, ues->txru_pos);
  }
  LOG_I(PHY,
        "[oru-ue] %d UEs x %d RX / %d TX, TXRU array %d x %d%s, %d ports, beam gain up to %.1f dB, channel in Q%d\n",
        cfg->num_ues,
        cfg->ue_nb_rx,
        cfg->ue_nb_tx,
        cfg->txru_rows,
        txru_cols,
        cfg->cross_pol ? " cross-polarized" : "",
        ues->nb_ports,
        20 * log10(bound),
        ues->shift);
  threadCreate(&ues->model_thread, model_thread, ues, "oru_ue_model", -1, OAI_PRIORITY_RT_LOW);
  return ues;
}

bool oru_ue_channel_ready(oru_ue_t *ues, int ue)
{
  return __atomic_load_n(&ues->models[ue].built, __ATOMIC_ACQUIRE);
}

void oru_ue_start(oru_ue_t *ues, uint64_t first_symbol)
{
  const NR_DL_FRAME_PARMS *fp = &ues->fp;
  const ShmFDIQGeometry geo = {.n_re_dl = ues->n_re,
                               .n_re_ul = ues->n_re,
                               .nb_ant_dl = ues->cfg.num_ues * ues->cfg.ue_nb_rx,
                               .nb_ant_ul = ues->cfg.num_ues * ues->cfg.ue_nb_tx,
                               .ring_symbols = FD_CHANNEL_RING_SLOTS * fp->symbols_per_slot,
                               .nb_clients = ues->cfg.num_ues,
                               .nb_msg = 2 * ues->cfg.num_ues,
                               .msg_max_size = sizeof(fd_channel_prach_t)};
  ues->channel = shm_fd_iq_channel_create(ues->cfg.channel_name, &geo, first_symbol);
  ues->published = first_symbol;
  __atomic_store_n(&ues->started, true, __ATOMIC_RELEASE);
  const uint64_t spf = (uint64_t)fp->slots_per_frame * fp->symbols_per_slot;
  LOG_I(PHY, "[oru-ue] FD channel %s started at frame %lu, symbol %lu\n", ues->cfg.channel_name, first_symbol / spf, first_symbol % spf);
}

void oru_ue_dl_symbol(oru_ue_t *ues, uint64_t symbol, const oru_ue_run_t *runs, int nb_runs)
{
  if (!__atomic_load_n(&ues->started, __ATOMIC_ACQUIRE))
    return;
  const int n_re = ues->n_re;
  const int nb_rx = ues->cfg.ue_nb_rx, P = ues->nb_ports;
  c16_t y[nb_rx][n_re] __attribute__((aligned(32)));
  const c16_t *yp[nb_rx];
  for (int r = 0; r < nb_rx; r++)
    yp[r] = y[r];
  for (int c = 0; c < ues->cfg.num_ues; c++) {
    int b;
    const c16_t *h = acquire_model(ues, c, &b);
    if (!h)
      continue;
    memset(y, 0, sizeof(y));
    for (int r = 0; r < nb_rx; r++) {
      for (int i = 0; i < nb_runs; i++) {
        const oru_ue_run_t *run = &runs[i];
        const c16_t *g = h + ((size_t)r * P + run->port) * n_re + run->re;
        multadd_cpx_vector(run->iq, g, &y[r][run->re], run->len, ues->shift);
      }
    }
    release_model(ues, c, b);
    const IQChannelErrorType ret = shm_fd_iq_channel_tx(ues->channel, symbol, c * nb_rx, nb_rx, yp);
    if (ret != CHANNEL_NO_ERROR && !ues->dl_late_warned) {
      ues->dl_late_warned = true;
      LOG_W(PHY,
            "[oru-ue] DL symbol %lu %s (published up to %lu): dropped (warned once)\n",
            symbol,
            ret == CHANNEL_ERROR_TOO_LATE ? "after its air time" : "too far ahead",
            __atomic_load_n(&ues->published, __ATOMIC_RELAXED));
    }
  }
}

void oru_ue_dl_publish(oru_ue_t *ues, uint64_t end)
{
  pthread_mutex_lock(&ues->publish_lock);
  if (end > ues->published) {
    shm_fd_iq_channel_produce(ues->channel, end - ues->published);
    __atomic_store_n(&ues->published, end, __ATOMIC_RELEASE);
  }
  pthread_mutex_unlock(&ues->publish_lock);
}

// Newest published symbol at (frame % 1024, slot, symbol)
static uint64_t published_symbol(oru_ue_t *ues, int frame, int slot, int symbol)
{
  const uint64_t sps = ues->fp.symbols_per_slot;
  const uint64_t period = 1024 * ues->fp.slots_per_frame * sps;
  const uint64_t wanted = ((uint64_t)frame * ues->fp.slots_per_frame + slot) * sps + symbol;
  const uint64_t now = __atomic_load_n(&ues->published, __ATOMIC_ACQUIRE);
  const uint64_t s = now - now % period + wanted;
  return s < now ? s : s - period;
}

size_t oru_ue_ul_samples(const oru_ue_t *ues)
{
  return (size_t)ues->cfg.num_ues * ues->cfg.ue_nb_tx * ues->n_re;
}

bool oru_ue_ul_read(oru_ue_t *ues, int frame, int slot, int symbol, c16_t *ul)
{
  if (!__atomic_load_n(&ues->started, __ATOMIC_ACQUIRE))
    return false;
  const uint64_t abs_symbol = published_symbol(ues, frame, slot, symbol);
  const int nb_tx = ues->cfg.ue_nb_tx;
  for (int c = 0; c < ues->cfg.num_ues; c++) {
    c16_t *up[nb_tx];
    for (int t = 0; t < nb_tx; t++)
      up[t] = ul + ((size_t)c * nb_tx + t) * ues->n_re;
    if (shm_fd_iq_channel_rx(ues->channel, abs_symbol, c * nb_tx, nb_tx, up) != CHANNEL_NO_ERROR)
      memset(up[0], 0, (size_t)nb_tx * ues->n_re * sizeof(c16_t));
  }
  return true;
}

void oru_ue_ul_port(oru_ue_t *ues, const c16_t *ul, int port, int re, int len, c16_t *out)
{
  memset(out, 0, len * sizeof(c16_t));
  const int n_re = ues->n_re, nb_tx = ues->cfg.ue_nb_tx, P = ues->nb_ports;
  for (int c = 0; c < ues->cfg.num_ues; c++) {
    int b;
    const c16_t *h = acquire_model(ues, c, &b);
    if (!h)
      continue;
    const c16_t *g = ul_part(ues, h);
    for (int t = 0; t < nb_tx; t++)
      multadd_cpx_vector(ul + ((size_t)c * nb_tx + t) * n_re + re, g + ((size_t)t * P + port) * n_re + re, out, len, ues->shift);
    release_model(ues, c, b);
  }
}

void oru_ue_prach(oru_ue_t *ues,
                  int frame,
                  int slot,
                  int k,
                  int dftlen,
                  int n_zc,
                  int nb_out,
                  const int *ports,
                  c16_t (*rxsigF)[NR_PRACH_SEQ_LEN_L])
{
  for (int o = 0; o < nb_out; o++)
    memset(rxsigF[o], 0, n_zc * sizeof(c16_t));
  if (!__atomic_load_n(&ues->started, __ATOMIC_ACQUIRE))
    return;
  const uint64_t abs_symbol = published_symbol(ues, frame, slot, 0);
  const int n_re = ues->n_re, P = ues->nb_ports;
  const int nb_msg = shm_fd_iq_channel_geometry(ues->channel)->nb_msg;
  for (int e = 0; e < nb_msg; e++) {
    fd_channel_prach_t p;
    size_t len;
    if (shm_fd_iq_channel_rx_msg(ues->channel, abs_symbol, e, &p, sizeof(p), &len) != CHANNEL_NO_ERROR)
      continue;
    if (p.ue < 0 || p.ue >= ues->cfg.num_ues || p.n_zc > FD_CHANNEL_PRACH_MAX_BINS)
      continue;
    if (p.dftlen != dftlen || p.k != k || p.n_zc != n_zc) {
      if (!ues->prach_warned)
        LOG_W(PHY,
              "[oru-ue] UE %d PRACH at bin %d of %d (%d long), the O-RU expects bin %d of %d (%d long): dropped (warned once)\n",
              p.ue,
              p.k,
              p.dftlen,
              p.n_zc,
              k,
              dftlen,
              n_zc);
      ues->prach_warned = true;
      continue;
    }
    int buf;
    const c16_t *h = acquire_model(ues, p.ue, &buf);
    if (!h)
      continue;
    const c16_t *g = ul_part(ues, h); // UE antenna 0
    for (int j = 0; j < n_zc; j++) {
      // The bin's frequency on the RE grid: dftlen bins and fft_size REs span the same sample rate
      const int b = (k + j) % dftlen;
      const int s = b < dftlen / 2 ? b : b - dftlen;
      int re = n_re / 2 + (int)lround((double)s * ues->fp.ofdm_symbol_size / dftlen);
      re = re < 0 ? 0 : re >= n_re ? n_re - 1 : re;
      for (int o = 0; o < nb_out; o++) {
        if (ports[o] < 0 || ports[o] >= P)
          continue;
        const c16_t hv = g[(size_t)ports[o] * n_re + re];
        const int32_t r = ((int32_t)hv.r * p.bins[j].r - (int32_t)hv.i * p.bins[j].i) >> ues->shift;
        const int32_t i = ((int32_t)hv.r * p.bins[j].i + (int32_t)hv.i * p.bins[j].r) >> ues->shift;
        rxsigF[o][j] = (c16_t){sat16(rxsigF[o][j].r + r), sat16(rxsigF[o][j].i + i)};
      }
    }
    release_model(ues, p.ue, buf);
  }
}

void oru_ue_destroy(oru_ue_t *ues)
{
  if (!ues)
    return;
  ues->stop = 1;
  pthread_join(ues->model_thread, NULL);
  shm_fd_iq_channel_destroy(ues->channel);
  for (int c = 0; c < ues->cfg.num_ues; c++) {
    free(ues->models[c].h[0]);
    free(ues->models[c].h[1]);
    cdl_channel_free(ues->models[c].cdl);
  }
  free(ues->models);
  free(ues->params);
  free(ues->txru_pos);
  free(ues->ue_pos);
  free(ues->txru_slant);
  free(ues->ue_slant);
  if (ues->w_ul != ues->w_dl)
    free(ues->w_ul);
  free(ues->w_dl);
  pthread_mutex_destroy(&ues->publish_lock);
  free(ues);
}
