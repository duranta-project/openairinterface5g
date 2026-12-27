/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 *
 * RISC-V V variant of the single-layer and 2-layer receivers of nr_inner_rx_{1,2}layer_simd.c.inc, whose 256-bit
 * shuffle / sign / mulhrs sequences SIMDe emulates 20 to 40 times slower than plain scalar code. Runs on any VLEN and is
 * bit-exact with them, including the wrapping negation of the conjugate (sign_epi16: -(-32768) = -32768).
 */
#include <riscv_vector.h>
#include "common/utils/utils.h"
#include "PHY/TOOLS/tools_defs.h"

// c16_t vectors as e32 elements: unit-stride loads/stores with re/im split by narrowing shifts (rvv_c16_*), instead of
// vlseg2/vsseg2, which the A100 runs one element at a time. RVV_RE/RVV_IM take vl from the enclosing scope.
typedef vint32m2_t rvv_c16_t;
#define RVV_LD2(ptr, vl) __riscv_vle32_v_i32m2((const int32_t *)(ptr), (vl))
#define RVV_RE(t) rvv_c16_re((t), vl)
#define RVV_IM(t) rvv_c16_im((t), vl)

static inline void rvv_store_c16(c16_t *p, vint16m1_t re, vint16m1_t im, size_t vl)
{
  __riscv_vse32_v_i32m2((int32_t *)p, rvv_c16_pack(re, im, vl), vl);
}

// p = {re, im}, or p += {re, im} (wrapping) from the second antenna on
static inline void rvv_acc_c16(c16_t *p, bool add, vint16m1_t re, vint16m1_t im, size_t vl)
{
  if (add) {
    const rvv_c16_t o = RVV_LD2(p, vl);
    re = __riscv_vadd_vv_i16m1(RVV_RE(o), re, vl);
    im = __riscv_vadd_vv_i16m1(RVV_IM(o), im, vl);
  }
  rvv_store_c16(p, re, im, vl);
}

// the same with saturation
static inline void rvv_accs_c16(c16_t *p, bool add, vint16m1_t re, vint16m1_t im, size_t vl)
{
  if (add) {
    const rvv_c16_t o = RVV_LD2(p, vl);
    re = __riscv_vsadd_vv_i16m1(RVV_RE(o), re, vl);
    im = __riscv_vsadd_vv_i16m1(RVV_IM(o), im, vl);
  }
  rvv_store_c16(p, re, im, vl);
}

// conj(a) * b >> shift, saturated to int16
static inline void rvv_conj_mult(vint16m1_t ar,
                                 vint16m1_t ai,
                                 vint16m1_t br,
                                 vint16m1_t bi,
                                 int shift,
                                 size_t vl,
                                 vint16m1_t *re16,
                                 vint16m1_t *im16)
{
  const vint32m2_t re = __riscv_vwmacc_vv_i32m2(__riscv_vwmul_vv_i32m2(ar, br, vl), ai, bi, vl);
  const vint16m1_t nai = __riscv_vneg_v_i16m1(ai, vl);
  const vint32m2_t im = __riscv_vwmacc_vv_i32m2(__riscv_vwmul_vv_i32m2(nai, br, vl), ar, bi, vl);
  *re16 = __riscv_vnclip_wx_i16m1(__riscv_vsra_vx_i32m2(re, (size_t)shift, vl), 0, __RISCV_VXRM_RDN, vl);
  *im16 = __riscv_vnclip_wx_i16m1(__riscv_vsra_vx_i32m2(im, (size_t)shift, vl), 0, __RISCV_VXRM_RDN, vl);
}

// sat16(|a|^2 >> shift)
static inline vint16m1_t rvv_energy(vint16m1_t ar, vint16m1_t ai, int shift, size_t vl)
{
  const vint32m2_t e = __riscv_vwmacc_vv_i32m2(__riscv_vwmul_vv_i32m2(ar, ar, vl), ai, ai, vl);
  return __riscv_vnclip_wx_i16m1(__riscv_vsra_vx_i32m2(e, (size_t)shift, vl), 0, __RISCV_VXRM_RDN, vl);
}

// mulhrs_epi16: ((x amp >> 14) + 1) >> 1, truncated to 16 bits
static inline vint16m1_t rvv_mulhrs(vint16m1_t x, int16_t amp, size_t vl)
{
  vint32m2_t p = __riscv_vwmul_vx_i32m2(x, amp, vl);
  p = __riscv_vsra_vx_i32m2(__riscv_vadd_vx_i32m2(__riscv_vsra_vx_i32m2(p, 14, vl), 1, vl), 1, vl);
  return __riscv_vnsra_wx_i16m1(p, 0, vl);
}

// h rotated by the PTRS CPE: cpx_mult(h, cpe, 15), or nr_cpe_id_* for the identity
static inline void rvv_cpe_rot(vint16m1_t *cr, vint16m1_t *ci, c16_t cpe, bool rot, size_t vl)
{
  if (!rot) {
    const vbool16_t pr = __riscv_vmsgt_vx_i16m1_b16(*cr, 0, vl), pi = __riscv_vmsgt_vx_i16m1_b16(*ci, 0, vl);
    *cr = __riscv_vmax_vx_i16m1(__riscv_vsub_vx_i16m1_mu(pr, *cr, *cr, 1, vl), -32767, vl);
    *ci = __riscv_vmax_vx_i16m1(__riscv_vsub_vx_i16m1_mu(pi, *ci, *ci, 1, vl), -32767, vl);
    return;
  }
  const vint16m1_t nci = __riscv_vneg_v_i16m1(*ci, vl);
  const vint32m2_t re = __riscv_vwmacc_vx_i32m2(__riscv_vwmul_vx_i32m2(*cr, cpe.r, vl), cpe.i, nci, vl);
  const vint32m2_t im = __riscv_vwmacc_vx_i32m2(__riscv_vwmul_vx_i32m2(*ci, cpe.r, vl), cpe.i, *cr, vl);
  *cr = __riscv_vnclip_wx_i16m1(__riscv_vsra_vx_i32m2(re, 15, vl), 0, __RISCV_VXRM_RDN, vl);
  *ci = __riscv_vnclip_wx_i16m1(__riscv_vsra_vx_i32m2(im, 15, vl), 0, __RISCV_VXRM_RDN, vl);
}

// n: REs, where the SIMD variants take vectors
static void nr_mrc_1layer_rvv(uint32_t n,
                              uint32_t buffer_length,
                              int nb_rx_ant,
                              const c16_t *rxF,
                              const c16_t *chF,
                              c16_t cpe,
                              int mod_order,
                              int output_shift,
                              c16_t *rxComp,
                              c16_t *maga,
                              c16_t *magb,
                              c16_t *magc)
{
  const int16_t ampa = mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : QAM256_n1;
  const int16_t ampb = mod_order == 6 ? QAM64_n2 : QAM256_n2;
  const bool rot = !nr_cpe_is_identity(cpe);
  for (int a = 0; a < nb_rx_ant; a++) {
    const c16_t *y = &rxF[a * buffer_length], *h = &chF[a * buffer_length];
    for (uint32_t k = 0; k < n;) {
      const size_t vl = __riscv_vsetvl_e16m1(n - k);
      const rvv_c16_t vh = RVV_LD2(&h[k], vl), vy = RVV_LD2(&y[k], vl);
      const vint16m1_t hr = RVV_RE(vh), hi = RVV_IM(vh);
      vint16m1_t rr = hr, ri = hi, re, im;
      rvv_cpe_rot(&rr, &ri, cpe, rot, vl);
      rvv_conj_mult(rr, ri, RVV_RE(vy), RVV_IM(vy), output_shift, vl, &re, &im);
      rvv_acc_c16(&rxComp[k], a, re, im, vl);
      if (mod_order > 2) {
        const vint16m1_t e = rvv_energy(hr, hi, output_shift, vl);
        const vint16m1_t ma = rvv_mulhrs(e, ampa, vl);
        rvv_acc_c16(&maga[k], a, ma, ma, vl);
        if (mod_order > 4) {
          const vint16m1_t mb = rvv_mulhrs(e, ampb, vl);
          rvv_acc_c16(&magb[k], a, mb, mb, vl);
        }
        if (mod_order > 6) {
          const vint16m1_t mc = rvv_mulhrs(e, QAM256_n3, vl);
          rvv_acc_c16(&magc[k], a, mc, mc, vl);
        }
      }
      k += vl;
    }
  }
}

// llr *= s, s = +-1 (low 16 bits of the products, as mullo_epi16)
static inline void rvv_descramble(int16_t *llr, const int16_t *s, size_t n)
{
  for (size_t k = 0, vl; k < n; k += vl) {
    vl = __riscv_vsetvl_e16m4(n - k);
    __riscv_vse16_v_i16m4(&llr[k], __riscv_vmul_vv_i16m4(__riscv_vle16_v_i16m4(&llr[k], vl), __riscv_vle16_v_i16m4(&s[k], vl), vl), vl);
  }
}

enum { RVV_TILE = 256 }; // REs, a multiple of the 64 lanes of VLEN 1024

static void nr_inner_rx_1layer_rvv(uint32_t length,
                                   uint32_t buffer_length,
                                   int nb_rx_ant,
                                   c16_t rxFext[nb_rx_ant][buffer_length],
                                   c16_t chFext[nb_rx_ant][buffer_length],
                                   c16_t cpe,
                                   int mod_order,
                                   int output_shift,
                                   int16_t *llr,
                                   const int16_t *scramble)
{
  __attribute__((aligned(64))) c16_t z[RVV_TILE], ma[RVV_TILE], mb[RVV_TILE], mc[RVV_TILE];
  for (uint32_t base = 0; base < length; base += RVV_TILE) {
    const uint32_t n = min(length - base, (uint32_t)RVV_TILE);
    const c16_t *y = &rxFext[0][base], *h = &chFext[0][base];
    nr_mrc_1layer_rvv(n, buffer_length, nb_rx_ant, y, h, cpe, mod_order, output_shift, z, ma, mb, mc);
    int16_t *out = llr + (size_t)base * mod_order;
    nr_compute_llr(z, ma, mb, mc, out, n, 0, mod_order);
    if (scramble)
      rvv_descramble(out, scramble + (size_t)base * mod_order, n * mod_order);
  }
}

static void nr_inner_rx_2layer_rvv(uint32_t length,
                                   uint32_t buffer_length,
                                   int nb_rx_ant,
                                   c16_t rxFext[nb_rx_ant][buffer_length],
                                   c16_t chFext[2][nb_rx_ant][buffer_length],
                                   c16_t cpe,
                                   const uint8_t mod_orders[2],
                                   int lbest,
                                   float lambda,
                                   int output_shift,
                                   int16_t *llr0,
                                   int16_t *llr1,
                                   int16_t *llr_cw,
                                   const int16_t *scramble)
{
  const bool l1 = lbest == NR_LBEST_L1;
  const int mod_order = mod_orders[0]; // of both layers but for L = 1
  const int16_t amp = mod_order == 4 ? QAM16_n1 : mod_order == 6 ? QAM64_n1 : QAM256_n1;
  const bool rot = !nr_cpe_is_identity(cpe);
  // z: matched filter; g: Gram diagonal (L = 1) or first QAM thresholds; r01, r10: h_0^H h_1 and h_1^H h_0
  __attribute__((aligned(64))) c16_t z[2][RVV_TILE], g[2][RVV_TILE], r01[RVV_TILE], r10[RVV_TILE];
  __attribute__((aligned(64))) int16_t tl[2][(RVV_TILE + 16) * 8];

  for (uint32_t base = 0; base < length; base += RVV_TILE) {
    // no last tile below the 16 REs of the SIMD detectors, as in nr_inner_rx_2layer_simd.c.inc
    if (length >= 16 && length - base < 16)
      base = (length - 16) & ~15u;
    const uint32_t tre = min(length - base, (uint32_t)RVV_TILE), n = min(buffer_length - base, (uint32_t)RVV_TILE);
    for (int a = 0; a < nb_rx_ant; a++) {
      const c16_t *y = &rxFext[a][base], *h0 = &chFext[0][a][base], *h1 = &chFext[1][a][base];
      for (uint32_t k = 0; k < n;) {
        const size_t vl = __riscv_vsetvl_e16m1(n - k);
        const rvv_c16_t vy = RVV_LD2(&y[k], vl), v0 = RVV_LD2(&h0[k], vl), v1 = RVV_LD2(&h1[k], vl);
        const vint16m1_t yr = RVV_RE(vy), yi = RVV_IM(vy);
        const vint16m1_t h0r = RVV_RE(v0), h0i = RVV_IM(v0), h1r = RVV_RE(v1), h1i = RVV_IM(v1);
        vint16m1_t rr = h0r, ri = h0i, re, im;
        rvv_cpe_rot(&rr, &ri, cpe, rot, vl);
        rvv_conj_mult(rr, ri, yr, yi, output_shift, vl, &re, &im);
        rvv_acc_c16(&z[0][k], a, re, im, vl);
        rr = h1r;
        ri = h1i;
        rvv_cpe_rot(&rr, &ri, cpe, rot, vl);
        rvv_conj_mult(rr, ri, yr, yi, output_shift, vl, &re, &im);
        rvv_acc_c16(&z[1][k], a, re, im, vl);
        rvv_conj_mult(h0r, h0i, h1r, h1i, output_shift, vl, &re, &im);
        rvv_accs_c16(&r01[k], a, re, im, vl);
        rvv_conj_mult(h1r, h1i, h0r, h0i, output_shift, vl, &re, &im);
        rvv_accs_c16(&r10[k], a, re, im, vl);
        if (l1) {
          rvv_conj_mult(h0r, h0i, h0r, h0i, output_shift, vl, &re, &im);
          rvv_accs_c16(&g[0][k], a, re, im, vl);
          rvv_conj_mult(h1r, h1i, h1r, h1i, output_shift, vl, &re, &im);
          rvv_accs_c16(&g[1][k], a, re, im, vl);
        } else if (mod_order > 2) {
          const vint16m1_t m0 = rvv_mulhrs(rvv_energy(h0r, h0i, output_shift, vl), amp, vl);
          const vint16m1_t m1 = rvv_mulhrs(rvv_energy(h1r, h1i, output_shift, vl), amp, vl);
          rvv_acc_c16(&g[0][k], a, m0, m0, vl);
          rvv_acc_c16(&g[1][k], a, m1, m1, vl);
        }
        k += vl;
      }
    }

    int16_t *l0 = llr_cw ? tl[0] : llr0 + (size_t)base * mod_order;
    int16_t *l1_out = llr_cw ? tl[1] : llr1 + (size_t)base * mod_orders[1];
    if (l1)
      nr_compute_lbest1_llr(z[0], z[1], g[0], r01, r10, g[1], l0, l1_out, tre, mod_order, mod_orders[1], lambda);
    else
      nr_compute_ML_llr(z[0], z[1], g[0], g[1], l0, l1_out, r01, r10, tre, mod_order, lbest, lambda);
    if (llr_cw) {
      int16_t *cw = llr_cw + (size_t)base * 2 * mod_order;
      nr_layer_demapping(2, mod_order, tre, (int16_t *[]){tl[0], tl[1]}, cw);
      if (scramble)
        rvv_descramble(cw, scramble + (size_t)base * 2 * mod_order, tre * 2 * mod_order);
    }
  }
}
