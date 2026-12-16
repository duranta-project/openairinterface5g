#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=144, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1481 expanded (8.56x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc144_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[1152] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+128<=144; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+2,128);
      a1=__riscv_vle8_v_u8m4(cb+18,128);
      a2=__riscv_vle8_v_u8m4(cb+94,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+313,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+393,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+407,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+628,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+696,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+898,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+955,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+957,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1173,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1255,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1261,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1443,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1505,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1800,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1811,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1842,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2064,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2113,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2372,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2414,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2431,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2641,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2670,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2718,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+0+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+46,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+329,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1829,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2112,128),128);
      __riscv_vse8_v_u8m4(d+1440+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+17,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1834,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2158,128),128);
      __riscv_vse8_v_u8m4(d+2592+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+342,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+708,128),128);
      __riscv_vse8_v_u8m4(d+3168+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+68,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+979,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1496,128),128);
      __riscv_vse8_v_u8m4(d+3312+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+318,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+618,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2693,128),128);
      __riscv_vse8_v_u8m4(d+3456+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+128,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1503,128),128);
      __riscv_vse8_v_u8m4(d+3600+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+13,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1738,128),128);
      __riscv_vse8_v_u8m4(d+3888+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+394,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+653,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1483,128),128);
      __riscv_vse8_v_u8m4(d+4032+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+133,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1177,128),128);
      __riscv_vse8_v_u8m4(d+4176+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+663,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1496,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2120,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2662,128),128);
      __riscv_vse8_v_u8m4(d+4320+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+121,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+705,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2042,128),128);
      __riscv_vse8_v_u8m4(d+5184+pos,a0,128); }
  }
  for (; pos<144; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(144-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+2,vl);
      a1=__riscv_vle8_v_u8m1(cb+18,vl);
      a2=__riscv_vle8_v_u8m1(cb+94,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+313,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+393,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+407,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+628,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+696,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+898,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+955,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+957,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1173,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1255,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1261,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1443,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1505,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1800,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1811,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1842,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2064,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2113,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2372,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2414,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2431,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2641,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2670,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2718,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+46,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+329,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1829,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2112,vl),vl);
      __riscv_vse8_v_u8m1(d+1440+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+17,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1834,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2158,vl),vl);
      __riscv_vse8_v_u8m1(d+2592+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+342,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+708,vl),vl);
      __riscv_vse8_v_u8m1(d+3168+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+68,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+979,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1496,vl),vl);
      __riscv_vse8_v_u8m1(d+3312+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+318,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+618,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2693,vl),vl);
      __riscv_vse8_v_u8m1(d+3456+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+128,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1503,vl),vl);
      __riscv_vse8_v_u8m1(d+3600+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+13,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1738,vl),vl);
      __riscv_vse8_v_u8m1(d+3888+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+394,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+653,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1483,vl),vl);
      __riscv_vse8_v_u8m1(d+4032+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+133,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1177,vl),vl);
      __riscv_vse8_v_u8m1(d+4176+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+663,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1496,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2120,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2662,vl),vl);
      __riscv_vse8_v_u8m1(d+4320+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+121,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+705,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2042,vl),vl);
      __riscv_vse8_v_u8m1(d+5184+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,144); memcpy(kd+144,d,144);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+128<=144; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+0,128);
      a1=__riscv_vle8_v_u8m4(cb+3,128);
      a2=__riscv_vle8_v_u8m4(cb+314,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+629,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+899,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1843,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2719,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+144+pos,a0,128); }
  }
  for (; pos<144; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(144-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+0,vl);
      a1=__riscv_vle8_v_u8m1(cb+3,vl);
      a2=__riscv_vle8_v_u8m1(cb+314,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+629,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+899,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1843,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2719,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+144+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+288,d+144,144); memcpy(kd+288+144,d+144,144);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+128<=144; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+288,128);
      a1=__riscv_vle8_v_u8m4(cb+19,128);
      a2=__riscv_vle8_v_u8m4(cb+958,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1256,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1506,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1812,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2114,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2373,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2642,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+288+pos,a0,128); }
  }
  for (; pos<144; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(144-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+288,vl);
      a1=__riscv_vle8_v_u8m1(cb+19,vl);
      a2=__riscv_vle8_v_u8m1(cb+958,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1256,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1506,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1812,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2114,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2373,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2642,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+288+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+576,d+288,144); memcpy(kd+576+144,d+288,144);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+128<=144; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+576,128);
      a1=__riscv_vle8_v_u8m4(kb+1,128);
      a2=__riscv_vle8_v_u8m4(cb+95,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+394,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+956,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1262,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2415,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+432+pos,a0,128); }
  }
  for (; pos<144; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(144-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+576,vl);
      a1=__riscv_vle8_v_u8m1(kb+1,vl);
      a2=__riscv_vle8_v_u8m1(cb+95,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+394,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+956,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1262,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2415,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+432+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+864,d+432,144); memcpy(kd+864+144,d+432,144);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+128<=144; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+339,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+42,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+312,128),128);
      __riscv_vse8_v_u8m4(d+576+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+359,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+40,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+428,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1524,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2153,128),128);
      __riscv_vse8_v_u8m4(d+720+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+427,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+109,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1527,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2123,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2725,128),128);
      __riscv_vse8_v_u8m4(d+864+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+396,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+929,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+385,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1575,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2051,128),128);
      __riscv_vse8_v_u8m4(d+1008+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+664,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+70,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+357,128),128);
      __riscv_vse8_v_u8m4(d+1152+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+24,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+337,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+385,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2344,128),128);
      __riscv_vse8_v_u8m4(d+1296+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+928,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+28,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2046,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2708,128),128);
      __riscv_vse8_v_u8m4(d+1584+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+419,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+321,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+986,128),128);
      __riscv_vse8_v_u8m4(d+1728+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+911,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+76,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+325,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2366,128),128);
      __riscv_vse8_v_u8m4(d+1872+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+418,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+961,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+431,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1779,128),128);
      __riscv_vse8_v_u8m4(d+2016+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+96,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+416,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+139,128),128);
      __riscv_vse8_v_u8m4(d+2160+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+316,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+584,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+336,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2601,128),128);
      __riscv_vse8_v_u8m4(d+2304+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+353,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+618,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+408,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1483,128),128);
      __riscv_vse8_v_u8m4(d+2448+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+41,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+79,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+316,128),128);
      __riscv_vse8_v_u8m4(d+2736+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+366,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+290,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1255,128),128);
      __riscv_vse8_v_u8m4(d+2880+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+945,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+91,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2379,128),128);
      __riscv_vse8_v_u8m4(d+3024+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+676,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+997,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+718,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2044,128),128);
      __riscv_vse8_v_u8m4(d+3744+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1003,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+368,128),128);
      __riscv_vse8_v_u8m4(d+4464+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+647,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+32,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1529,128),128);
      __riscv_vse8_v_u8m4(d+4608+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+2,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+711,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2022,128),128);
      __riscv_vse8_v_u8m4(d+4752+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+601,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+978,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+37,128),128);
      __riscv_vse8_v_u8m4(d+4896+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+381,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+348,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1577,128),128);
      __riscv_vse8_v_u8m4(d+5040+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+97,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+920,128),128);
      __riscv_vse8_v_u8m4(d+5328+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+289,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+289,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1510,128),128);
      __riscv_vse8_v_u8m4(d+5472+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+718,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+119,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2048,128),128);
      __riscv_vse8_v_u8m4(d+5616+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+73,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+966,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+582,128),128);
      __riscv_vse8_v_u8m4(d+5760+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+307,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+336,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1487,128),128);
      __riscv_vse8_v_u8m4(d+5904+pos,a0,128); }
  }
  for (; pos<144; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(144-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+339,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+42,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+312,vl),vl);
      __riscv_vse8_v_u8m1(d+576+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+359,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+40,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+428,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1524,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2153,vl),vl);
      __riscv_vse8_v_u8m1(d+720+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+427,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+109,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1527,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2123,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2725,vl),vl);
      __riscv_vse8_v_u8m1(d+864+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+396,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+929,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+385,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1575,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2051,vl),vl);
      __riscv_vse8_v_u8m1(d+1008+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+664,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+70,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+357,vl),vl);
      __riscv_vse8_v_u8m1(d+1152+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+24,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+337,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+385,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2344,vl),vl);
      __riscv_vse8_v_u8m1(d+1296+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+928,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+28,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2046,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2708,vl),vl);
      __riscv_vse8_v_u8m1(d+1584+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+419,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+321,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+986,vl),vl);
      __riscv_vse8_v_u8m1(d+1728+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+911,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+76,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+325,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2366,vl),vl);
      __riscv_vse8_v_u8m1(d+1872+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+418,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+961,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+431,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1779,vl),vl);
      __riscv_vse8_v_u8m1(d+2016+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+96,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+416,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+139,vl),vl);
      __riscv_vse8_v_u8m1(d+2160+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+316,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+584,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+336,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2601,vl),vl);
      __riscv_vse8_v_u8m1(d+2304+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+353,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+618,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+408,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1483,vl),vl);
      __riscv_vse8_v_u8m1(d+2448+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+41,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+79,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+316,vl),vl);
      __riscv_vse8_v_u8m1(d+2736+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+366,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+290,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1255,vl),vl);
      __riscv_vse8_v_u8m1(d+2880+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+945,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+91,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2379,vl),vl);
      __riscv_vse8_v_u8m1(d+3024+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+676,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+997,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+718,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2044,vl),vl);
      __riscv_vse8_v_u8m1(d+3744+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1003,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+368,vl),vl);
      __riscv_vse8_v_u8m1(d+4464+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+647,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+32,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1529,vl),vl);
      __riscv_vse8_v_u8m1(d+4608+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+711,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2022,vl),vl);
      __riscv_vse8_v_u8m1(d+4752+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+601,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+978,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+37,vl),vl);
      __riscv_vse8_v_u8m1(d+4896+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+381,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+348,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1577,vl),vl);
      __riscv_vse8_v_u8m1(d+5040+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+97,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+920,vl),vl);
      __riscv_vse8_v_u8m1(d+5328+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+289,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+289,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1510,vl),vl);
      __riscv_vse8_v_u8m1(d+5472+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+718,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+119,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2048,vl),vl);
      __riscv_vse8_v_u8m1(d+5616+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+73,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+966,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+582,vl),vl);
      __riscv_vse8_v_u8m1(d+5760+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+307,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+336,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1487,vl),vl);
      __riscv_vse8_v_u8m1(d+5904+pos,a0,vl); }
    pos+=(int)vl;
  }
}
