#include <string.h>
#include <riscv_vector.h>
// generated: BG1 Zc=192, RVV (staged e8m8/m4/m2/m1), factored
// 319 terms vs 2097 expanded (6.57x); no lag, no epilogue, any Zc
static inline void ldpc192_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[1536] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (26 rows)
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+13,128);
      a1=__riscv_vle8_v_u8m4(cb+76,128);
      a2=__riscv_vle8_v_u8m4(cb+84,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+115,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+403,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+442,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+471,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+818,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+844,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+904,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1225,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1329,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1152,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1619,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1632,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1676,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1984,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2064,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2101,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2311,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2328,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2465,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2763,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2827,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2841,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3128,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3211,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3232,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3519,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3581,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3634,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3936,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3969,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3972,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4327,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4333,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4337,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4625,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4647,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4758,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5000,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5141,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5157,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5396,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5401,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5464,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5783,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5813,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5859,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6250,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6256,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6306,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6636,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6642,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6659,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6960,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6962,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6991,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7309,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+7435,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7476,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7693,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+7719,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7818,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+8176,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8218,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8229,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+0+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+140,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+565,128),128);
      __riscv_vse8_v_u8m4(d+768+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+86,128);
      a1=__riscv_vle8_v_u8m4(cb+2369,128);
      a2=__riscv_vle8_v_u8m4(cb+3841,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4383,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5084,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6589,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6930,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7713,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1152+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+9,128);
      a1=__riscv_vle8_v_u8m4(cb+446,128);
      a2=__riscv_vle8_v_u8m4(cb+1660,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2829,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3170,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5490,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1344+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+174,128);
      a1=__riscv_vle8_v_u8m4(cb+424,128);
      a2=__riscv_vle8_v_u8m4(cb+3969,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4357,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5049,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6639,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6975,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7762,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1728+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+485,128);
      a1=__riscv_vle8_v_u8m4(cb+915,128);
      a2=__riscv_vle8_v_u8m4(cb+1618,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2799,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3263,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5538,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1920+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+77,128);
      a1=__riscv_vle8_v_u8m4(cb+570,128);
      a2=__riscv_vle8_v_u8m4(cb+4014,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4264,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5042,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6986,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+2304+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+142,128);
      a1=__riscv_vle8_v_u8m4(cb+4664,128);
      a2=__riscv_vle8_v_u8m4(cb+5897,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6233,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6683,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8076,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+2688+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+68,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5487,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6225,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6694,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8247,128),128);
      __riscv_vse8_v_u8m4(d+3264+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+514,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4771,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5080,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7044,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7300,128),128);
      __riscv_vse8_v_u8m4(d+3456+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+145,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+405,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2840,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3122,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3845,128),128);
      __riscv_vse8_v_u8m4(d+3648+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+397,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2022,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6280,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7701,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8161,128),128);
      __riscv_vse8_v_u8m4(d+4032+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+30,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4619,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5033,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6550,128),128);
      __riscv_vse8_v_u8m4(d+4224+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+408,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+857,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3901,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6939,128),128);
      __riscv_vse8_v_u8m4(d+4416+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+456,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2321,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2879,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5496,128),128);
      __riscv_vse8_v_u8m4(d+4800+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+71,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+849,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1612,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5896,128),128);
      __riscv_vse8_v_u8m4(d+4992+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+386,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2306,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3173,128),128);
      __riscv_vse8_v_u8m4(d+5184+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+30,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1555,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7348,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8146,128),128);
      __riscv_vse8_v_u8m4(d+5376+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+515,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+776,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4393,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8169,128),128);
      __riscv_vse8_v_u8m4(d+6336+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+38,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2836,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5770,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6648,128),128);
      __riscv_vse8_v_u8m4(d+6528+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+18,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5497,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5865,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6933,128),128);
      __riscv_vse8_v_u8m4(d+6912+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+185,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3633,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3937,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4630,128),128);
      __riscv_vse8_v_u8m4(d+7296+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+450,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1245,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2842,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7401,128),128);
      __riscv_vse8_v_u8m4(d+7488+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+175,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3109,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6648,128),128);
      __riscv_vse8_v_u8m4(d+7680+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+436,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1274,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3595,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7008,128),128);
      __riscv_vse8_v_u8m4(d+7872+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+519,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2453,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3855,128),128);
      __riscv_vse8_v_u8m4(d+8640+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+13,64);
      a1=__riscv_vle8_v_u8m2(cb+76,64);
      a2=__riscv_vle8_v_u8m2(cb+84,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+115,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+403,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+442,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+471,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+818,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+844,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+904,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1225,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1329,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1152,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1619,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1632,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1676,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1984,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2064,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2101,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2311,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2328,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2465,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2763,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2827,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2841,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3128,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3211,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3232,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3519,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3581,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3634,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3936,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3969,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3972,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4327,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4333,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4337,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4625,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4647,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4758,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5000,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5141,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5157,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5396,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5401,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5464,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5783,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5813,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5859,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6250,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6256,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6306,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6636,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6642,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6659,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6960,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6962,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6991,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7309,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+7435,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7476,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7693,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+7719,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7818,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+8176,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8218,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8229,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+140,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+565,64),64);
      __riscv_vse8_v_u8m2(d+768+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+86,64);
      a1=__riscv_vle8_v_u8m2(cb+2369,64);
      a2=__riscv_vle8_v_u8m2(cb+3841,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4383,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5084,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6589,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6930,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7713,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1152+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+9,64);
      a1=__riscv_vle8_v_u8m2(cb+446,64);
      a2=__riscv_vle8_v_u8m2(cb+1660,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2829,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3170,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5490,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1344+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+174,64);
      a1=__riscv_vle8_v_u8m2(cb+424,64);
      a2=__riscv_vle8_v_u8m2(cb+3969,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4357,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5049,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6639,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6975,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7762,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1728+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+485,64);
      a1=__riscv_vle8_v_u8m2(cb+915,64);
      a2=__riscv_vle8_v_u8m2(cb+1618,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2799,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3263,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5538,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1920+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+77,64);
      a1=__riscv_vle8_v_u8m2(cb+570,64);
      a2=__riscv_vle8_v_u8m2(cb+4014,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4264,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5042,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6986,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+2304+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+142,64);
      a1=__riscv_vle8_v_u8m2(cb+4664,64);
      a2=__riscv_vle8_v_u8m2(cb+5897,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6233,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6683,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8076,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+2688+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+68,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5487,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6225,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6694,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8247,64),64);
      __riscv_vse8_v_u8m2(d+3264+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+514,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4771,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5080,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7044,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7300,64),64);
      __riscv_vse8_v_u8m2(d+3456+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+145,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+405,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2840,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3122,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3845,64),64);
      __riscv_vse8_v_u8m2(d+3648+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+397,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2022,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6280,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7701,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8161,64),64);
      __riscv_vse8_v_u8m2(d+4032+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+30,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4619,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5033,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6550,64),64);
      __riscv_vse8_v_u8m2(d+4224+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+408,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+857,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3901,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6939,64),64);
      __riscv_vse8_v_u8m2(d+4416+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+456,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2321,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2879,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5496,64),64);
      __riscv_vse8_v_u8m2(d+4800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+71,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+849,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1612,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5896,64),64);
      __riscv_vse8_v_u8m2(d+4992+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+386,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2306,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3173,64),64);
      __riscv_vse8_v_u8m2(d+5184+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+30,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1555,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7348,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8146,64),64);
      __riscv_vse8_v_u8m2(d+5376+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+515,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+776,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4393,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8169,64),64);
      __riscv_vse8_v_u8m2(d+6336+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+38,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2836,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5770,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6648,64),64);
      __riscv_vse8_v_u8m2(d+6528+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+18,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5497,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5865,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6933,64),64);
      __riscv_vse8_v_u8m2(d+6912+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+185,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3633,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3937,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4630,64),64);
      __riscv_vse8_v_u8m2(d+7296+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+450,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1245,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2842,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7401,64),64);
      __riscv_vse8_v_u8m2(d+7488+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+175,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3109,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6648,64),64);
      __riscv_vse8_v_u8m2(d+7680+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+436,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1274,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3595,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7008,64),64);
      __riscv_vse8_v_u8m2(d+7872+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+519,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2453,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3855,64),64);
      __riscv_vse8_v_u8m2(d+8640+pos,a0,64); }
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,192); memcpy(kd+192,d,192);

  // pass 2: kernel row P1 = rot(P0,1) + 17 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+1,128);
      a1=__riscv_vle8_v_u8m4(cb+115,128);
      a2=__riscv_vle8_v_u8m4(cb+403,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+818,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1329,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2101,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2328,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3581,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3936,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4333,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4625,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5157,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5783,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6250,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6962,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7476,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7818,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8218,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+192+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1,64);
      a1=__riscv_vle8_v_u8m2(cb+115,64);
      a2=__riscv_vle8_v_u8m2(cb+403,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+818,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1329,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2101,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2328,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3581,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3936,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4333,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4625,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5157,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5783,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6250,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6962,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7476,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7818,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8218,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+192+pos,a0,64); }
  }
  memcpy(kd+384,d+192,192); memcpy(kd+384+192,d+192,192);

  // pass 3: kernel row P2 = rot(P1,0) rot(P0,0) + 16 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+384,128);
      a1=__riscv_vle8_v_u8m4(kb+0,128);
      a2=__riscv_vle8_v_u8m4(cb+76,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+844,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1225,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1632,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2064,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2827,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3211,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3634,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4327,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4758,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5401,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5859,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6306,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6642,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7435,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8176,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+384+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+384,64);
      a1=__riscv_vle8_v_u8m2(kb+0,64);
      a2=__riscv_vle8_v_u8m2(cb+76,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+844,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1225,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1632,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2064,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2827,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3211,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3634,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4327,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4758,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5401,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5859,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6306,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6642,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7435,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8176,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+384+pos,a0,64); }
  }
  memcpy(kd+768,d+384,192); memcpy(kd+768+192,d+384,192);

  // pass 4: kernel row P3 = rot(P0,1) + 17 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+1,128);
      a1=__riscv_vle8_v_u8m4(cb+84,128);
      a2=__riscv_vle8_v_u8m4(cb+471,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1152,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1619,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2311,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2841,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3128,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3972,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4337,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4647,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5141,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5396,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6256,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6636,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6991,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7719,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8229,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+576+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1,64);
      a1=__riscv_vle8_v_u8m2(cb+84,64);
      a2=__riscv_vle8_v_u8m2(cb+471,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1152,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1619,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2311,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2841,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3128,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3972,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4337,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4647,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5141,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5396,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6256,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6636,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6991,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7719,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8229,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+576+pos,a0,64); }
  }
  memcpy(kd+1152,d+576,192); memcpy(kd+1152+192,d+576,192);

  // pass 5: 17 extension rows that reference the kernel
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+157,128);
      a1=__riscv_vle8_v_u8m4(cb+3,128);
      a2=__riscv_vle8_v_u8m4(cb+398,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1267,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4774,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6193,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8115,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+960+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+67,128);
      a1=__riscv_vle8_v_u8m4(kb+938,128);
      a2=__riscv_vle8_v_u8m4(cb+115,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+563,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1317,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4626,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6183,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7328,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+8240,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1536+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+142,128);
      a1=__riscv_vle8_v_u8m4(kb+499,128);
      a2=__riscv_vle8_v_u8m4(cb+48,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+486,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4616,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6191,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+8252,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+2112+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+562,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+121,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1329,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2762,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7795,128),128);
      __riscv_vse8_v_u8m4(d+2496+pos,a0,128); }
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+1229,128);
      a1=__riscv_vle8_v_u8m4(cb+49,128);
      a2=__riscv_vle8_v_u8m4(cb+386,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3858,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5118,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6967,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+2880+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+57,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+397,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1298,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4281,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7777,128),128);
      __riscv_vse8_v_u8m4(d+3072+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+59,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+187,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1166,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3528,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4373,128),128);
      __riscv_vse8_v_u8m4(d+3840+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+42,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+106,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1310,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1579,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4371,128),128);
      __riscv_vse8_v_u8m4(d+4608+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1230,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+444,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5381,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7059,128),128);
      __riscv_vse8_v_u8m4(d+5568+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+858,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+159,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3877,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5060,128),128);
      __riscv_vse8_v_u8m4(d+5760+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+66,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1216,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+484,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2711,128),128);
      __riscv_vse8_v_u8m4(d+5952+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+863,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+102,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4617,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5551,128),128);
      __riscv_vse8_v_u8m4(d+6144+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+74,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+512,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2447,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4610,128),128);
      __riscv_vse8_v_u8m4(d+6720+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+499,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+461,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5074,128),128);
      __riscv_vse8_v_u8m4(d+7104+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+794,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+113,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1550,128),128);
      __riscv_vse8_v_u8m4(d+8064+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1320,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+497,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6276,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7026,128),128);
      __riscv_vse8_v_u8m4(d+8256+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+82,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+80,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2766,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3619,128),128);
      __riscv_vse8_v_u8m4(d+8448+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+157,64);
      a1=__riscv_vle8_v_u8m2(cb+3,64);
      a2=__riscv_vle8_v_u8m2(cb+398,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1267,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4774,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6193,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8115,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+960+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+67,64);
      a1=__riscv_vle8_v_u8m2(kb+938,64);
      a2=__riscv_vle8_v_u8m2(cb+115,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+563,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1317,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4626,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6183,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+7328,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+8240,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1536+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+142,64);
      a1=__riscv_vle8_v_u8m2(kb+499,64);
      a2=__riscv_vle8_v_u8m2(cb+48,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+486,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4616,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6191,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+8252,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+2112+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+562,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+121,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1329,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2762,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7795,64),64);
      __riscv_vse8_v_u8m2(d+2496+pos,a0,64); }
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1229,64);
      a1=__riscv_vle8_v_u8m2(cb+49,64);
      a2=__riscv_vle8_v_u8m2(cb+386,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3858,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5118,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6967,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+2880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+57,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+397,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1298,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4281,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7777,64),64);
      __riscv_vse8_v_u8m2(d+3072+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+59,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+187,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1166,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3528,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4373,64),64);
      __riscv_vse8_v_u8m2(d+3840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+42,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+106,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1310,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1579,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4371,64),64);
      __riscv_vse8_v_u8m2(d+4608+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1230,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+444,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5381,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7059,64),64);
      __riscv_vse8_v_u8m2(d+5568+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+858,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+159,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3877,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5060,64),64);
      __riscv_vse8_v_u8m2(d+5760+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+66,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1216,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+484,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2711,64),64);
      __riscv_vse8_v_u8m2(d+5952+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+863,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+102,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4617,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5551,64),64);
      __riscv_vse8_v_u8m2(d+6144+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+74,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+512,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2447,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4610,64),64);
      __riscv_vse8_v_u8m2(d+6720+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+499,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+461,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5074,64),64);
      __riscv_vse8_v_u8m2(d+7104+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+794,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+113,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1550,64),64);
      __riscv_vse8_v_u8m2(d+8064+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1320,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+497,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6276,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+7026,64),64);
      __riscv_vse8_v_u8m2(d+8256+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+82,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+80,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2766,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3619,64),64);
      __riscv_vse8_v_u8m2(d+8448+pos,a0,64); }
  }
}
