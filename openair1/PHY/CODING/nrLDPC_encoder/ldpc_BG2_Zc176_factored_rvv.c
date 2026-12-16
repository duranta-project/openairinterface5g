#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=176, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1475 expanded (8.53x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc176_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[1408] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+128<=176; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+16,128);
      a1=__riscv_vle8_v_u8m4(cb+97,128);
      a2=__riscv_vle8_v_u8m4(cb+155,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+404,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+494,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+519,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+717,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+877,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1058,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1120,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1162,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1470,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1489,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1581,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1886,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1760,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2128,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2151,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2166,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2500,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2552,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2832,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2957,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2986,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3272,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3290,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3300,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+0+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+111,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+377,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2286,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2487,128),128);
      __riscv_vse8_v_u8m4(d+1760+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+173,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2143,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2486,128),128);
      __riscv_vse8_v_u8m4(d+3168+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+370,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+867,128),128);
      __riscv_vse8_v_u8m4(d+3872+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+110,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1188,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1910,128),128);
      __riscv_vse8_v_u8m4(d+4048+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+465,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+812,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3229,128),128);
      __riscv_vse8_v_u8m4(d+4224+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+72,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1896,128),128);
      __riscv_vse8_v_u8m4(d+4400+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+42,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2216,128),128);
      __riscv_vse8_v_u8m4(d+4752+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+416,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+728,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1909,128),128);
      __riscv_vse8_v_u8m4(d+4928+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+139,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1569,128),128);
      __riscv_vse8_v_u8m4(d+5104+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+788,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1933,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2557,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3197,128),128);
      __riscv_vse8_v_u8m4(d+5280+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+73,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+858,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2593,128),128);
      __riscv_vse8_v_u8m4(d+6336+pos,a0,128); }
  }
  for (; pos<176; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(176-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+16,vl);
      a1=__riscv_vle8_v_u8m1(cb+97,vl);
      a2=__riscv_vle8_v_u8m1(cb+155,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+404,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+494,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+519,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+717,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+877,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1058,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1120,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1162,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1470,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1489,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1581,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1886,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1760,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2128,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2151,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2166,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2500,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2552,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2832,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2957,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2986,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3272,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+3290,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3300,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+111,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+377,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2286,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2487,vl),vl);
      __riscv_vse8_v_u8m1(d+1760+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+173,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2143,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2486,vl),vl);
      __riscv_vse8_v_u8m1(d+3168+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+370,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+867,vl),vl);
      __riscv_vse8_v_u8m1(d+3872+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+110,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1188,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1910,vl),vl);
      __riscv_vse8_v_u8m1(d+4048+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+465,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+812,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3229,vl),vl);
      __riscv_vse8_v_u8m1(d+4224+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+72,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1896,vl),vl);
      __riscv_vse8_v_u8m1(d+4400+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+42,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2216,vl),vl);
      __riscv_vse8_v_u8m1(d+4752+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+416,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+728,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1909,vl),vl);
      __riscv_vse8_v_u8m1(d+4928+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+139,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1569,vl),vl);
      __riscv_vse8_v_u8m1(d+5104+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+788,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1933,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2557,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3197,vl),vl);
      __riscv_vse8_v_u8m1(d+5280+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+73,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+858,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2593,vl),vl);
      __riscv_vse8_v_u8m1(d+6336+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,176); memcpy(kd+176,d,176);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+128<=176; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+0,128);
      a1=__riscv_vle8_v_u8m4(cb+156,128);
      a2=__riscv_vle8_v_u8m4(cb+495,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+718,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1059,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2152,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3291,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+176+pos,a0,128); }
  }
  for (; pos<176; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(176-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+0,vl);
      a1=__riscv_vle8_v_u8m1(cb+156,vl);
      a2=__riscv_vle8_v_u8m1(cb+495,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+718,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1059,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2152,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3291,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+176+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+352,d+176,176); memcpy(kd+352+176,d+176,176);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+128<=176; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+352,128);
      a1=__riscv_vle8_v_u8m4(cb+17,128);
      a2=__riscv_vle8_v_u8m4(cb+1121,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1471,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1761,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2167,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2501,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2987,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3301,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+352+pos,a0,128); }
  }
  for (; pos<176; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(176-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+352,vl);
      a1=__riscv_vle8_v_u8m1(cb+17,vl);
      a2=__riscv_vle8_v_u8m1(cb+1121,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1471,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1761,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2167,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2501,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2987,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3301,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+352+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+704,d+352,176); memcpy(kd+704+176,d+352,176);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+128<=176; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+704,128);
      a1=__riscv_vle8_v_u8m4(kb+1,128);
      a2=__riscv_vle8_v_u8m4(cb+98,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+520,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1163,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1490,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2958,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+528+pos,a0,128); }
  }
  for (; pos<176; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(176-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+704,vl);
      a1=__riscv_vle8_v_u8m1(kb+1,vl);
      a2=__riscv_vle8_v_u8m1(cb+98,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+520,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1163,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1490,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2958,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+528+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+1056,d+528,176); memcpy(kd+1056+176,d+528,176);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+128<=176; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+435,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+86,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+419,128),128);
      __riscv_vse8_v_u8m4(d+704+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+412,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+79,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+436,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1795,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2567,128),128);
      __riscv_vse8_v_u8m4(d+880+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+381,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+47,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1914,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2474,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3323,128),128);
      __riscv_vse8_v_u8m4(d+1056+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+399,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1111,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+400,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1885,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2488,128),128);
      __riscv_vse8_v_u8m4(d+1232+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+865,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+53,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+383,128),128);
      __riscv_vse8_v_u8m4(d+1408+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+99,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+416,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+456,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2958,128),128);
      __riscv_vse8_v_u8m4(d+1584+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1197,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+91,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2639,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3192,128),128);
      __riscv_vse8_v_u8m4(d+1936+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+356,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+474,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1067,128),128);
      __riscv_vse8_v_u8m4(d+2112+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1183,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+29,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+443,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2843,128),128);
      __riscv_vse8_v_u8m4(d+2288+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+360,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1222,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+363,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2257,128),128);
      __riscv_vse8_v_u8m4(d+2464+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+103,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+392,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+137,128),128);
      __riscv_vse8_v_u8m4(d+2640+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+369,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+869,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+430,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3326,128),128);
      __riscv_vse8_v_u8m4(d+2816+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+414,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+867,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+486,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1783,128),128);
      __riscv_vse8_v_u8m4(d+2992+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+145,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+13,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+487,128),128);
      __riscv_vse8_v_u8m4(d+3344+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+525,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+480,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1460,128),128);
      __riscv_vse8_v_u8m4(d+3520+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1096,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+156,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2982,128),128);
      __riscv_vse8_v_u8m4(d+3696+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+757,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1201,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+740,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2502,128),128);
      __riscv_vse8_v_u8m4(d+4576+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1204,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+469,128),128);
      __riscv_vse8_v_u8m4(d+5456+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+846,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+116,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1833,128),128);
      __riscv_vse8_v_u8m4(d+5632+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+29,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+809,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2601,128),128);
      __riscv_vse8_v_u8m4(d+5808+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+745,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1218,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+11,128),128);
      __riscv_vse8_v_u8m4(d+5984+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+524,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+478,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1912,128),128);
      __riscv_vse8_v_u8m4(d+6160+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+167,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1094,128),128);
      __riscv_vse8_v_u8m4(d+6512+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+371,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+464,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1767,128),128);
      __riscv_vse8_v_u8m4(d+6688+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+809,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+109,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2470,128),128);
      __riscv_vse8_v_u8m4(d+6864+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+156,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1138,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+864,128),128);
      __riscv_vse8_v_u8m4(d+7040+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+360,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+484,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1766,128),128);
      __riscv_vse8_v_u8m4(d+7216+pos,a0,128); }
  }
  for (; pos<176; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(176-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+435,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+86,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+419,vl),vl);
      __riscv_vse8_v_u8m1(d+704+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+412,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+79,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+436,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1795,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2567,vl),vl);
      __riscv_vse8_v_u8m1(d+880+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+381,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+47,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1914,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2474,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3323,vl),vl);
      __riscv_vse8_v_u8m1(d+1056+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+399,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1111,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+400,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1885,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2488,vl),vl);
      __riscv_vse8_v_u8m1(d+1232+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+865,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+53,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+383,vl),vl);
      __riscv_vse8_v_u8m1(d+1408+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+99,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+416,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+456,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2958,vl),vl);
      __riscv_vse8_v_u8m1(d+1584+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1197,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+91,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2639,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3192,vl),vl);
      __riscv_vse8_v_u8m1(d+1936+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+356,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+474,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1067,vl),vl);
      __riscv_vse8_v_u8m1(d+2112+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1183,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+29,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+443,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2843,vl),vl);
      __riscv_vse8_v_u8m1(d+2288+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+360,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1222,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+363,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2257,vl),vl);
      __riscv_vse8_v_u8m1(d+2464+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+103,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+392,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+137,vl),vl);
      __riscv_vse8_v_u8m1(d+2640+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+369,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+869,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+430,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3326,vl),vl);
      __riscv_vse8_v_u8m1(d+2816+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+414,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+867,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+486,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1783,vl),vl);
      __riscv_vse8_v_u8m1(d+2992+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+145,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+13,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+487,vl),vl);
      __riscv_vse8_v_u8m1(d+3344+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+525,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+480,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1460,vl),vl);
      __riscv_vse8_v_u8m1(d+3520+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1096,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+156,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2982,vl),vl);
      __riscv_vse8_v_u8m1(d+3696+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+757,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1201,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+740,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2502,vl),vl);
      __riscv_vse8_v_u8m1(d+4576+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1204,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+469,vl),vl);
      __riscv_vse8_v_u8m1(d+5456+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+846,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+116,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1833,vl),vl);
      __riscv_vse8_v_u8m1(d+5632+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+29,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+809,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2601,vl),vl);
      __riscv_vse8_v_u8m1(d+5808+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+745,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1218,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+11,vl),vl);
      __riscv_vse8_v_u8m1(d+5984+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+524,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+478,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1912,vl),vl);
      __riscv_vse8_v_u8m1(d+6160+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+167,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1094,vl),vl);
      __riscv_vse8_v_u8m1(d+6512+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+371,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+464,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1767,vl),vl);
      __riscv_vse8_v_u8m1(d+6688+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+809,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+109,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2470,vl),vl);
      __riscv_vse8_v_u8m1(d+6864+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+156,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1138,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+864,vl),vl);
      __riscv_vse8_v_u8m1(d+7040+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+360,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+484,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1766,vl),vl);
      __riscv_vse8_v_u8m1(d+7216+pos,a0,vl); }
    pos+=(int)vl;
  }
}
