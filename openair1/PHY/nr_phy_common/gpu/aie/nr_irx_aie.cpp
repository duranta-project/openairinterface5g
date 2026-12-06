/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * Inner-RX offload module on the AMD XDNA NPU (AIE2P, Ryzen AI): lib inner_rx_aie.so, --loader.inner_rx.shlibversion
 * _aie. The single-layer receiver and the 2-layer QPSK / 16QAM one (nr_irx_aie_kernel.cc) run on COLS columns of ROWS
 * compute tiles over chunks of T REs. Where it fits, each core takes the same RE range of every symbol, its channel
 * window loaded once for the symbols that share an estimate; otherwise each symbol goes in one slice per column (the
 * first column rotating with the symbol), each column's chunks in groups of ROWS that its memtile splits over its
 * cores; see nr_irx_aie.py for the dataflow and gpu/aie/README.md for an overview. One
 * design per layer count, whose hardware context replaces the other's when a batch needs it. The DMA offsets and sizes
 * follow each batch (lengths, strides, RE maps, scrambling offsets), so the host writes the NPU instruction stream of
 * every run itself: per symbol and column one shim BD per stream, and the BD encoding of mlir-aie (AIEDmaToNpu.cpp,
 * AIETargetNPU.cpp: blockwrite, address patch, queue push, sync). The xclbin and the instruction stream aiecc generated
 * for the design give the transaction header and the shim channel of each stream.
 *
 * Staging: one host-only buffer object per context with the RX staging (each symbol's antenna rows, then the control row
 * of its chunks: header, the RE map where the kernel gathers through it, the scrambling words, written here), the CH,
 * REMAP and SCRAMBLE staging, a zero area for the filler chunks that complete the columns' groups, and the padding the
 * DMA windows read past; the chunk LLRs come back in a second one and are copied into the codeword. alloc_host serves an
 * arena, a third host-only buffer object (rxdataF, for which register_host returns 0), when NR_IRX_AIE_ARENA_MB asks for
 * one: the symbols without an RE map are then copied into the RX staging by the NPU's DMA (the loopback paths of
 * nr_irx_aie.py) at the start of the run, those with one gathered here. Without it (the default) every symbol is gathered
 * here, which costs less CPU and latency than the loopback copy.
 *
 * Environment: NR_IRX_AIE_DIR, directory of irx<nrx>l<layers>c<cols>r<rows>.xclbin and its _insts.bin (default:
 * nr_irx_aie/ next to the module); NR_IRX_AIE_COLS, NR_IRX_AIE_ROWS: the design (default 4 x 4); NR_IRX_AIE_ARENA_MB: the
 * alloc_host arena (default 0: none); NR_IRX_AIE_KEEPALIVE_US: idle time after which an empty run keeps the NPU awake
 * (default 500, 0: none; a run after a few milliseconds idle otherwise starts ~300 us late); NR_IRX_AIE_COMBINED: 0 to load
 * the 1-layer and 2-layer designs separately (one hardware context, swapped when the layer count changes) even where the
 * combined design irx<nrx>l12c<cols>r<rows> (both receivers, chosen per chunk) is there.
 */

#include <dlfcn.h>
#include <unistd.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include "xrt/xrt_bo.h"
#include "xrt/xrt_device.h"
#include "xrt/xrt_hw_context.h"
#include "xrt/xrt_kernel.h"
#include "nr_inner_rx_offload.h"
#include "nr_irx_aie_rec.h"

namespace {

constexpr int NRX = 4; // antennas of the design (fewer: the BDs read 4 rows, the kernel uses nb_rx)
constexpr int T = NR_IRX_AIE_T(NRX), W = NR_IRX_AIE_W(NRX);
constexpr uint32_t REC = NR_IRX_AIE_REC(NRX), HDRW = NR_IRX_AIE_HDR;
constexpr uint32_t OUTW = NR_IRX_AIE_OUT(NRX) / 2; // LLR words per chunk
constexpr uint32_t PAD = 4 * NRX * W; // words past each staging region a window or chunk may read
constexpr uint32_t ZERO = 2 * NRX * W + 64; // the filler chunks' records and windows, the copies' padding
constexpr uint32_t LB = 256; // loopback copy element (nr_irx_aie.py)
constexpr int MAX_COL = 4;

// streams of a column: records, windows, LLRs; the RX copy out of rxdataF and into the staging (shim COLS + column)
enum { S_RX = 0, S_CH, S_OUT, S_LBI, S_LBO, S_N };
constexpr int MM2S = 1, S2MM = 0; // npu.sync direction

struct chan {
  int col, dir, ch;
};

// one NPU transaction (XAie TXN 0.1, as aie-translate --aie-npu-to-binary writes it)
struct txn {
  std::vector<uint32_t> w;
  uint32_t nops = 0;
  void start(uint32_t h0, uint32_t h1)
  {
    w.assign({h0, h1, 0, 0});
    nops = 0;
  }
  void write32(uint32_t a, uint32_t v)
  {
    w.insert(w.end(), {0u, 0u, a, 0u, v, 24u});
    nops++;
  }
  void maskwrite(uint32_t a, uint32_t v, uint32_t m)
  {
    w.insert(w.end(), {3u, 0u, a, 0u, v, m, 28u});
    nops++;
  }
  void blockwrite(uint32_t a, const uint32_t bd[8])
  {
    w.insert(w.end(), {1u, 0u, a, 48u});
    w.insert(w.end(), bd, bd + 8);
    nops++;
  }
  void patch(uint32_t a, int arg, uint32_t plus)
  {
    w.insert(w.end(), {0x81u, 48u, 0u, 0u, 0u, 0u, a, 0u, (uint32_t)arg, 0u, plus, 0u});
    nops++;
  }
  void sync(const chan &c)
  {
    w.insert(w.end(), {0x80u, 16u, (uint32_t)c.dir | (uint32_t)c.col << 16, 1u << 8 | 1u << 16 | (uint32_t)c.ch << 24});
    nops++;
  }
  void finish()
  {
    w[2] = nops;
    w[3] = w.size() * 4;
  }
};

constexpr uint32_t tile(int col)
{
  return (uint32_t)col << 25;
}
constexpr uint32_t ctrl_reg(const chan &c)
{
  return tile(c.col) + 0x1D200 + (c.dir == MM2S ? 0x10 : 0) + c.ch * 8;
}

// a shim DMA task: buffer offset (words) of argument arg, length (words), d0 x d1n rows of stride d1s x steps of d2s
// (words; d0 0: linear), the whole repeated itn times itn steps of its apart (0: once)
struct task {
  int col, s; // stream
  int c0, c1; // chunks [c0, c1) of the column's it feeds
  int arg;
  uint32_t off, len, d0, d1n, d1s, d2s, itn, its;
};

struct design {
  std::string base; // irx<nrx>l<layers>c<cols>r<rows> in the artefact directory
  bool parsed;
  std::unique_ptr<xrt::hw_context> hw;
  xrt::kernel k;
  uint32_t h0, h1, ctrl_id; // transaction header, controller id field of the channels' control registers
  chan c[MAX_COL][S_N];
};

// one NPU run: the tasks of one batch, or of the batches of several contexts
struct plan {
  txn t;
  std::vector<task> tasks; // the RX copies out of rxdataF first, then the others
  std::vector<task> copies;
  struct ret {
    int16_t *dst;
    size_t src, n; // int16 in the output buffer, int16 into dst
    bool slot8; // single-layer 64QAM: the kernel's 4-pair slot per RE, the last pair a filler
  };
  std::vector<ret> chunks; // the LLRs of the chunks (not the fillers) back into the codewords
  std::vector<std::pair<uint32_t, uint32_t>> flush_stage, read_out; // words the host wrote, words of LLRs to read back
  uint64_t flush[NR_IRX_MAX_RX][2]; // per antenna, the words of the arena they read
  int cnt[MAX_COL]; // chunks per column
  unsigned layers; // bit nl: a batch of nl layers
  void clear()
  {
    tasks.clear();
    copies.clear();
    chunks.clear();
    flush_stage.clear();
    read_out.clear();
    for (int a = 0; a < NR_IRX_MAX_RX; a++)
      flush[a][0] = flush[a][1] = 0;
    std::fill(cnt, cnt + MAX_COL, 0);
    layers = 0;
  }
};

} // namespace

// a context: its slices of the staging and output buffer objects, a batch submitted for flush
struct nr_irx_ctx {
  uint32_t base, obase; // words of its staging in g.stage, chunks before its output elements in g.out
  char *stage_h;
  xrt::bo instr;
  plan pl;
  bool busy;
  int nsym; // submitted, 0: none
  nr_irx_sym_t sym[NR_IRX_MAX_SYM];
  nr_irx_params_t p;
};

static struct {
  xrt::device dev;
  design dsg[4]; // per layer count, 3: the combined one; one hardware context at a time (a design takes the 8 columns)
  int cur; // the design with a context (index in dsg), 0: none
  bool combined; // the combined design serves both layer counts
  int cols, rows;
  nr_irx_ctx_t *ctx;
  int n;
  int max_nb_rx;
  uint32_t stride; // REs per staging row
  uint32_t max_col; // chunks per column and batch
  // staging regions (words) in the stage buffer
  uint32_t rx_sz, ch_sz, map_sz, scr_sz; // per symbol (RX and control rows, REMAP), per estimate (CH), per batch (SCRAMBLE)
  uint32_t o_rx, o_ch, o_map, o_scr, o_zero, o_sink, stage_words;
  // the contexts' staging and output, one buffer object each (kernel arguments 3 and 4), sliced per context
  xrt::bo stage, out;
  int16_t *out_h;
  // alloc_host arena
  bool dev_open;
  xrt::bo arena;
  char *arena_h;
  size_t arena_bytes, arena_used;
  // keep-alive: an empty transaction run after keepalive_us idle
  std::atomic<bool> keepalive_on, keepalive_stop; // a detached thread: the PHY may exit without shutdown
  std::atomic<int64_t> last_run_ns;
  xrt::bo empty_instr, empty_arg; // its own buffers: XRT does not bind a buffer another thread syncs
  bool failed;
  pthread_mutex_t lock, dev_lock; // contexts; the hardware context and the runs on it
} g = {.lock = PTHREAD_MUTEX_INITIALIZER, .dev_lock = PTHREAD_MUTEX_INITIALIZER};

static std::string art_dir(void)
{
  if (const char *e = getenv("NR_IRX_AIE_DIR"); e && *e)
    return e;
  Dl_info i;
  if (dladdr((void *)&art_dir, &i) && i.dli_fname) {
    std::string p = i.dli_fname;
    const size_t s = p.rfind('/');
    return (s == std::string::npos ? std::string(".") : p.substr(0, s)) + "/nr_irx_aie";
  }
  return "nr_irx_aie";
}

static bool read_file(const std::string &p, std::vector<uint32_t> &v)
{
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f)
    return false;
  const size_t n = f.tellg();
  f.seekg(0);
  v.resize(n / 4);
  return (bool)f.read((char *)v.data(), n) && n % 4 == 0;
}

// the transaction header, the controller id and the shim channel of each stream from aiecc's instruction stream: per
// fill of nr_irx_aie.py (RX, CH of each column, the copies out of rxdataF, the LLRs of each column, the copies into the
// staging) a BD, its address patch, the control register's controller id and the queue push
static bool parse_template(const std::vector<uint32_t> &v, design &d)
{
  if (v.size() < 4 || v[3] != v.size() * 4)
    return false;
  d.h0 = v[0];
  d.h1 = v[1];
  int s = 0;
  const int n = g.cols * S_N;
  d.ctrl_id = 0;
  for (size_t i = 4, op = 0; op < v[2] && i < v.size(); op++) {
    const uint32_t code = v[i] & 0xff;
    if (code == 0) { // write32: a queue push
      const uint32_t a = v[i + 2], r = a & 0x1ffffff;
      if (s < n && r >= 0x1D204 && r <= 0x1D21C && (r & 4)) {
        const uint32_t o = r - 0x1D204;
        const int C = g.cols, col = s < 2 * C ? s / 2 : s % C;
        const int st = s < 2 * C ? s % 2 : s < 3 * C ? S_LBI : s < 4 * C ? S_OUT : S_LBO;
        d.c[col][st] = (chan){(int)(a >> 25), o >= 0x10 ? MM2S : S2MM, (int)((o & 0xf) / 8)};
        s++;
      }
      i += 6;
    } else if (code == 3) { // maskwrite
      d.ctrl_id = v[i + 4];
      i += 7;
    } else if (code == 1) {
      i += v[i + 3] / 4;
    } else if (code == 0x81) {
      i += 12;
    } else if (code == 0x80) {
      i += 4;
    } else {
      return false;
    }
  }
  return s == n && d.ctrl_id != 0;
}

static std::string design_base(int layers) // layers 12: the combined design
{
  return art_dir() + "/irx" + std::to_string(NRX) + "l" + std::to_string(layers) + "c" + std::to_string(g.cols) + "r"
         + std::to_string(g.rows);
}

// the design for nl layers with the hardware context (the other one's released first); under dev_lock
static design *use_design(int nl)
{
  const int i = g.combined ? 3 : nl;
  design &d = g.dsg[i];
  if (g.cur == i)
    return &d;
  d.base = design_base(i == 3 ? 12 : nl);
  if (!d.parsed) {
    std::vector<uint32_t> tmpl;
    if (!read_file(d.base + "_insts.bin", tmpl) || !parse_template(tmpl, d)) {
      fprintf(stderr, "[inner_rx_aie] no usable %s_insts.bin (set NR_IRX_AIE_DIR, NR_IRX_AIE_COLS / ROWS)\n", d.base.c_str());
      return NULL;
    }
    d.parsed = true;
  }
  if (g.cur) {
    g.dsg[g.cur].k = xrt::kernel();
    g.dsg[g.cur].hw.reset();
    g.cur = 0;
  }
  try {
    xrt::xclbin xb{std::string(d.base + ".xclbin")};
    g.dev.register_xclbin(xb);
    d.hw = std::make_unique<xrt::hw_context>(g.dev, xb.get_uuid());
    d.k = xrt::kernel(*d.hw, "MLIR_AIE");
  } catch (const std::exception &e) {
    fprintf(stderr, "[inner_rx_aie] %s.xclbin: %s\n", d.base.c_str(), e.what());
    return NULL;
  }
  g.cur = i;
  return &d;
}

static int env_int(const char *name, int def)
{
  const char *e = getenv(name);
  return e && *e ? atoi(e) : def;
}

// the device and the single-layer design (by init or the first alloc_host); NULL if none
static design *open_device(void)
{
  if (g.dev_open)
    return g.cur ? &g.dsg[g.cur] : use_design(1);
  g.cols = env_int("NR_IRX_AIE_COLS", 4);
  g.rows = env_int("NR_IRX_AIE_ROWS", 4);
  if (g.cols < 1 || g.cols > MAX_COL || g.rows < 1 || g.rows > 4)
    return NULL;
  try {
    g.dev = xrt::device(0);
  } catch (const std::exception &e) {
    fprintf(stderr, "[inner_rx_aie] no NPU: %s\n", e.what());
    return NULL;
  }
  g.dev_open = true;
  g.combined = env_int("NR_IRX_AIE_COMBINED", 1) && access((design_base(12) + ".xclbin").c_str(), R_OK) == 0;
  return use_design(1);
}

// none by default: staging copies cost less than the loopback copy (README §6.4)
static size_t arena_size(void)
{
  if (!g.arena_h)
    g.arena_bytes = (size_t)env_int("NR_IRX_AIE_ARENA_MB", 0) << 20;
  return g.arena_bytes;
}

// word offset of [p, p + bytes) in the arena, -1 if outside
static long arena_off(const void *p, size_t bytes)
{
  const char *c = (const char *)p;
  return g.arena_h && c >= g.arena_h && c + bytes <= g.arena_h + g.arena_used && (c - g.arena_h) % 4 == 0
             ? (long)((c - g.arena_h) / 4)
             : -1;
}

static int64_t now_ns(void)
{
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// the NPU leaves its active state within milliseconds of idle, and the next run then starts ~300 us late: an empty run
// (a transaction without operations) whenever the device is idle for period_us and not in use
static void keepalive_loop(int period_us)
{
  while (!g.keepalive_stop) {
    std::this_thread::sleep_for(std::chrono::microseconds(period_us / 2));
    if (now_ns() - g.last_run_ns < (int64_t)period_us * 1000 || pthread_mutex_trylock(&g.dev_lock) != 0)
      continue;
    try {
      if (g.cur) {
        design &d = g.dsg[g.cur];
        auto run = d.k(3, g.empty_instr, 16u, g.empty_arg, g.empty_arg, g.empty_arg);
        run.wait(std::chrono::milliseconds(100));
      }
    } catch (const std::exception &e) {
    }
    g.last_run_ns = now_ns();
    pthread_mutex_unlock(&g.dev_lock);
  }
  g.keepalive_on = false;
}

static void keepalive_end(void)
{
  g.keepalive_stop = true;
  while (g.keepalive_on)
    std::this_thread::sleep_for(std::chrono::microseconds(100));
}

extern "C" {

int nr_irx_shutdown(void);

int nr_irx_init(uint32_t max_re_per_symbol, int max_nb_rx, int nb_ctx)
{
  if (g.ctx || nb_ctx < 1 || max_nb_rx < 1 || max_nb_rx > NR_IRX_MAX_RX || max_re_per_symbol == 0 || max_re_per_symbol >= 65536)
    return -1;
  pthread_mutex_lock(&g.dev_lock);
  design *d = open_device();
  pthread_mutex_unlock(&g.dev_lock);
  if (!d)
    return -1;
  g.max_nb_rx = max_nb_rx;
  g.stride = (max_re_per_symbol + 15) & ~15u;
  // a symbol: up to stride / (T / 2) + 1 chunks, its slice of a column one more than its share, the fillers completing
  // the column's group
  g.max_col = NR_IRX_MAX_SYM * ((2 * g.stride / T + 1) / g.cols + 1 + g.rows);
  // the antennas' rows of the PUSCH stride (up to stride), the control row after the design's NRX rows
  g.rx_sz = (NRX + 1) * g.stride + T;
  g.ch_sz = 2 * max_nb_rx * g.stride;
  g.map_sz = g.stride / 2;
  g.scr_sz = NR_IRX_MAX_SYM * g.stride * 16 / 32 + 1;
  g.o_rx = 0;
  g.o_ch = g.o_rx + NR_IRX_MAX_SYM * g.rx_sz + PAD;
  g.o_map = g.o_ch + NR_IRX_MAX_CH * g.ch_sz + PAD;
  g.o_scr = g.o_map + NR_IRX_MAX_SYM * g.map_sz + PAD;
  g.o_zero = g.o_scr + g.scr_sz + PAD;
  g.o_sink = g.o_zero + ZERO; // the padding the copies into the staging write
  g.stage_words = g.o_sink + LB;
  g.ctx = new (std::nothrow) nr_irx_ctx_t[nb_ctx]();
  if (!g.ctx)
    return -1;
  g.n = nb_ctx;
  try {
    g.stage = xrt::bo(g.dev, (size_t)nb_ctx * g.stage_words * 4, XRT_BO_FLAGS_HOST_ONLY, d->k.group_id(3));
    g.out = xrt::bo(g.dev, (size_t)nb_ctx * g.cols * g.max_col * OUTW * 4, XRT_BO_FLAGS_HOST_ONLY, d->k.group_id(4));
    char *stage_h = g.stage.map<char *>();
    g.out_h = g.out.map<int16_t *>();
    memset(stage_h, 0, (size_t)nb_ctx * g.stage_words * 4);
    for (int c = 0; c < nb_ctx; c++) {
      nr_irx_ctx_t *x = &g.ctx[c];
      x->instr = xrt::bo(g.dev, 1 << 20, XCL_BO_FLAGS_CACHEABLE, d->k.group_id(1));
      x->base = c * g.stage_words;
      x->obase = c * g.cols * g.max_col;
      x->stage_h = stage_h + (size_t)x->base * 4;
      g.stage.sync(XCL_BO_SYNC_BO_TO_DEVICE, (size_t)ZERO * 4, (size_t)(x->base + g.o_zero) * 4);
    }
  } catch (const std::exception &e) {
    fprintf(stderr, "[inner_rx_aie] buffers: %s\n", e.what());
    nr_irx_shutdown();
    return -1;
  }
  const int ka = env_int("NR_IRX_AIE_KEEPALIVE_US", 500);
  if (ka > 0) {
    try {
      const design &dd = g.dsg[g.cur];
      const uint32_t e[4] = {dd.h0, dd.h1, 0, 16};
      g.empty_instr = xrt::bo(g.dev, 4096, XCL_BO_FLAGS_CACHEABLE, d->k.group_id(1));
      g.empty_arg = xrt::bo(g.dev, 4096, XRT_BO_FLAGS_HOST_ONLY, d->k.group_id(3));
      memcpy(g.empty_instr.map<uint32_t *>(), e, 16);
      g.empty_instr.sync(XCL_BO_SYNC_BO_TO_DEVICE);
      g.keepalive_stop = false;
      g.last_run_ns = now_ns();
      g.keepalive_on = true;
      std::thread(keepalive_loop, ka).detach();
      static bool registered = false;
      if (!registered) // stopped before the static buffer objects go, if the PHY exits without shutdown
        registered = atexit(keepalive_end) == 0;
    } catch (const std::exception &e) {
      fprintf(stderr, "[inner_rx_aie] keep-alive: %s\n", e.what());
    }
  }
  fprintf(stderr,
          "[inner_rx_aie] %s: single layer and 2-layer QPSK / 16QAM (%s), %d x %d cores, %d Rx design, chunks of %d REs; RX "
          "%s\n",
          g.dev.get_info<xrt::info::device::name>().c_str(),
          g.combined ? "one design" : "a design each",
          g.cols,
          g.rows,
          NRX,
          T,
          arena_size() ? "from rxdataF in alloc_host memory" : "staged by the host");
  return 0;
}

int nr_irx_shutdown(void)
{
  keepalive_end();
  delete[] g.ctx;
  g.ctx = NULL;
  g.stage = xrt::bo();
  g.out = xrt::bo();
  g.n = 0;
  for (int l = 1; l <= 3; l++) {
    g.dsg[l].k = xrt::kernel();
    g.dsg[l].hw.reset();
    g.dsg[l].parsed = false;
  }
  g.cur = 0;
  g.failed = false;
  return 0;
}

bool nr_irx_supported(int nb_layers, int nb_rx, int mod_order, int detector)
{
  (void)detector;
  // 1, 2 or 4 Rx: the kernels' variants; 2 layers: QPSK / 16QAM, whose exact ML is also the CPU's L-best (64 / 256QAM:
  // the CPU's L-best seeds in fp32, which the NPU has no exact equivalent of)
  return !g.failed && (nb_rx == 1 || nb_rx == 2 || nb_rx == 4) && nb_rx <= std::min(NRX, g.max_nb_rx)
         && ((nb_layers == 1 && (mod_order == 2 || mod_order == 4 || mod_order == 6 || mod_order == 8))
             || (nb_layers == 2 && (mod_order == 2 || mod_order == 4)));
}

nr_irx_ctx_t *nr_irx_acquire(void)
{
  nr_irx_ctx_t *x = NULL;
  pthread_mutex_lock(&g.lock);
  for (int c = 0; c < g.n && !x; c++)
    if (!g.ctx[c].busy) {
      x = &g.ctx[c];
      x->busy = true;
    }
  pthread_mutex_unlock(&g.lock);
  return x;
}

void nr_irx_release(nr_irx_ctx_t *ctx)
{
  pthread_mutex_lock(&g.lock);
  ctx->busy = false;
  ctx->nsym = 0;
  pthread_mutex_unlock(&g.lock);
}

void *nr_irx_staging(nr_irx_ctx_t *ctx, int k, int which)
{
  uint32_t *s = (uint32_t *)ctx->stage_h;
  switch (which) {
    case NR_IRX_STAGING_RX:
      return k >= 0 && k < NR_IRX_MAX_SYM ? s + g.o_rx + k * g.rx_sz : NULL;
    case NR_IRX_STAGING_CH:
      return k >= 0 && k < NR_IRX_MAX_CH ? s + g.o_ch + k * g.ch_sz : NULL;
    case NR_IRX_STAGING_REMAP:
      return k >= 0 && k < NR_IRX_MAX_SYM ? s + g.o_map + k * g.map_sz : NULL;
    case NR_IRX_STAGING_SCRAMBLE:
      return k == 0 ? s + g.o_scr : NULL;
    default:
      return NULL;
  }
}

int nr_irx_register_host(const void *ptr, size_t bytes)
{
  return arena_off(ptr, bytes) >= 0 ? 0 : 1;
}

// from the arena, allocated in order and never reused (the PHY's rxdataF and codeword buffers live as long as it)
void *nr_irx_alloc_host(size_t bytes)
{
  void *p = NULL;
  pthread_mutex_lock(&g.dev_lock);
  design *d = open_device();
  try {
    if (d && !g.arena_h && arena_size()) {
      g.arena = xrt::bo(g.dev, g.arena_bytes, XRT_BO_FLAGS_HOST_ONLY, d->k.group_id(5));
      g.arena_h = g.arena.map<char *>();
      g.arena_used = 0;
    }
  } catch (const std::exception &e) {
    fprintf(stderr, "[inner_rx_aie] alloc_host arena: %s\n", e.what());
  }
  const size_t n = (bytes + 4095) & ~(size_t)4095;
  if (g.arena_h && g.arena_used + n <= g.arena_bytes) {
    p = g.arena_h + g.arena_used;
    g.arena_used += n;
    memset(p, 0, bytes);
  }
  pthread_mutex_unlock(&g.dev_lock);
  return p;
}

int nr_irx_free_host(void *ptr)
{
  return arena_off(ptr, 1) >= 0 ? 0 : -1;
}

} // extern "C"

// word offset of p in [base, base + words) of the stage buffer, -1 if outside
static long stage_off(const nr_irx_ctx_t *x, const void *p, uint32_t base, uint32_t words)
{
  const char *c = (const char *)p, *b = x->stage_h + (size_t)base * 4;
  return p && c >= b && c < b + (size_t)words * 4 && (c - b) % 4 == 0 ? (long)((c - b) / 4) + base : -1;
}

// largest run [a, b) of the symbol's chunks of tc REs whose channel windows [s0 + c d, + W) start at or before their
// first RE's allocation RE and cover their last one: s0 and d
static int ch_run(const uint16_t *map, uint32_t len, uint32_t tc, int a, int nch, long *s0, long *d)
{
  for (int b = nch; b > a; b--) {
    const long lo_a = map[a * tc], lo_b = map[(b - 1) * tc];
    long dd = b - 1 > a ? (lo_b - lo_a) / (b - 1 - a) : tc, s = lo_a;
    for (int c = a; c < b; c++)
      s = std::min(s, (long)map[c * tc] - (c - a) * dd);
    bool ok = s >= 0 && dd > 0;
    for (int c = a; c < b && ok; c++) {
      const uint32_t last = std::min(len, (uint32_t)(c + 1) * tc) - 1;
      ok = map[last] - (s + (c - a) * dd) < W;
    }
    if (ok) {
      *s0 = s;
      *d = dd;
      return b;
    }
  }
  return -1;
}

// the transaction of a run: the RX copies (ncopy tasks, complete before the rest: a copy's tasks into the staging, then
// out of rxdataF, so syncing the oldest task of a channel cannot wait on an unqueued one), then the others in the order
// of their first chunk, a column's LLR task ahead of the inputs of its first chunk; at most 4 queued per channel and 16
// BDs per shim tile. A BD is recycled after a sync on a task whose chunks precede the next task's: the tasks of a shim
// tile all feed or drain its column, so every task feeding its cores up to them is queued by then, and the sync cannot
// wait on an unqueued input.
static int build_txn(const design &d, plan &P, size_t cap, int ncopy)
{
  txn &t = P.t;
  t.start(d.h0, d.h1);
  std::vector<task> &v = P.tasks;
  std::stable_sort(v.begin() + ncopy, v.end(), [](const task &a, const task &b) { return a.c0 < b.c0; });
  struct q_t {
    std::vector<std::pair<int, int>> q; // (task, bd)
    bool used = false;
  } q[8][4];
  int free_bd[8];
  std::fill(free_bd, free_bd + 8, 0xffff);
  auto qref = [&](const chan &c) -> q_t & { return q[c.col][c.dir * 2 + c.ch]; };
  auto sync_oldest = [&](const chan &c) {
    q_t &qq = qref(c);
    t.sync(c);
    free_bd[c.col] |= 1 << qq.q.front().second;
    qq.q.erase(qq.q.begin());
  };
  for (size_t i = 0; i < v.size(); i++) {
    const task &k = v[i];
    const chan &c = d.c[k.col][k.s];
    if ((int)i == ncopy) // the copies done
      for (int col = 0; col < g.cols; col++)
        for (int st = S_LBI; st <= S_LBO; st++)
          while (!qref(d.c[col][st]).q.empty())
            sync_oldest(d.c[col][st]);
    while ((int)i < ncopy && (qref(c).q.size() >= 4 || !(free_bd[c.col] & 0xffff)))
      sync_oldest(qref(c).q.empty() ? d.c[k.col][k.s == S_LBI ? S_LBO : S_LBI] : c);
    while (qref(c).q.size() >= 4 || !(free_bd[c.col] & 0xffff)) {
      // the channel on this tile whose oldest task ends first, before k starts
      const chan *best = NULL;
      int best_c1 = 0;
      for (int a = 0; a < 4; a++) {
        const q_t &qq = q[c.col][a];
        if (qq.q.empty())
          continue;
        const task &o = v[qq.q.front().first];
        if (o.c1 <= k.c0 && (!best || o.c1 < best_c1)) {
          best = &d.c[o.col][o.s];
          best_c1 = o.c1;
        }
      }
      if (!best)
        return -1;
      sync_oldest(*best);
    }
    const int bd = __builtin_ctz(free_bd[c.col]);
    free_bd[c.col] &= ~(1 << bd);
    uint32_t w[8] = {k.len, 0, 0, 0, 3u << 30, 2u << 24, 0, 1u << 25};
    if (k.d0) {
      w[3] = (k.d0 & 0x3ff) << 20;
      if (k.d1n > 1)
        w[4] |= (k.d1n & 0x3ff) << 20 | ((k.d1s - 1) & 0xfffff);
      else
        w[4] |= 1u << 20;
      w[5] |= (k.d2s - 1) & 0xfffff;
    }
    if (k.itn > 1)
      w[6] = ((k.itn - 1) & 0x3f) << 20 | ((k.its - 1) & 0xfffff);
    const uint32_t a = tile(c.col) + 0x1D000 + bd * 0x20;
    t.blockwrite(a, w);
    t.patch(a + 4, k.arg, k.off * 4);
    q_t &qq = qref(c);
    if (!qq.used) {
      t.maskwrite(ctrl_reg(c), d.ctrl_id, 0x1F00);
      qq.used = true;
    }
    t.write32(ctrl_reg(c) + 4, bd | (k.itn > 1 ? (k.itn - 1) << 16 : 0) | 0x80000000u);
    qq.q.push_back({(int)i, bd});
  }
  // the copies (when nothing else), the inputs, then the LLRs
  for (int col = 0; col < g.cols; col++)
    for (int st = S_LBI; st <= S_LBO; st++)
      while (!qref(d.c[col][st]).q.empty())
        sync_oldest(d.c[col][st]);
  for (int pass = 0; pass < 2; pass++)
    for (int col = 0; col < g.cols; col++)
      for (int s = 0; s < S_N; s++)
        if (s <= S_OUT && (s == S_OUT) == (pass == 1))
          while (!qref(d.c[col][s]).q.empty())
            sync_oldest(d.c[col][s]);
  t.finish();
  return t.w.size() * 4 <= cap ? 0 : -1;
}

// the RX of batch symbol k (direct: s->rx_ant into rxdataF in the arena) into its staging rows at word rx: without RE map,
// by the NPU (loopback k % COLS: the rows in runs of 12 words, the stream padded to whole copy elements, out of the zero
// area and into the sink); otherwise gathered here. Returns 1 if gathered here (the rows to flush), 0 if by the NPU.
static int rx_copy(nr_irx_ctx_t *x, plan &P, int k, const nr_irx_sym_t *s, int nb_rx, long rx)
{
  const uint32_t L = s->length, span = s->re_map ? s->re_map[L - 1] + 1 : L;
  long o[NR_IRX_MAX_RX];
  for (int a = 0; a < nb_rx; a++)
    if ((o[a] = arena_off(s->rx_ant[a], (size_t)span * 4)) < 0)
      return -1;
  const long D = nb_rx > 1 ? o[1] - o[0] : 1;
  bool even = D > 0; // antennas evenly spaced
  for (int a = 2; a < nb_rx; a++)
    even &= o[a] == o[0] + a * D;
  const bool dma = !s->re_map && L % 12 == 0 && L / 12 <= 1023;
  if (!dma) {
    c16_t *dst = (c16_t *)((int32_t *)x->stage_h + rx);
    for (int a = 0; a < nb_rx; a++)
      for (uint32_t i = 0; i < L; i++)
        dst[(size_t)a * s->stride + i] = s->rx_ant[a][s->re_map ? s->re_map[i] : i];
    return 1;
  }
  for (int a = 0; a < nb_rx; a++) { // the rows of the arena to flush for the NPU
    P.flush[a][0] = P.flush[a][1] > P.flush[a][0] ? std::min<uint64_t>(P.flush[a][0], o[a]) : o[a];
    P.flush[a][1] = std::max<uint64_t>(P.flush[a][1], o[a] + L);
  }
  const long a0 = o[0];
  const int l = k % g.cols;
  const uint32_t n = nb_rx * L, pad = (LB - n % LB) % LB;
  // the copy tasks have no chunks: c0 = c1 = -1. Into the staging first (they wait for the data), so a sync on the copy
  // out of rxdataF never waits on an unqueued drain. The antennas in one task when evenly spaced within the BD's stride
  // field.
  P.copies.push_back({l, S_LBO, -1, -1, 0, (uint32_t)(x->base + rx), n, 12, L / 12, 12, s->stride});
  if (pad)
    P.copies.push_back({l, S_LBO, -1, -1, 0, x->base + g.o_sink, pad, 0, 0, 0, 0});
  if (even && D <= (1 << 20))
    P.copies.push_back({l, S_LBI, -1, -1, 2, (uint32_t)a0, n, 12, L / 12, 12, (uint32_t)D});
  else
    for (int a = 0; a < nb_rx; a++)
      P.copies.push_back({l, S_LBI, -1, -1, 2, (uint32_t)o[a], L, 12, L / 12, 12, 1});
  if (pad)
    P.copies.push_back({l, S_LBI, -1, -1, 0, x->base + g.o_zero, pad, 0, 0, 0, 0});
  return 0;
}

// the batch of context x appended to the run P: its chunks after P's in each column, its LLRs into its slice of the
// output. On failure, P is left as it was.
static int plan_add(nr_irx_ctx_t *x, plan &P, const nr_irx_sym_t *sym, int nsym, const nr_irx_params_t *p)
{
  if (nsym < 1 || nsym > NR_IRX_MAX_SYM || !nr_irx_supported(p->nb_layers, p->nb_rx, p->mod_order, p->detector))
    return -1;
  const int qm = p->mod_order, nl = p->nb_layers, C = g.cols;
  const int wl = g.combined ? 2 : nl; // layers of the design's channel windows (the combined design: 2 whatever nl)
  const uint32_t *scr_h = (const uint32_t *)(x->stage_h + (size_t)g.o_scr * 4);
  std::vector<task> v; // this batch's tasks; offsets into the stage buffer object: x->base + staging words
  const size_t ncp = P.copies.size(), nchunk = P.chunks.size(), nfl = P.flush_stage.size(), nro = P.read_out.size();
  uint64_t flush0[NR_IRX_MAX_RX][2];
  memcpy(flush0, P.flush, sizeof(flush0));
  int *cnt = P.cnt, cst[MAX_COL]; // chunks per column, P's before this batch
  std::copy(cnt, cnt + MAX_COL, cst);
  const auto undo = [&]() {
    P.copies.resize(ncp);
    P.chunks.resize(nchunk);
    P.flush_stage.resize(nfl);
    P.read_out.resize(nro);
    memcpy(P.flush, flush0, sizeof(flush0));
    std::copy(cst, cst + MAX_COL, cnt);
    return -1;
  };
  const auto flush_stage = [&](long w, uint32_t n) { P.flush_stage.push_back({(uint32_t)(x->base + w), n}); };
  unsigned ch_used = 0; // the channel estimates the batch reads
  // the symbols: validated, their RX staged (rx_copy), their geometry
  struct geo_t {
    long rx, ch; // staging words
    bool step2; // a DMRS symbol of type 1 (every other RE)
    uint32_t n; // fixed partition: the REs of each core (0: chunks dealt per symbol)
    int cols; // fixed partition: the columns used (their cores past the symbol's REs get empty records)
  } geo[NR_IRX_MAX_SYM];
  constexpr uint32_t NMIN = 96; // REs per core of the fixed partition, at least: its control record in its share
  for (int k = 0; k < nsym; k++) {
    const nr_irx_sym_t *s = &sym[k];
    geo_t &e = geo[k];
    // direct: the RX of slot k, copied out of rxdataF (into the staging, by the NPU without RE map)
    const bool direct = s->rx_ant[0] != NULL;
    e.rx = direct ? g.o_rx + k * g.rx_sz : stage_off(x, s->rxF, g.o_rx, NR_IRX_MAX_SYM * g.rx_sz);
    e.ch = stage_off(x, s->chF, g.o_ch, NR_IRX_MAX_CH * g.ch_sz);
    const long map = s->re_map ? stage_off(x, s->re_map, g.o_map, NR_IRX_MAX_SYM * g.map_sz) : g.o_map;
    const long scr = s->scramble ? stage_off(x, s->scramble, g.o_scr, g.scr_sz) : g.o_scr;
    if (e.rx < 0 || (e.rx - g.o_rx) % g.rx_sz || e.ch < 0 || map < 0 || scr != g.o_scr || s->length == 0
        || s->length > s->stride || s->stride > g.stride || s->ch_stride > g.stride
        || (s->scramble && s->scramble_offset + s->length * nl * qm > g.scr_sz * 32))
      return undo();
    e.step2 = s->re_map != NULL;
    for (uint32_t i = 1; i < s->length && e.step2; i++)
      e.step2 = s->re_map[i] == s->re_map[0] + 2 * i;
    // the fixed partition: each core the same REs of every symbol (its window loaded once for the symbols of a channel
    // estimate), where the control record fits a core's share (n >= 96, records in the control row at each core's first
    // RE) and its channel a window (DMRS: 2 n <= T / 2). A small symbol uses fewer columns, whose cores past its REs get
    // empty records (n 0): a few tasks per unit of symbols instead of a chunk and its fillers per symbol.
    {
      const int rows = g.rows, cols = std::max(1, std::min(C, (int)(s->length / (rows * NMIN))));
      const uint32_t n = std::max((uint32_t)NMIN, (s->length + cols * rows - 1) / (cols * rows));
      const bool fits = NRX * s->stride + cols * rows * n + T <= g.rx_sz; // the empty records in the symbol's staging
      e.cols = cols;
      e.n = fits && n <= T && (!s->re_map || (e.step2 && n <= T / 2)) ? n : 0;
    }
    // the staging rows the host wrote (the PHY, or rx_copy): to flush for the NPU
    const int host_rows = direct ? rx_copy(x, P, k, s, p->nb_rx, e.rx) : 1;
    if (host_rows < 0)
      return undo();
    if (host_rows)
      flush_stage(e.rx, p->nb_rx * s->stride);
    ch_used |= 1u << (e.ch - g.o_ch) / g.ch_sz;
  }
  // the control record of a chunk: REs [i0, i0 + n) of symbol k, at word r of the staging, its output element in the
  // context's slice
  const auto chunk = [&](int k, int32_t *r, uint32_t i0, uint32_t n, int flags, long ch_base, uint32_t scr_off, int out) {
    const nr_irx_sym_t *s = &sym[k];
    nr_irx_aie_hdr_t *h = (nr_irx_aie_hdr_t *)r;
    memset(h, 0, sizeof(*h));
    h->n = n;
    h->i0 = i0;
    h->length = s->length;
    h->flags = flags | (s->scramble ? NR_IRX_AIE_SCR : 0) | (nl == 2 ? NR_IRX_AIE_2L : 0);
    const uint32_t b0 = (s->scramble ? s->scramble_offset : 0) + i0 * nl * qm;
    h->scr_shift = b0 & 31;
    h->qm = qm;
    h->sh = p->output_shift;
    h->nb_rx = p->nb_rx;
    h->cpe_r = s->cpe.r;
    h->cpe_i = s->cpe.i;
    h->ch_base = ch_base;
    h->scr_off = scr_off;
    h->sym = k;
    h->out = out;
    if (s->re_map && !(flags & NR_IRX_AIE_STEP2))
      memcpy(r + NR_IRX_AIE_OFF_MAP, s->re_map + i0, (size_t)n * sizeof(uint16_t));
    if (s->scramble)
      memcpy(r + scr_off, scr_h + b0 / 32, ((h->scr_shift + n * nl * qm) / 32 + 2) * 4);
    if (n)
      P.chunks.push_back(
          {s->llr_cw + (size_t)i0 * nl * qm, (size_t)(x->obase + out) * OUTW * 2, (size_t)n * nl * qm, nl == 1 && qm == 6});
    return h;
  };
  for (int k = 0; k < nsym;) {
    const nr_irx_sym_t *s = &sym[k];
    const geo_t &e = geo[k];
    int32_t *crow = (int32_t *)x->stage_h + e.rx + NRX * s->stride; // the control rows of the symbol's chunks
    if (e.n) {
      // a unit: the symbols from k without RE map that share its channel estimate and partition (one symbol with)
      int u = 1;
      while (!s->re_map && k + u < nsym && u < 64 && geo[k + u].n == e.n && geo[k + u].cols == e.cols && !sym[k + u].re_map
             && geo[k + u].ch == e.ch && sym[k + u].length == s->length && sym[k + u].stride == s->stride
             && sym[k + u].ch_stride == s->ch_stride && geo[k + u].rx == e.rx + u * (long)g.rx_sz)
        u++;
      const uint32_t n = e.n, cstep = e.step2 ? 2 * n : n;
      const long c0 = e.ch + (e.step2 ? s->re_map[0] : 0);
      // a symbol on fewer columns than there are: the unit's symbols in consecutive blocks, a block per group of e.cols
      // columns (a core processes its records one after the other: spread over the columns, the blocks run in parallel)
      const int G = std::max(1, C / e.cols), ub = (u + G - 1) / G;
      for (int b = 0; b * ub < u; b++) {
        const int j0 = b * ub, ue = std::min(ub, u - j0);
        for (int cc = 0; cc < e.cols; cc++) {
          const int col = b * e.cols + cc;
          const uint32_t a0 = cc * g.rows * n; // the column's first core's REs
          for (int j = 0; j < ue; j++) {
            int32_t *cr = (int32_t *)x->stage_h + geo[k + j0 + j].rx + NRX * s->stride;
            for (int r = 0; r < g.rows; r++) {
              const uint32_t i0 = a0 + r * n;
              nr_irx_aie_hdr_t *h = chunk(k + j0 + j,
                                          cr + i0,
                                          i0,
                                          i0 < s->length ? std::min(n, s->length - i0) : 0,
                                          e.step2 ? NR_IRX_AIE_STEP2 : NR_IRX_AIE_CONTIG,
                                          i0,
                                          HDRW,
                                          col * g.max_col + cnt[col] - cst[col] + j * g.rows + r);
              h->extra = j ? 0 : ue - 1;
            }
          }
          // the column's windows, once; its records, a group per symbol
          v.push_back({col,
                       S_CH,
                       cnt[col],
                       cnt[col] + ue * g.rows,
                       0,
                       (uint32_t)(x->base + c0 + (e.step2 ? 2 : 1) * a0),
                       (uint32_t)g.rows * wl * NRX * W,
                       W,
                       (uint32_t)(wl * NRX),
                       s->ch_stride,
                       cstep});
          v.push_back({col,
                       S_RX,
                       cnt[col],
                       cnt[col] + ue * g.rows,
                       0,
                       (uint32_t)(x->base + geo[k + j0].rx + a0),
                       (uint32_t)g.rows * REC,
                       T,
                       NRX + 1,
                       s->stride,
                       n,
                       (uint32_t)ue,
                       g.rx_sz});
          cnt[col] += ue * g.rows;
        }
      }
      for (int j = 0; j < u; j++)
        flush_stage(geo[k + j].rx + NRX * s->stride, e.cols * g.rows * n);
      k += u;
      continue;
    }
    // chunks of T REs dealt per symbol, or T / 2 when the channel of T REs spans more than a window: a DMRS symbol with
    // data, or a map no run of windows covers
    struct run_t {
      int a, b;
      long s0, d;
    } runs[65536 / (T / 2) + 1];
    int nrun = 0;
    uint32_t tc = e.step2 ? T / 2 : T;
    if (s->re_map && !e.step2)
      for (int pass = 0; pass < 2; pass++, tc = T / 2) {
        const int n = (s->length + tc - 1) / tc;
        nrun = 0;
        for (int a = 0; a < n;) {
          const int b = ch_run(s->re_map, s->length, tc, a, n, &runs[nrun].s0, &runs[nrun].d);
          if (b < 0)
            break;
          runs[nrun].a = a;
          runs[nrun++].b = a = b;
        }
        if (nrun && runs[nrun - 1].b == n)
          break;
        if (pass)
          return undo();
      }
    const int nch = (s->length + tc - 1) / tc;
    if (!s->re_map || e.step2)
      runs[nrun++] = (run_t){0, nch, e.step2 ? s->re_map[0] : 0, (e.step2 ? 2 : 1) * (long)tc};
    // the symbol in one slice per column, the first column rotating with the symbol, each slice completed to whole groups
    // with fillers (zero records: n 0); a window per chunk
    for (int j = 0, a = 0; j < C; j++) {
      const int col = (k + j) % C, m = nch / C + (j < nch % C), b = a + m;
      for (int c = a; c < b; c++) {
        long ch_base = 0;
        for (int u = 0; u < nrun; u++)
          if (c >= runs[u].a && c < runs[u].b)
            ch_base = runs[u].s0 + (c - runs[u].a) * runs[u].d;
        chunk(k,
              crow + c * tc,
              c * tc,
              std::min(tc, s->length - c * tc),
              !s->re_map ? NR_IRX_AIE_CONTIG
              : e.step2  ? NR_IRX_AIE_STEP2
                         : 0,
              ch_base,
              HDRW + tc / 2,
              col * g.max_col + cnt[col] - cst[col] + (c - a));
      }
      if (m) {
        // the records: the antenna rows and the control row, rows of the PUSCH stride
        v.push_back({col,
                     S_RX,
                     cnt[col],
                     cnt[col] + m,
                     0,
                     (uint32_t)(x->base + e.rx + a * tc),
                     (uint32_t)m * REC,
                     T,
                     NRX + 1,
                     s->stride,
                     tc});
        for (int u = 0; u < nrun; u++) { // the windows, per run of windows
          const int ua = std::max(a, runs[u].a), ub = std::min(b, runs[u].b);
          if (ua < ub)
            v.push_back({col,
                         S_CH,
                         cnt[col] + ua - a,
                         cnt[col] + ub - a,
                         0,
                         (uint32_t)(x->base + e.ch + runs[u].s0 + (ua - runs[u].a) * runs[u].d),
                         (uint32_t)(ub - ua) * wl * NRX * W,
                         W,
                         (uint32_t)(wl * NRX),
                         s->ch_stride,
                         (uint32_t)runs[u].d});
        }
        cnt[col] += m;
        const int f = (g.rows - m % g.rows) % g.rows;
        if (f) {
          v.push_back({col,
                       S_CH,
                       cnt[col],
                       cnt[col] + f,
                       0,
                       x->base + g.o_zero,
                       (uint32_t)f * wl * NRX * W,
                       W,
                       (uint32_t)(wl * NRX),
                       W,
                       1});
          v.push_back({col, S_RX, cnt[col], cnt[col] + f, 0, x->base + g.o_zero, (uint32_t)f * REC, T, NRX + 1, T, 1});
          cnt[col] += f;
        }
      }
      a = b;
    }
    flush_stage(e.rx + NRX * s->stride, nch * tc);
    k++;
  }
  // per column: the LLRs of the batch's chunks into the context's slice, ahead of their inputs, as the kernel writes them
  // (single-layer 64QAM: a slot of 4 LLR pairs per RE, compacted by the host; a strided output DMA dropping the filler
  // pair made the run ~3.5x slower)
  std::vector<task> outs;
  for (int col = 0; col < C; col++) {
    const int m = cnt[col] - cst[col];
    if (m > (int)g.max_col)
      return undo();
    const uint32_t off = (x->obase + col * g.max_col) * OUTW;
    if (m) {
      outs.push_back(task{col, S_OUT, cst[col], cnt[col], 1, off, m * OUTW, OUTW / 2, 2, OUTW / 2, OUTW});
      P.read_out.push_back({off, m * OUTW});
    }
  }
  for (int e = 0; e < NR_IRX_MAX_CH; e++)
    if (ch_used & (1u << e))
      flush_stage(g.o_ch + e * g.ch_sz, g.ch_sz);
  P.tasks.insert(P.tasks.end(), outs.begin(), outs.end());
  P.tasks.insert(P.tasks.end(), v.begin(), v.end());
  P.layers |= 1u << nl;
  return 0;
}

// runs P with the instruction buffer of context x, the LLRs copied into the codewords
static int execute(plan &P, nr_irx_ctx_t *x)
{
  if ((P.layers & 6) == 6 && !g.combined)
    return -1;
  std::vector<task> &v = P.tasks;
  v.insert(v.begin(), P.copies.begin(), P.copies.end());
  pthread_mutex_lock(&g.dev_lock);
  design *d = use_design(P.layers & 4 ? 2 : 1);
  if (!d || build_txn(*d, P, x->instr.size(), P.copies.size()) != 0) {
    pthread_mutex_unlock(&g.dev_lock);
    return -1;
  }
  try {
    memcpy(x->instr.map<uint32_t *>(), P.t.w.data(), P.t.w.size() * 4);
    x->instr.sync(XCL_BO_SYNC_BO_TO_DEVICE, P.t.w.size() * 4, 0);
    // what the host wrote and the run reads: the rows of rxdataF the NPU copies, the staging rows and control rows, the
    // channel estimates
    for (int a = 0; a < NR_IRX_MAX_RX; a++)
      if (P.flush[a][1] > P.flush[a][0])
        g.arena.sync(XCL_BO_SYNC_BO_TO_DEVICE, (P.flush[a][1] - P.flush[a][0]) * 4, P.flush[a][0] * 4);
    for (const auto &f : P.flush_stage)
      g.stage.sync(XCL_BO_SYNC_BO_TO_DEVICE, (size_t)f.second * 4, (size_t)f.first * 4);
    auto run = d->k(3, x->instr, (unsigned)(P.t.w.size() * 4), g.stage, g.out, g.arena_h ? g.arena : g.stage);
    if (run.wait(std::chrono::milliseconds(2000)) != ERT_CMD_STATE_COMPLETED) {
      fprintf(stderr, "[inner_rx_aie] run did not complete: the module is disabled\n");
      g.failed = true;
      pthread_mutex_unlock(&g.dev_lock);
      return -1;
    }
    g.last_run_ns = now_ns();
    pthread_mutex_unlock(&g.dev_lock);
    for (const auto &r : P.read_out)
      g.out.sync(XCL_BO_SYNC_BO_FROM_DEVICE, (size_t)r.second * 4, (size_t)r.first * 4);
  } catch (const std::exception &e) {
    fprintf(stderr, "[inner_rx_aie] run: %s\n", e.what());
    g.failed = true;
    pthread_mutex_unlock(&g.dev_lock);
    return -1;
  }
  for (const auto &c : P.chunks) {
    const int16_t *o = g.out_h + c.src;
    if (!c.slot8) {
      memcpy(c.dst, o, c.n * 2);
      continue;
    }
    for (size_t i = 0, j = 0; j < c.n; i += 8, j += 6)
      memcpy(c.dst + j, o + i, 12);
  }
  return 0;
}

extern "C" {

int nr_irx_run(nr_irx_ctx_t *x, const nr_irx_sym_t *sym, int nsym, const nr_irx_params_t *p)
{
  x->pl.clear();
  return plan_add(x, x->pl, sym, nsym, p) == 0 ? execute(x->pl, x) : -1;
}

int nr_irx_submit(nr_irx_ctx_t *x, const nr_irx_sym_t *sym, int nsym, const nr_irx_params_t *p)
{
  if (nsym < 1 || nsym > NR_IRX_MAX_SYM || !nr_irx_supported(p->nb_layers, p->nb_rx, p->mod_order, p->detector))
    return -1;
  memcpy(x->sym, sym, nsym * sizeof(*sym));
  x->p = *p;
  x->nsym = nsym;
  return 0;
}

// the submitted batches in one run (the combined design; otherwise a run per batch)
int nr_irx_flush(nr_irx_ctx_t *const *ctx, int n, int *ret)
{
  int fails = 0;
  plan *P = NULL;
  nr_irx_ctx_t *x0 = NULL;
  for (int i = 0; i < n; i++) {
    nr_irx_ctx_t *x = ctx[i];
    ret[i] = 0;
    if (!x->nsym)
      continue;
    if (!g.combined) {
      ret[i] = nr_irx_run(x, x->sym, x->nsym, &x->p);
      fails += ret[i] != 0;
      x->nsym = 0;
      continue;
    }
    if (!P) {
      x0 = x;
      P = &x->pl;
      P->clear();
    }
    if (plan_add(x, *P, x->sym, x->nsym, &x->p) != 0) {
      ret[i] = -1;
      fails++;
      x->nsym = 0;
    }
  }
  if (P && !P->tasks.empty() && execute(*P, x0) != 0)
    for (int i = 0; i < n; i++)
      if (ctx[i]->nsym) {
        ret[i] = -1;
        fails++;
      }
  for (int i = 0; i < n; i++)
    ctx[i]->nsym = 0;
  return fails ? -1 : 0;
}

} // extern "C"
