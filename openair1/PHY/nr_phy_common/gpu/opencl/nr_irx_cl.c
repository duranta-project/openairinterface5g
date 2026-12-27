/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// Inner-RX offload module for OpenCL GPUs (libinner_rx_cl.so, nr_inner_rx_offload.h): the FP16 2-layer receiver of
// nr_lbest_f16.c (fused MRC + Gram + L-best / full ML, layer demap, descrambling) for 64 and 256QAM, and integer
// receivers bit-exact with the CPU: single layer QPSK to 256QAM (MRC and nr_compute_llr), 2-layer QPSK / 16QAM
// (compensation and exact ML), and 3 and 4 layers deflated to 2 (nr_deflation.cl) in front of the same detectors. The rest
// (QPSK / 16QAM MMSE) stays on the CPU. Written for
// the integrated GPUs of ARM SoCs (Mali, Adreno). L-best runs in two passes: the 3x3 window of every RE and layer, then the full
// grid on the wide ones only (nrh_wide), so that a few wide REs do not hold up whole waves. Build options per GPU and kernel
// (NR_IRX_CL_OPTS overrides them): Mali runs the exact FP16 operations (the LLRs of the ARMv8.2 CPU receiver built without
// contraction); Adreno has no correctly rounded fma and no FP16 subnormals and runs mad() (close LLRs, same decisions).
//
// Memory: the staging is host-allocated buffer memory the GPU reads in place, mapped for the host between runs. On a
// GPU coherent with the CPU caches (Adreno: a buffer mapped once stays consistent both ways; Mali: it does not, its
// map / unmap do the cache maintenance) alloc_host hands out such buffers mapped once, for rxdataF and the codeword
// LLRs (ulsch_llrs): the kernels then read the RX in place and write the LLRs into the codeword buffer, no staging or
// copies. NR_IRX_CL_COHERENT=0 / 1 overrides the per-vendor choice.

#define CL_TARGET_OPENCL_VERSION 300
#include <CL/cl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "nr_inner_rx_offload.h"

// program sources embedded at build time: the 2-layer receiver (nr_lbest_f16_layer.cl, nr_lbest_f16_core.h,
// nr_lbest_f16_kernels.cl) and the integer ones (nr_irx_int.cl: single layer, 2-layer QPSK / 16QAM)
extern const char nr_irx_cl_src[];
extern const char nr_irx_cl_src_int[];

// struct nrh_sym_t of nr_lbest_f16_kernels.cl
typedef struct {
  cl_uint rx[NR_IRX_MAX_RX], ch, map, out, length, ch_stride, scr;
  cl_short2 cpe;
  cl_uint direct, flt;
} nr_irx_cl_sym_t;
#define NRH_NO_MAP 0xffffffffu
#define NRH_NO_SCR 0xffffffffu
// kernel arguments
enum { A_SYM = 0, A_RX, A_CH, A_MAP, A_SCR, A_OUT, A_NB_RX, A_LAMBDA, A_SHIFT, A_WIDE, A_NWIDE };

// programs: per modulation (nb 3, 4), the full grid (ML) and the two passes of L-best
enum { K_ML = 0, K_P1, K_P2, K_L1, K_N };
static const char *kname[K_N] = {"nr_inner_rx_2layer_f16", "nr_inner_rx_2layer_f16_p1", "nr_inner_rx_2layer_f16_p2", "nr_inner_rx_2layer_f16"};

// the same behind the deflation of 3 and 4 layers (nr_deflation.cl)
static const char *kname_defl[K_N] = {"nr_deflated_f16", "nr_deflated_f16_p1", "nr_deflated_f16_p2", "nr_deflated_f16"};
enum { D_SYM = 0, D_DEF, D_SCR, D_OUT, D_NL, D_LAMBDA, D_STRIDE, D_WIDE, D_NWIDE };

struct nr_irx_ctx {
  cl_command_queue q;
  cl_kernel k[2][K_N];
  cl_kernel k1[4]; // single layer, QPSK to 256QAM
  cl_kernel k2i[2]; // 2 layers, QPSK / 16QAM
  cl_kernel kd[2], ka[2]; // 3 / 4 layers: deflation filters, their application
  cl_kernel kdet[2][K_N]; // detectors behind them, as k
  cl_kernel kdi[2]; // QPSK / 16QAM
  cl_mem rx, ch, map, scr, out, sym, wide, nwide, flt, def;
  // host mappings of the staging while the context is acquired
  c16_t *rx_h, *ch_h;
  uint16_t *map_h;
  uint32_t *scr_h;
  bool busy;
};

#define NRC_MAX_REGIONS 32
#define NRC_ARENA (64 << 20) // minimum region size: the RX of all antennas in one buffer (one kernel argument)

static struct {
  cl_context c;
  cl_device_id d;
  char name[128], vendor[128];
  bool coherent; // host mappings stay consistent with the GPU (alloc_host regions)
  bool exact; // the exact FP16 operations of the CPU receiver (no mad)
  char cache[512]; // program binary cache directory, "" if none
  int nb_cached, nb_built; // programs of the last init loaded from the cache / built from source
  struct {
    cl_mem b;
    char *h;
    size_t bytes, used; // allocated in order, never reused
    int live; // allocations not freed
  } region[NRC_MAX_REGIONS]; // alloc_host memory: rxdataF, ulsch_llrs
  int nb_region;
  cl_program prog[2][K_N];
  cl_program prog1[4];
  cl_program progd[2], progdet[2][K_N]; // 3 / 4 layers: deflation, detectors
  int split[2][K_N]; // work-items per RE and layer (NRH_CL_LAYER_SPLIT)
  nr_irx_ctx_t *ctx;
  int n;
  int max_nb_rx;
  uint32_t stride; // REs per staging row
  size_t rx_sz, ch_sz, llr_sz, scr_sz; // elements per symbol (RX, LLRs), per estimate (CH), per batch (SCRAMBLE words)
  pthread_mutex_t lock;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

// build options of program (nb, kind) on this GPU: measured on a full slot (273 PRB, 12 symbols, 2 layers, 2 / 4 Rx).
// Mali-G610: one work-item per RE, no unrolling but the 256QAM window pass (unrolled code in the full grid is ~7x
// slower). Adreno 663: mad(); the 256QAM kernels per RE and layer and unrolled (two copies of the detector or a rolled
// 16x16 grid spill its registers: up to 50-400x slower), the 64QAM ones per RE and rolled.
static void cl_options(int nb, int kind, bool deflated, char *opt, size_t sz, int *split)
{
  const int detector = kind == K_ML ? 1 : kind == K_L1 ? 2 : 0;
  const bool adreno = strstr(g.vendor, "QUALCOMM") != NULL;
  const bool unroll = kind == K_L1 ? false : adreno ? nb == 4 : nb == 4 && kind == K_P1;
  *split = adreno && nb == 4 && kind != K_L1 && !deflated;
  snprintf(opt,
           sz,
           "-cl-std=CL3.0 -DNRH_NB=%d -DNRH_DET=%d%s%s%s%s",
           nb,
           detector,
           adreno ? " -DNRH_CL_MAD" : "",
           unroll ? " -DNRH_CL_UNROLL" : "",
           *split ? " -DNRH_CL_LAYER_SPLIT" : "",
           adreno && kind == K_L1 ? " -DNRH_CL_FASTDIV" : "");
  const char *x = getenv("NR_IRX_CL_OPTS"); // replaces the GPU defaults (but NRH_NB / NRH_DET)
  if (x) {
    snprintf(opt, sz, "-cl-std=CL3.0 -DNRH_NB=%d -DNRH_DET=%d %s", nb, detector, x);
    *split = kind != K_L1 && strstr(x, "NRH_CL_LAYER_SPLIT") != NULL;
  }
  if (deflated)
    strncat(opt, " -DNRH_DEFLATED", sz - strlen(opt) - 1);
  if (strstr(opt, "NRH_CL_MAD"))
    g.exact = false;
}

// the LLRs of the ARMv8.2 CPU receiver built without contraction (no mad in any program); for the module test
bool nr_irx_cl_exact(void)
{
  return g.exact;
}

// the GPU and its context, at the first alloc_host or init (the RU allocates rxdataF before the gNB init); g.lock held
static int cl_setup(void)
{
  if (g.c)
    return 0;
  cl_platform_id pl[8];
  cl_uint npl = 0;
  if (clGetPlatformIDs(8, pl, &npl) != CL_SUCCESS)
    return -1;
  cl_int e = CL_DEVICE_NOT_FOUND;
  for (cl_uint i = 0; i < npl && e != CL_SUCCESS; i++) // the first platform with a GPU (Adreno: before rusticl)
    e = clGetDeviceIDs(pl[i], CL_DEVICE_TYPE_GPU, 1, &g.d, NULL);
  if (e != CL_SUCCESS)
    return -1;
  clGetDeviceInfo(g.d, CL_DEVICE_NAME, sizeof(g.name), g.name, NULL);
  clGetDeviceInfo(g.d, CL_DEVICE_VENDOR, sizeof(g.vendor), g.vendor, NULL);
  g.coherent = strstr(g.vendor, "QUALCOMM") != NULL;
  const char *x = getenv("NR_IRX_CL_COHERENT");
  if (x)
    g.coherent = atoi(x) != 0;
  g.c = clCreateContext(NULL, 1, &g.d, NULL, NULL, &e);
  if (e != CL_SUCCESS) {
    g.c = NULL;
    return -1;
  }
  return 0;
}

static cl_mem host_buffer(size_t bytes)
{
  cl_int e;
  cl_mem b = clCreateBuffer(g.c, CL_MEM_READ_WRITE | CL_MEM_ALLOC_HOST_PTR, bytes, NULL, &e);
  return e == CL_SUCCESS ? b : NULL;
}

int nr_irx_shutdown(void)
{
  for (int c = 0; c < g.n; c++) {
    nr_irx_ctx_t *x = &g.ctx[c];
    if (x->q && x->rx_h) { // the staging of a coherent GPU, mapped since init
      void *h[4] = {x->rx_h, x->ch_h, x->map_h, x->scr_h};
      cl_mem m[4] = {x->rx, x->ch, x->map, x->scr};
      for (int i = 0; i < 4; i++)
        if (h[i])
          clEnqueueUnmapMemObject(x->q, m[i], h[i], 0, NULL, NULL);
    }
    if (x->q)
      clFinish(x->q);
    for (int nb = 0; nb < 2; nb++)
      for (int k = 0; k < K_N; k++)
        if (x->k[nb][k])
          clReleaseKernel(x->k[nb][k]);
    for (int m = 0; m < 4; m++)
      if (x->k1[m])
        clReleaseKernel(x->k1[m]);
    for (int m = 0; m < 2; m++)
      if (x->k2i[m])
        clReleaseKernel(x->k2i[m]);
    for (int i = 0; i < 2; i++) {
      if (x->kd[i])
        clReleaseKernel(x->kd[i]);
      if (x->ka[i])
        clReleaseKernel(x->ka[i]);
      if (x->kdi[i])
        clReleaseKernel(x->kdi[i]);
      for (int k = 0; k < K_N; k++)
        if (x->kdet[i][k])
          clReleaseKernel(x->kdet[i][k]);
    }
    cl_mem m[10] = {x->rx, x->ch, x->map, x->scr, x->out, x->sym, x->wide, x->nwide, x->flt, x->def};
    for (int i = 0; i < 10; i++)
      if (m[i])
        clReleaseMemObject(m[i]);
    if (x->q)
      clReleaseCommandQueue(x->q);
  }
  free(g.ctx);
  g.ctx = NULL;
  g.n = 0;
  for (int nb = 0; nb < 2; nb++)
    for (int k = 0; k < K_N; k++)
      if (g.prog[nb][k]) {
        clReleaseProgram(g.prog[nb][k]);
        g.prog[nb][k] = NULL;
      }
  for (int i = 0; i < 2; i++) {
    if (g.progd[i])
      clReleaseProgram(g.progd[i]);
    g.progd[i] = NULL;
    for (int k = 0; k < K_N; k++) {
      if (g.progdet[i][k])
        clReleaseProgram(g.progdet[i][k]);
      g.progdet[i][k] = NULL;
    }
  }
  for (int m = 0; m < 4; m++)
    if (g.prog1[m]) {
      clReleaseProgram(g.prog1[m]);
      g.prog1[m] = NULL;
    }
  // the context stays for the allocations of alloc_host, valid until free_host
  return 0;
}

// alloc_host memory: regions of at least NRC_ARENA, allocated from in order (the RU allocates the rxdataF of its antennas
// one after the other: they share a region, so the kernels take their RX from one buffer)
void *nr_irx_alloc_host(size_t bytes)
{
  void *h = NULL;
  bytes = (bytes + 4095) & ~(size_t)4095;
  pthread_mutex_lock(&g.lock);
  if (cl_setup() == 0 && g.coherent) {
    int r = 0;
    while (r < g.nb_region && g.region[r].bytes - g.region[r].used < bytes)
      r++;
    if (r == g.nb_region && r < NRC_MAX_REGIONS) {
      const size_t sz = bytes > NRC_ARENA ? bytes : NRC_ARENA;
      cl_mem b = host_buffer(sz);
      cl_command_queue q = b ? clCreateCommandQueueWithProperties(g.c, g.d, NULL, NULL) : NULL;
      cl_int e = CL_INVALID_VALUE;
      char *m = q ? clEnqueueMapBuffer(q, b, CL_TRUE, CL_MAP_READ | CL_MAP_WRITE, 0, sz, 0, NULL, NULL, &e) : NULL;
      if (q)
        clReleaseCommandQueue(q);
      if (m && e == CL_SUCCESS) {
        memset(m, 0, sz);
        g.region[g.nb_region++] = (typeof(g.region[0])){.b = b, .h = m, .bytes = sz};
      } else if (b) {
        clReleaseMemObject(b);
      }
    }
    if (r < g.nb_region) {
      h = g.region[r].h + g.region[r].used;
      g.region[r].used += bytes;
      g.region[r].live++;
    }
  }
  pthread_mutex_unlock(&g.lock);
  return h;
}

int nr_irx_free_host(void *ptr)
{
  int ret = -1;
  pthread_mutex_lock(&g.lock);
  for (int r = 0; r < g.nb_region; r++)
    if ((char *)ptr >= g.region[r].h && (char *)ptr < g.region[r].h + g.region[r].used) {
      if (--g.region[r].live == 0) {
        clReleaseMemObject(g.region[r].b); // the mapping goes with it
        g.region[r] = g.region[--g.nb_region];
      }
      ret = 0;
      break;
    }
  pthread_mutex_unlock(&g.lock);
  return ret;
}

// region holding [p, p + bytes), -1 if none
static int region_of(const void *p, size_t bytes)
{
  int r = -1;
  pthread_mutex_lock(&g.lock);
  for (int i = 0; i < g.nb_region && r < 0; i++)
    if ((const char *)p >= g.region[i].h && (const char *)p + bytes <= g.region[i].h + g.region[i].bytes)
      r = i;
  pthread_mutex_unlock(&g.lock);
  return r;
}

// rxdataF in an alloc_host region is read in place; other memory goes through the RX staging
int nr_irx_register_host(const void *ptr, size_t bytes)
{
  return region_of(ptr, bytes) >= 0 ? 0 : 1;
}

// the context's staging mapped for the host (between acquire and run; on a coherent GPU from init to shutdown)
static int map_staging(nr_irx_ctx_t *x)
{
  if (g.coherent && x->rx_h)
    return 0;
  cl_int e[4];
  const cl_map_flags w = CL_MAP_READ | CL_MAP_WRITE; // kept between runs: a caller may run a batch twice
  x->rx_h = clEnqueueMapBuffer(x->q, x->rx, CL_FALSE, w, 0, NR_IRX_MAX_SYM * g.rx_sz * sizeof(c16_t), 0, NULL, NULL, &e[0]);
  x->ch_h = clEnqueueMapBuffer(x->q, x->ch, CL_FALSE, w, 0, NR_IRX_MAX_CH * g.ch_sz * sizeof(c16_t), 0, NULL, NULL, &e[1]);
  x->map_h = clEnqueueMapBuffer(x->q, x->map, CL_FALSE, w, 0, NR_IRX_MAX_SYM * g.stride * sizeof(uint16_t), 0, NULL, NULL, &e[2]);
  x->scr_h = clEnqueueMapBuffer(x->q, x->scr, CL_FALSE, w, 0, g.scr_sz * sizeof(uint32_t), 0, NULL, NULL, &e[3]);
  if (clFinish(x->q) != CL_SUCCESS)
    return -1;
  for (int i = 0; i < 4; i++)
    if (e[i] != CL_SUCCESS)
      return -1;
  return 0;
}

static void unmap_staging(nr_irx_ctx_t *x)
{
  if (g.coherent && g.ctx) // mapped from init to shutdown
    return;
  void *h[4] = {x->rx_h, x->ch_h, x->map_h, x->scr_h};
  cl_mem m[4] = {x->rx, x->ch, x->map, x->scr};
  for (int i = 0; i < 4; i++)
    if (h[i])
      clEnqueueUnmapMemObject(x->q, m[i], h[i], 0, NULL, NULL);
  x->rx_h = x->ch_h = NULL;
  x->map_h = NULL;
  x->scr_h = NULL;
}

// Program binary cache: the unrolled kernels take the Adreno compiler ~20 s of CPU at every start. Binaries are kept in
// NR_IRX_CL_CACHE (default $XDG_CACHE_HOME/oai-irx-cl or ~/.cache/oai-irx-cl, "off": none), named by a hash of the
// device, driver and platform versions, build options and program source: a new driver or source builds again.
static void cache_dir(void)
{
  const char *d = getenv("NR_IRX_CL_CACHE"), *x = getenv("XDG_CACHE_HOME"), *h = getenv("HOME");
  g.cache[0] = 0;
  if (d && !strcmp(d, "off"))
    return;
  if (d && *d)
    snprintf(g.cache, sizeof(g.cache), "%s", d);
  else if (x && *x)
    snprintf(g.cache, sizeof(g.cache), "%s/oai-irx-cl", x);
  else if (h && *h)
    snprintf(g.cache, sizeof(g.cache), "%s/.cache/oai-irx-cl", h);
  else
    return;
  // the parent of the default directory may not exist yet
  char p[sizeof(g.cache)];
  snprintf(p, sizeof(p), "%s", g.cache);
  for (char *c = p + 1; *c; c++)
    if (*c == '/') {
      *c = 0;
      mkdir(p, 0755);
      *c = '/';
    }
  mkdir(g.cache, 0755);
}

static uint64_t fnv1a(uint64_t h, const char *s)
{
  for (; *s; s++)
    h = (h ^ (uint8_t)*s) * 1099511628211ull;
  return (h ^ 0xff) * 1099511628211ull; // separator
}

static void cache_path(const char *src, const char *opt, char *path, size_t sz)
{
  char drv[128] = "", plat[256] = "";
  cl_platform_id p;
  clGetDeviceInfo(g.d, CL_DRIVER_VERSION, sizeof(drv), drv, NULL);
  if (clGetDeviceInfo(g.d, CL_DEVICE_PLATFORM, sizeof(p), &p, NULL) == CL_SUCCESS)
    clGetPlatformInfo(p, CL_PLATFORM_VERSION, sizeof(plat), plat, NULL);
  uint64_t h = 1469598103934665603ull;
  h = fnv1a(fnv1a(fnv1a(fnv1a(fnv1a(h, g.name), drv), plat), opt), src);
  snprintf(path, sz, "%s/%016llx.bin", g.cache, (unsigned long long)h);
}

static cl_program cache_load(const char *path, const char *opt)
{
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  cl_program pr = NULL;
  fseek(f, 0, SEEK_END);
  const long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *b = n > 0 ? malloc(n) : NULL;
  if (b && fread(b, 1, n, f) == (size_t)n) {
    const size_t len = n;
    const unsigned char *bins[1] = {b};
    cl_int st, e;
    pr = clCreateProgramWithBinary(g.c, 1, &g.d, &len, bins, &st, &e);
    if (pr && (e != CL_SUCCESS || st != CL_SUCCESS || clBuildProgram(pr, 1, &g.d, opt, NULL, NULL) != CL_SUCCESS)) {
      clReleaseProgram(pr);
      pr = NULL;
    }
  }
  free(b);
  fclose(f);
  return pr;
}

// written to a temporary file and renamed: a concurrent process never reads a partial binary
static void cache_store(const char *path, cl_program pr)
{
  size_t n = 0;
  if (clGetProgramInfo(pr, CL_PROGRAM_BINARY_SIZES, sizeof(n), &n, NULL) != CL_SUCCESS || n == 0)
    return;
  unsigned char *b = malloc(n);
  unsigned char *bins[1] = {b};
  char tmp[600];
  snprintf(tmp, sizeof(tmp), "%s.%d.tmp", path, (int)getpid());
  FILE *f = b && clGetProgramInfo(pr, CL_PROGRAM_BINARIES, sizeof(bins), bins, NULL) == CL_SUCCESS ? fopen(tmp, "wb") : NULL;
  if (f) {
    const bool ok = fwrite(b, 1, n, f) == n;
    if (fclose(f) == 0 && ok)
      rename(tmp, path);
    else
      unlink(tmp);
  }
  free(b);
}

// a program of src built with opt (from the binary cache when it has it), its log printed on failure
static cl_program build(const char *src, const char *opt, const char *what)
{
  char path[600] = "";
  if (g.cache[0]) {
    cache_path(src, opt, path, sizeof(path));
    cl_program pr = cache_load(path, opt);
    if (pr) {
      g.nb_cached++;
      return pr;
    }
  }
  cl_int e;
  cl_program pr = clCreateProgramWithSource(g.c, 1, &src, NULL, &e);
  if (e == CL_SUCCESS && clBuildProgram(pr, 1, &g.d, opt, NULL, NULL) == CL_SUCCESS) {
    g.nb_built++;
    if (path[0])
      cache_store(path, pr);
    return pr;
  }
  static char log[1 << 14];
  log[0] = 0;
  if (pr) {
    clGetProgramBuildInfo(pr, g.d, CL_PROGRAM_BUILD_LOG, sizeof(log), log, NULL);
    clReleaseProgram(pr);
  }
  fprintf(stderr, "[inner_rx_cl] %s: build of %s (%s) failed:\n%s\n", g.name, what, opt, log);
  return NULL;
}

/// 0, -1 without an OpenCL GPU, -2 if a program does not build
int nr_irx_init(uint32_t max_re_per_symbol, int max_nb_rx, int nb_ctx)
{
  if (g.ctx || nb_ctx < 1 || max_nb_rx < 1 || max_nb_rx > NR_IRX_MAX_RX || max_re_per_symbol == 0 || max_re_per_symbol >= 65536)
    return -1;
  pthread_mutex_lock(&g.lock);
  const int s = cl_setup();
  pthread_mutex_unlock(&g.lock);
  if (s != 0)
    return -1;
  cl_int e;
  // all programs now: the unrolled ones take seconds to build (Adreno), unless in the binary cache
  g.exact = true;
  cache_dir();
  g.nb_cached = g.nb_built = 0;
  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);
  for (int nb = 0; nb < 2; nb++)
    for (int k = 0; k < K_N; k++) {
      char opt[256];
      cl_options(nb + 3, k, false, opt, sizeof(opt), &g.split[nb][k]);
      g.prog[nb][k] = build(nr_irx_cl_src, opt, kname[k]);
      int split;
      cl_options(nb + 3, k, true, opt, sizeof(opt), &split);
      g.progdet[nb][k] = build(nr_irx_cl_src, opt, kname_defl[k]);
      if (!g.prog[nb][k] || !g.progdet[nb][k]) {
        nr_irx_shutdown();
        return -2;
      }
    }
  for (int i = 0; i < 2; i++) {
    char opt[256];
    snprintf(opt, sizeof(opt), "-cl-std=CL3.0 -DNRH_NB=3 -DNRH_DEFLATED -DNRH_DET=2 -DNRD_NL=%d", i + 3);
    if (!(g.progd[i] = build(nr_irx_cl_src, opt, "nr_deflation_filters"))) {
      nr_irx_shutdown();
      return -2;
    }
  }
  for (int m = 0; m < 4; m++) { // integer receivers (single layer, 2-layer QPSK / 16QAM): the same options everywhere
    char opt[64];
    snprintf(opt, sizeof(opt), "-cl-std=CL3.0 -DNRH_NB=%d", m + 1);
    if (!(g.prog1[m] = build(nr_irx_cl_src_int, opt, "nr_irx_int"))) {
      nr_irx_shutdown();
      return -2;
    }
  }
  clock_gettime(CLOCK_MONOTONIC, &t1);
  fprintf(stderr,
          "[inner_rx_cl] %s (%s): single layer, 2 to 4-layer MMSE, L-best and ML, %s; programs ready in %.1f s (%d from %s, %d built)\n",
          g.name,
          g.vendor,
          g.coherent ? "RX and LLRs in place in alloc_host memory" : "RX and LLRs through the staging",
          t1.tv_sec - t0.tv_sec + 1e-9 * (t1.tv_nsec - t0.tv_nsec),
          g.nb_cached,
          g.cache[0] ? g.cache : "no cache",
          g.nb_built);
  g.max_nb_rx = max_nb_rx;
  g.stride = (max_re_per_symbol + 15) & ~15u;
  g.rx_sz = (size_t)max_nb_rx * g.stride;
  g.ch_sz = 4 * g.rx_sz;
  g.llr_sz = (size_t)g.stride * 4 * 8;
  g.scr_sz = NR_IRX_MAX_SYM * g.llr_sz / 32 + 1;
  g.ctx = calloc(nb_ctx, sizeof(*g.ctx));
  if (!g.ctx) {
    nr_irx_shutdown();
    return -1;
  }
  g.n = nb_ctx;
  for (int c = 0; c < nb_ctx; c++) {
    nr_irx_ctx_t *x = &g.ctx[c];
    x->q = clCreateCommandQueueWithProperties(g.c, g.d, NULL, &e);
    x->rx = host_buffer(NR_IRX_MAX_SYM * g.rx_sz * sizeof(c16_t));
    x->ch = host_buffer(NR_IRX_MAX_CH * g.ch_sz * sizeof(c16_t));
    x->map = host_buffer(NR_IRX_MAX_SYM * g.stride * sizeof(uint16_t));
    x->scr = host_buffer(g.scr_sz * sizeof(uint32_t));
    x->out = host_buffer(NR_IRX_MAX_SYM * g.llr_sz * sizeof(int16_t));
    x->sym = host_buffer(NR_IRX_MAX_SYM * sizeof(nr_irx_cl_sym_t));
    x->wide = host_buffer(4 * NR_IRX_MAX_SYM * (size_t)g.stride * sizeof(cl_uint));
    x->nwide = host_buffer(sizeof(cl_uint));
    // half4 [estimate][layer][RE][Rx + 1]
    const size_t flt_sz = NR_IRX_MAX_CH * 4 * (size_t)g.stride * (max_nb_rx + 1) * 8;
    x->flt = clCreateBuffer(g.c, CL_MEM_READ_WRITE | CL_MEM_HOST_NO_ACCESS, flt_sz, NULL, NULL);
    // half8 [symbol][layer][RE]
    const size_t def_sz = NR_IRX_MAX_SYM * 4 * (size_t)g.stride * 16;
    x->def = clCreateBuffer(g.c, CL_MEM_READ_WRITE | CL_MEM_HOST_NO_ACCESS, def_sz, NULL, NULL);
    bool ok = e == CL_SUCCESS && x->flt && x->def && x->rx && x->ch && x->map && x->scr && x->out && x->sym && x->wide && x->nwide;
    for (int nb = 0; nb < 2 && ok; nb++)
      for (int k = 0; k < K_N && ok; k++) {
        x->k[nb][k] = clCreateKernel(g.prog[nb][k], kname[k], &e);
        ok = e == CL_SUCCESS;
        x->kdet[nb][k] = clCreateKernel(g.progdet[nb][k], kname_defl[k], &e);
        ok &= e == CL_SUCCESS;
      }
    for (int i = 0; i < 2 && ok; i++) {
      x->kd[i] = clCreateKernel(g.progd[i], "nr_deflation_filters", &e);
      ok = e == CL_SUCCESS;
      x->ka[i] = clCreateKernel(g.progd[i], "nr_deflation_apply", &e);
      ok &= e == CL_SUCCESS;
      x->kdi[i] = clCreateKernel(g.prog1[i], "nr_deflated_int", &e);
      ok &= e == CL_SUCCESS;
    }
    for (int m = 0; m < 4 && ok; m++) {
      x->k1[m] = clCreateKernel(g.prog1[m], "nr_inner_rx_1layer", &e);
      ok = e == CL_SUCCESS;
    }
    for (int m = 0; m < 2 && ok; m++) {
      x->k2i[m] = clCreateKernel(g.prog1[m], "nr_inner_rx_2layer_int", &e);
      ok = e == CL_SUCCESS;
    }
    if (!ok || (g.coherent && map_staging(x) != 0)) {
      nr_irx_shutdown();
      return -1;
    }
  }
  return 0;
}

bool nr_irx_supported(int nb_layers, int nb_rx, int mod_order, int detector)
{
  if (nb_rx < 1 || nb_rx > g.max_nb_rx)
    return false;
  if (nb_layers == 1) // the detector is not used
    return mod_order == 2 || mod_order == 4 || mod_order == 6 || mod_order == 8;
  // 2 to 4 layers: QPSK / 16QAM exact ML (also for L-best, as nr_compute_ML_llr), their MMSE on the CPU; 64 / 256QAM all three
  return nb_layers >= 2 && nb_layers <= 4 && (mod_order == 2 || mod_order == 4 || mod_order == 6 || mod_order == 8)
         && (detector == NR_IRX_DET_LBEST || detector == NR_IRX_DET_ML || (detector == NR_IRX_DET_MMSE && mod_order >= 6));
}

void nr_irx_release(nr_irx_ctx_t *ctx);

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
  if (x && map_staging(x) != 0) {
    nr_irx_release(x);
    x = NULL;
  }
  return x;
}

void nr_irx_release(nr_irx_ctx_t *ctx)
{
  unmap_staging(ctx);
  clFinish(ctx->q);
  pthread_mutex_lock(&g.lock);
  ctx->busy = false;
  pthread_mutex_unlock(&g.lock);
}

void *nr_irx_staging(nr_irx_ctx_t *ctx, int k, int which)
{
  switch (which) {
    case NR_IRX_STAGING_RX:
      return ctx->rx_h && k >= 0 && k < NR_IRX_MAX_SYM ? ctx->rx_h + k * g.rx_sz : NULL;
    case NR_IRX_STAGING_CH:
      return ctx->ch_h && k >= 0 && k < NR_IRX_MAX_CH ? ctx->ch_h + k * g.ch_sz : NULL;
    case NR_IRX_STAGING_REMAP:
      return ctx->map_h && k >= 0 && k < NR_IRX_MAX_SYM ? ctx->map_h + k * g.stride : NULL;
    case NR_IRX_STAGING_SCRAMBLE:
      return k == 0 ? ctx->scr_h : NULL;
    default:
      return NULL;
  }
}

// element offset of a pointer into a mapped staging buffer, -1 if outside
static long staging_off(const void *p, const void *base, size_t bytes, size_t elem)
{
  const char *c = p, *b = base;
  return p && base && c >= b && c < b + bytes ? (long)((c - b) / elem) : -1;
}

// 3 and 4 layers: the deflation filters of the nb_ch channel estimates (first[c]: a symbol of estimate c), the 2-layer
// problems of each symbol, their detector
static int run_deflated(nr_irx_ctx_t *x,
                        const nr_irx_params_t *p,
                        int nsym,
                        uint32_t maxlen,
                        uint32_t total,
                        const cl_uint4 *first,
                        int nb_ch,
                        uint32_t ch_len,
                        cl_mem rxb,
                        cl_mem out)
{
  const int qm = p->mod_order, nl = p->nb_layers;
  const size_t lws[3] = {64, 1, 1}, gre = (maxlen + 63) / 64 * 64;
  cl_command_queue q = x->q;
  int ret = 0;
  cl_kernel k = x->kd[nl - 3];
  const cl_mem a[3] = {x->sym, x->ch, x->flt};
  for (int i = 0; i < 3; i++)
    ret |= clSetKernelArg(k, i, sizeof(cl_mem), &a[i]);
  ret |= clSetKernelArg(k, 3, sizeof(int), &p->nb_rx);
  ret |= clSetKernelArg(k, 4, sizeof(float), &p->lambda);
  ret |= clSetKernelArg(k, 5, sizeof(int), &p->output_shift);
  ret |= clSetKernelArg(k, 6, sizeof(cl_uint), &g.stride);
  ret |= clSetKernelArg(k, 7, sizeof(*first), first);
  const size_t gd[2] = {(ch_len + 63) / 64 * 64, (size_t)nb_ch * nl};
  ret |= clEnqueueNDRangeKernel(q, k, 2, NULL, gd, lws, 0, NULL, NULL);
  k = x->ka[nl - 3];
  const cl_mem b[5] = {x->sym, rxb, x->map, x->flt, x->def};
  for (int i = 0; i < 5; i++)
    ret |= clSetKernelArg(k, i, sizeof(cl_mem), &b[i]);
  ret |= clSetKernelArg(k, 5, sizeof(int), &p->nb_rx);
  ret |= clSetKernelArg(k, 6, sizeof(cl_uint), &g.stride);
  const size_t ga[2] = {gre, nsym};
  ret |= clEnqueueNDRangeKernel(q, k, 2, NULL, ga, lws, 0, NULL, NULL);
  const bool two_pass = qm >= 6 && p->detector == NR_IRX_DET_LBEST;
  if (two_pass) {
    const cl_uint zero = 0;
    ret |= clEnqueueFillBuffer(q, x->nwide, &zero, sizeof(zero), 0, sizeof(zero), 0, NULL, NULL);
  }
  for (int pass = 0; pass <= two_pass; pass++) {
    const int kind = pass ? K_P2 : two_pass ? K_P1 : p->detector == NR_IRX_DET_MMSE ? K_L1 : K_ML;
    k = qm <= 4 ? x->kdi[qm / 2 - 1] : x->kdet[qm / 2 - 3][kind];
    ret |= clSetKernelArg(k, D_SYM, sizeof(cl_mem), &x->sym);
    ret |= clSetKernelArg(k, D_DEF, sizeof(cl_mem), &x->def);
    ret |= clSetKernelArg(k, D_SCR, sizeof(cl_mem), &x->scr);
    ret |= clSetKernelArg(k, D_OUT, sizeof(cl_mem), &out);
    ret |= clSetKernelArg(k, D_NL, sizeof(int), &nl);
    ret |= clSetKernelArg(k, D_LAMBDA, sizeof(float), &p->lambda);
    ret |= clSetKernelArg(k, D_STRIDE, sizeof(cl_uint), &g.stride);
    if (two_pass) {
      ret |= clSetKernelArg(k, D_WIDE, sizeof(cl_mem), &x->wide);
      ret |= clSetKernelArg(k, D_NWIDE, sizeof(cl_mem), &x->nwide);
    }
    const size_t g1[3] = {gre, nl, nsym};
    const size_t g2[1] = {(nl * (size_t)total + 63) / 64 * 64}; // the maximum count, as with 2 layers
    ret |= clEnqueueNDRangeKernel(q, k, pass ? 1 : 3, NULL, pass ? g2 : g1, lws, 0, NULL, NULL);
  }
  return ret;
}

int nr_irx_run(nr_irx_ctx_t *ctx, const nr_irx_sym_t *sym, int nsym, const nr_irx_params_t *p)
{
  if (nsym < 1 || nsym > NR_IRX_MAX_SYM || !nr_irx_supported(p->nb_layers, p->nb_rx, p->mod_order, p->detector) || !ctx->rx_h)
    return -1;
  const int qm = p->mod_order, nl = p->nb_layers, nb = qm / 2 - 3, nb_rx = p->nb_rx;
  const bool direct = sym[0].rx_ant[0] != NULL;
  cl_mem rxb = ctx->rx; // the RX staging, or the region of the antennas' rxdataF
  int out_r = -1; // the region of all the codeword slices when the kernels write them in place
  nr_irx_cl_sym_t d[NR_IRX_MAX_SYM];
  uint32_t maxlen = 0, total = 0;
  size_t out_sz = 0; // int16 in the LLR staging
  cl_uint4 first = {{0}}; // a symbol of each channel estimate
  uint32_t nb_ch = 0, ch_len = 0;
  for (int k = 0; k < nsym; k++) {
    const nr_irx_sym_t *s = &sym[k];
    const long ch = staging_off(s->chF, ctx->ch_h, NR_IRX_MAX_CH * g.ch_sz * sizeof(c16_t), sizeof(c16_t));
    const long map =
        s->re_map ? staging_off(s->re_map, ctx->map_h, NR_IRX_MAX_SYM * g.stride * sizeof(uint16_t), sizeof(uint16_t)) : 0;
    if ((s->rx_ant[0] != NULL) != direct || ch < 0 || map < 0 || s->ch_stride > g.stride || s->length > s->stride
        || s->stride > g.stride
        || (s->scramble && (s->scramble != ctx->scr_h || s->scramble_offset + s->length * nl * qm > g.scr_sz * 32)))
      return -1;
    d[k] = (nr_irx_cl_sym_t){.ch = ch,
                             .map = s->re_map ? (cl_uint)map : NRH_NO_MAP,
                             .length = s->length,
                             .ch_stride = s->ch_stride,
                             .scr = s->scramble ? s->scramble_offset : NRH_NO_SCR,
                             .cpe = {{s->cpe.r, s->cpe.i}},
                             .direct = direct};
    if (direct) { // each antenna's rxdataF, an alloc_host region (register_host returned 0)
      const size_t span = (s->re_map ? (size_t)s->re_map[s->length - 1] + 1 : s->length) * sizeof(c16_t);
      for (int a = 0; a < nb_rx; a++) {
        const int r = region_of(s->rx_ant[a], span);
        if (r < 0 || ((k > 0 || a > 0) && g.region[r].b != rxb))
          return -1;
        rxb = g.region[r].b;
        d[k].rx[a] = ((const char *)s->rx_ant[a] - g.region[r].h) / sizeof(c16_t);
      }
    } else {
      const long rx = staging_off(s->rxF, ctx->rx_h, NR_IRX_MAX_SYM * g.rx_sz * sizeof(c16_t), sizeof(c16_t));
      if (rx < 0)
        return -1;
      for (int a = 0; a < nb_rx; a++)
        d[k].rx[a] = rx + a * s->stride;
    }
    if (nl > 2) {
      uint32_t c = 0;
      while (c < nb_ch && d[first.s[c]].ch != d[k].ch)
        c++;
      if (c == NR_IRX_MAX_CH || s->ch_stride != sym[0].ch_stride)
        return -1;
      if (c == nb_ch)
        first.s[nb_ch++] = k;
      d[k].flt = c;
      const uint32_t n = s->re_map ? s->re_map[s->length - 1] + 1 : s->length;
      ch_len = n > ch_len ? n : ch_len;
    }
    // the codeword slice in place when every slice is in the same region of a coherent GPU
    const int r = g.coherent ? region_of(s->llr_cw, (size_t)s->length * nl * qm * sizeof(int16_t)) : -1;
    out_r = k == 0 ? r : out_r == r ? r : -1;
    maxlen = s->length > maxlen ? s->length : maxlen;
    total += s->length;
  }
  for (int k = 0; k < nsym; k++) {
    d[k].out = out_r >= 0 ? ((const char *)sym[k].llr_cw - g.region[out_r].h) / sizeof(int16_t) : out_sz;
    out_sz += ((size_t)sym[k].length * nl * qm + 63) & ~63ul;
  }
  const cl_mem out = out_r >= 0 ? g.region[out_r].b : ctx->out;
  unmap_staging(ctx);
  cl_command_queue q = ctx->q;
  int ret = clEnqueueWriteBuffer(q, ctx->sym, CL_FALSE, 0, nsym * sizeof(*d), d, 0, NULL, NULL) == CL_SUCCESS ? 0 : -1;
  if (nl > 2)
    ret |= run_deflated(ctx, p, nsym, maxlen, total, &first, nb_ch, ch_len, rxb, out);
  const bool integer = nl <= 2 && (nl == 1 || qm <= 4); // the integer receivers of nr_irx_int.cl
  if (integer) {
    cl_kernel k = nl == 1 ? ctx->k1[qm / 2 - 1] : ctx->k2i[qm / 2 - 1];
    const cl_mem a[6] = {ctx->sym, rxb, ctx->ch, ctx->map, ctx->scr, out};
    for (int i = 0; i < 6; i++)
      ret |= clSetKernelArg(k, i, sizeof(cl_mem), &a[i]);
    ret |= clSetKernelArg(k, 6, sizeof(int), &nb_rx);
    ret |= clSetKernelArg(k, 7, sizeof(int), &p->output_shift);
    const size_t lws[2] = {64, 1}, gws[2] = {(maxlen + 63) / 64 * 64, (size_t)nsym};
    ret |= clEnqueueNDRangeKernel(q, k, 2, NULL, gws, lws, 0, NULL, NULL);
  }
  const int two_pass = !integer && p->detector == NR_IRX_DET_LBEST;
  for (int pass = 0; nl == 2 && pass < !integer + two_pass; pass++) {
    const int kind = pass ? K_P2 : two_pass ? K_P1 : p->detector == NR_IRX_DET_MMSE ? K_L1 : K_ML;
    cl_kernel k = ctx->k[nb][kind];
    ret |= clSetKernelArg(k, A_SYM, sizeof(cl_mem), &ctx->sym);
    ret |= clSetKernelArg(k, A_RX, sizeof(cl_mem), &rxb);
    ret |= clSetKernelArg(k, A_CH, sizeof(cl_mem), &ctx->ch);
    ret |= clSetKernelArg(k, A_MAP, sizeof(cl_mem), &ctx->map);
    ret |= clSetKernelArg(k, A_SCR, sizeof(cl_mem), &ctx->scr);
    ret |= clSetKernelArg(k, A_OUT, sizeof(cl_mem), &out);
    ret |= clSetKernelArg(k, A_NB_RX, sizeof(int), &nb_rx);
    ret |= clSetKernelArg(k, A_LAMBDA, sizeof(float), &p->lambda);
    ret |= clSetKernelArg(k, A_SHIFT, sizeof(int), &p->output_shift);
    if (two_pass) {
      ret |= clSetKernelArg(k, A_WIDE, sizeof(cl_mem), &ctx->wide);
      ret |= clSetKernelArg(k, A_NWIDE, sizeof(cl_mem), &ctx->nwide);
    }
    if (kind == K_P1) {
      const cl_uint zero = 0;
      ret |= clEnqueueFillBuffer(q, ctx->nwide, &zero, sizeof(zero), 0, sizeof(zero), 0, NULL, NULL);
    }
    if (kind == K_P2) { // the maximum count: no host round trip
      const size_t g2 = (2 * (size_t)total + 63) / 64 * 64, l2 = 64;
      ret |= clEnqueueNDRangeKernel(q, k, 1, NULL, &g2, &l2, 0, NULL, NULL);
    } else {
      const size_t lws[2] = {64, 1}, gws[2] = {(maxlen + 63) / 64 * 64, (size_t)nsym * (g.split[nb][kind] ? 2 : 1)};
      ret |= clEnqueueNDRangeKernel(q, k, 2, NULL, gws, lws, 0, NULL, NULL);
    }
  }
  if (out_r >= 0) { // the LLRs are in the codeword buffer once the kernels are done
    ret |= clFinish(q);
  } else {
    cl_int e;
    const int16_t *o =
        clEnqueueMapBuffer(q, ctx->out, CL_TRUE, CL_MAP_READ, 0, out_sz * sizeof(int16_t), 0, NULL, NULL, &e);
    if (e != CL_SUCCESS) {
      map_staging(ctx);
      return -1;
    }
    for (int s = 0; s < nsym && ret == 0; s++)
      memcpy(sym[s].llr_cw, o + d[s].out, (size_t)sym[s].length * nl * qm * sizeof(int16_t));
    clEnqueueUnmapMemObject(q, ctx->out, (void *)o, 0, NULL, NULL);
  }
  // the staging mapped again: the caller may run another batch before release
  return map_staging(ctx) != 0 || ret != 0 ? -1 : 0;
}
