#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=96, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1461 expanded (8.45x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc96_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[768] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+64<=96; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+24,64);
      a1=__riscv_vle8_v_u8m2(cb+26,64);
      a2=__riscv_vle8_v_u8m2(cb+77,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+209,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+231,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+192,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+453,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+462,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+596,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+611,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+641,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+781,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+784,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+815,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1031,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1051,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1178,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1182,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1222,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1365,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1434,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1553,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1563,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1624,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1730,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1803,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1817,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+59,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+200,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1174,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1396,64),64);
      __riscv_vse8_v_u8m2(d+960+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+90,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1158,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1390,64),64);
      __riscv_vse8_v_u8m2(d+1728+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+212,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+436,64),64);
      __riscv_vse8_v_u8m2(d+2112+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+10,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+662,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1055,64),64);
      __riscv_vse8_v_u8m2(d+2208+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+278,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+441,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1792,64),64);
      __riscv_vse8_v_u8m2(d+2304+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+45,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+981,64),64);
      __riscv_vse8_v_u8m2(d+2400+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+7,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1202,64),64);
      __riscv_vse8_v_u8m2(d+2592+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+262,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+399,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1032,64),64);
      __riscv_vse8_v_u8m2(d+2688+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+14,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+785,64),64);
      __riscv_vse8_v_u8m2(d+2784+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+408,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1018,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1396,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1784,64),64);
      __riscv_vse8_v_u8m2(d+2880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+25,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+439,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1418,64),64);
      __riscv_vse8_v_u8m2(d+3456+pos,a0,64); }
  }
  for (; pos<96; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(96-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+24,vl);
      a1=__riscv_vle8_v_u8m1(cb+26,vl);
      a2=__riscv_vle8_v_u8m1(cb+77,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+209,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+231,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+192,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+453,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+462,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+596,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+611,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+641,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+781,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+784,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+815,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1031,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1051,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1178,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1182,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1222,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1365,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1434,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1553,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1563,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1624,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1730,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1803,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1817,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+59,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+200,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1174,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1396,vl),vl);
      __riscv_vse8_v_u8m1(d+960+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+90,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1158,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1390,vl),vl);
      __riscv_vse8_v_u8m1(d+1728+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+212,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+436,vl),vl);
      __riscv_vse8_v_u8m1(d+2112+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+10,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+662,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1055,vl),vl);
      __riscv_vse8_v_u8m1(d+2208+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+278,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+441,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1792,vl),vl);
      __riscv_vse8_v_u8m1(d+2304+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+45,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+981,vl),vl);
      __riscv_vse8_v_u8m1(d+2400+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+7,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1202,vl),vl);
      __riscv_vse8_v_u8m1(d+2592+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+262,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+399,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1032,vl),vl);
      __riscv_vse8_v_u8m1(d+2688+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+14,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+785,vl),vl);
      __riscv_vse8_v_u8m1(d+2784+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+408,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1018,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1396,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1784,vl),vl);
      __riscv_vse8_v_u8m1(d+2880+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+25,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+439,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1418,vl),vl);
      __riscv_vse8_v_u8m1(d+3456+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,96); memcpy(kd+96,d,96);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+64<=96; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+0,64);
      a1=__riscv_vle8_v_u8m2(cb+78,64);
      a2=__riscv_vle8_v_u8m2(cb+193,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+454,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+642,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1223,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1804,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+96+pos,a0,64); }
  }
  for (; pos<96; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(96-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+0,vl);
      a1=__riscv_vle8_v_u8m1(cb+78,vl);
      a2=__riscv_vle8_v_u8m1(cb+193,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+454,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+642,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1223,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1804,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+96+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+192,d+96,96); memcpy(kd+192+96,d+96,96);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+64<=96; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+192,64);
      a1=__riscv_vle8_v_u8m2(cb+27,64);
      a2=__riscv_vle8_v_u8m2(cb+612,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+816,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1052,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1183,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1435,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1625,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1731,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+192+pos,a0,64); }
  }
  for (; pos<96; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(96-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+192,vl);
      a1=__riscv_vle8_v_u8m1(cb+27,vl);
      a2=__riscv_vle8_v_u8m1(cb+612,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+816,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1052,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1183,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1435,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1625,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1731,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+192+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+384,d+192,96); memcpy(kd+384+96,d+192,96);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+64<=96; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+384,64);
      a1=__riscv_vle8_v_u8m2(kb+1,64);
      a2=__riscv_vle8_v_u8m2(cb+25,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+210,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+597,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+782,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1554,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+288+pos,a0,64); }
  }
  for (; pos<96; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(96-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+384,vl);
      a1=__riscv_vle8_v_u8m1(kb+1,vl);
      a2=__riscv_vle8_v_u8m1(cb+25,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+210,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+597,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+782,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1554,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+288+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+576,d+288,96); memcpy(kd+576+96,d+288,96);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+64<=96; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+221,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+72,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+266,64),64);
      __riscv_vse8_v_u8m2(d+384+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+240,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+10,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+236,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+985,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1424,64),64);
      __riscv_vse8_v_u8m2(d+480+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+280,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+33,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1052,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1348,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1777,64),64);
      __riscv_vse8_v_u8m2(d+576+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+198,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+623,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+272,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1050,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1360,64),64);
      __riscv_vse8_v_u8m2(d+672+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+440,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+22,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+262,64),64);
      __riscv_vse8_v_u8m2(d+768+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+89,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+274,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+220,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1572,64),64);
      __riscv_vse8_v_u8m2(d+864+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+634,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+32,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1436,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1806,64),64);
      __riscv_vse8_v_u8m2(d+1056+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+203,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+231,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+669,64),64);
      __riscv_vse8_v_u8m2(d+1152+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+646,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+49,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+221,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1571,64),64);
      __riscv_vse8_v_u8m2(d+1248+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+213,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+643,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+211,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1174,64),64);
      __riscv_vse8_v_u8m2(d+1344+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+63,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+273,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+68,64),64);
      __riscv_vse8_v_u8m2(d+1440+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+231,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+448,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+279,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1809,64),64);
      __riscv_vse8_v_u8m2(d+1536+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+201,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+390,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+254,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+983,64),64);
      __riscv_vse8_v_u8m2(d+1632+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+60,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+58,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+234,64),64);
      __riscv_vse8_v_u8m2(d+1824+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+249,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+268,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+829,64),64);
      __riscv_vse8_v_u8m2(d+1920+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+643,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+61,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1615,64),64);
      __riscv_vse8_v_u8m2(d+2016+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+439,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+661,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+451,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1385,64),64);
      __riscv_vse8_v_u8m2(d+2496+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+650,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+195,64),64);
      __riscv_vse8_v_u8m2(d+2976+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+401,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+84,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+968,64),64);
      __riscv_vse8_v_u8m2(d+3072+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+28,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+453,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1427,64),64);
      __riscv_vse8_v_u8m2(d+3168+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+465,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+588,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+77,64),64);
      __riscv_vse8_v_u8m2(d+3264+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+210,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+269,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1048,64),64);
      __riscv_vse8_v_u8m2(d+3360+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+37,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+607,64),64);
      __riscv_vse8_v_u8m2(d+3552+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+286,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+276,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1015,64),64);
      __riscv_vse8_v_u8m2(d+3648+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+441,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+93,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1380,64),64);
      __riscv_vse8_v_u8m2(d+3744+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+11,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+643,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+391,64),64);
      __riscv_vse8_v_u8m2(d+3840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+252,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+243,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+967,64),64);
      __riscv_vse8_v_u8m2(d+3936+pos,a0,64); }
  }
  for (; pos<96; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(96-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+221,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+72,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+266,vl),vl);
      __riscv_vse8_v_u8m1(d+384+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+240,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+10,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+236,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+985,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1424,vl),vl);
      __riscv_vse8_v_u8m1(d+480+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+280,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+33,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1052,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1348,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1777,vl),vl);
      __riscv_vse8_v_u8m1(d+576+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+198,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+623,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+272,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1050,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1360,vl),vl);
      __riscv_vse8_v_u8m1(d+672+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+440,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+22,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+262,vl),vl);
      __riscv_vse8_v_u8m1(d+768+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+89,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+274,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+220,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1572,vl),vl);
      __riscv_vse8_v_u8m1(d+864+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+634,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+32,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1436,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1806,vl),vl);
      __riscv_vse8_v_u8m1(d+1056+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+203,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+231,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+669,vl),vl);
      __riscv_vse8_v_u8m1(d+1152+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+646,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+49,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+221,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1571,vl),vl);
      __riscv_vse8_v_u8m1(d+1248+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+213,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+643,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+211,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1174,vl),vl);
      __riscv_vse8_v_u8m1(d+1344+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+63,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+273,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+68,vl),vl);
      __riscv_vse8_v_u8m1(d+1440+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+231,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+448,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+279,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1809,vl),vl);
      __riscv_vse8_v_u8m1(d+1536+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+201,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+390,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+254,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+983,vl),vl);
      __riscv_vse8_v_u8m1(d+1632+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+60,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+58,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+234,vl),vl);
      __riscv_vse8_v_u8m1(d+1824+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+249,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+268,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+829,vl),vl);
      __riscv_vse8_v_u8m1(d+1920+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+643,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+61,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1615,vl),vl);
      __riscv_vse8_v_u8m1(d+2016+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+439,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+661,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+451,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1385,vl),vl);
      __riscv_vse8_v_u8m1(d+2496+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+650,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+195,vl),vl);
      __riscv_vse8_v_u8m1(d+2976+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+401,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+84,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+968,vl),vl);
      __riscv_vse8_v_u8m1(d+3072+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+28,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+453,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1427,vl),vl);
      __riscv_vse8_v_u8m1(d+3168+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+465,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+588,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+77,vl),vl);
      __riscv_vse8_v_u8m1(d+3264+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+210,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+269,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1048,vl),vl);
      __riscv_vse8_v_u8m1(d+3360+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+37,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+607,vl),vl);
      __riscv_vse8_v_u8m1(d+3552+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+286,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+276,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1015,vl),vl);
      __riscv_vse8_v_u8m1(d+3648+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+441,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+93,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1380,vl),vl);
      __riscv_vse8_v_u8m1(d+3744+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+11,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+643,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+391,vl),vl);
      __riscv_vse8_v_u8m1(d+3840+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+252,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+243,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+967,vl),vl);
      __riscv_vse8_v_u8m1(d+3936+pos,a0,vl); }
    pos+=(int)vl;
  }
}
