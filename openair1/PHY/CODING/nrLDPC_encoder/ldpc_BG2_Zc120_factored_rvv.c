#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=120, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1471 expanded (8.50x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc120_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[960] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+64<=120; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+22,64);
      a1=__riscv_vle8_v_u8m2(cb+25,64);
      a2=__riscv_vle8_v_u8m2(cb+74,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+251,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+271,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+359,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+531,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+551,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+723,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+741,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+774,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1013,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1023,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1055,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1227,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1310,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1463,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1479,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1536,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1703,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1759,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1929,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1955,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1963,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2207,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2235,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2272,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+38,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+337,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1528,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1792,64),64);
      __riscv_vse8_v_u8m2(d+1200+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+8,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1531,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1770,64),64);
      __riscv_vse8_v_u8m2(d+2160+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+315,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+524,64),64);
      __riscv_vse8_v_u8m2(d+2640+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+5,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+814,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1311,64),64);
      __riscv_vse8_v_u8m2(d+2760+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+321,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+499,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2170,64),64);
      __riscv_vse8_v_u8m2(d+2880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+66,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1295,64),64);
      __riscv_vse8_v_u8m2(d+3000+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+64,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1501,64),64);
      __riscv_vse8_v_u8m2(d+3240+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+247,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+504,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1216,64),64);
      __riscv_vse8_v_u8m2(d+3360+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+25,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1017,64),64);
      __riscv_vse8_v_u8m2(d+3480+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+517,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1219,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1781,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2177,64),64);
      __riscv_vse8_v_u8m2(d+3600+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+58,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+592,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1786,64),64);
      __riscv_vse8_v_u8m2(d+4320+pos,a0,64); }
  }
  for (; pos<120; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(120-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+22,vl);
      a1=__riscv_vle8_v_u8m1(cb+25,vl);
      a2=__riscv_vle8_v_u8m1(cb+74,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+251,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+271,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+359,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+531,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+551,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+723,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+741,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+774,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1013,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1023,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1055,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1227,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1310,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1463,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1479,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1536,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1703,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1759,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1929,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1955,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1963,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2207,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2235,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2272,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+38,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+337,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1528,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1792,vl),vl);
      __riscv_vse8_v_u8m1(d+1200+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+8,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1531,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1770,vl),vl);
      __riscv_vse8_v_u8m1(d+2160+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+315,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+524,vl),vl);
      __riscv_vse8_v_u8m1(d+2640+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+5,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+814,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1311,vl),vl);
      __riscv_vse8_v_u8m1(d+2760+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+321,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+499,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2170,vl),vl);
      __riscv_vse8_v_u8m1(d+2880+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+66,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1295,vl),vl);
      __riscv_vse8_v_u8m1(d+3000+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+64,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1501,vl),vl);
      __riscv_vse8_v_u8m1(d+3240+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+247,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+504,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1216,vl),vl);
      __riscv_vse8_v_u8m1(d+3360+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+25,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1017,vl),vl);
      __riscv_vse8_v_u8m1(d+3480+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+517,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1219,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1781,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2177,vl),vl);
      __riscv_vse8_v_u8m1(d+3600+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+58,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+592,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1786,vl),vl);
      __riscv_vse8_v_u8m1(d+4320+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,120); memcpy(kd+120,d,120);

  // pass 2: kernel row P1 = rot(P0,1) + 6 systematic
  pos=0;
  for (; pos+64<=120; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1,64);
      a1=__riscv_vle8_v_u8m2(cb+25,64);
      a2=__riscv_vle8_v_u8m2(cb+251,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+551,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+741,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1463,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2272,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+120+pos,a0,64); }
  }
  for (; pos<120; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(120-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+1,vl);
      a1=__riscv_vle8_v_u8m1(cb+25,vl);
      a2=__riscv_vle8_v_u8m1(cb+251,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+551,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+741,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1463,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2272,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+120+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+240,d+120,120); memcpy(kd+240+120,d+120,120);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+64<=120; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+240,64);
      a1=__riscv_vle8_v_u8m2(cb+22,64);
      a2=__riscv_vle8_v_u8m2(cb+774,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1023,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1227,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1536,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1703,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1929,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2207,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+240+pos,a0,64); }
  }
  for (; pos<120; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(120-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+240,vl);
      a1=__riscv_vle8_v_u8m1(cb+22,vl);
      a2=__riscv_vle8_v_u8m1(cb+774,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1023,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1227,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1536,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1703,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1929,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2207,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+240+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+480,d+240,120); memcpy(kd+480+120,d+240,120);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,0) + 5 systematic
  pos=0;
  for (; pos+64<=120; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+480,64);
      a1=__riscv_vle8_v_u8m2(kb+0,64);
      a2=__riscv_vle8_v_u8m2(cb+74,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+271,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+723,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1013,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1955,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+360+pos,a0,64); }
  }
  for (; pos<120; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(120-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+480,vl);
      a1=__riscv_vle8_v_u8m1(kb+0,vl);
      a2=__riscv_vle8_v_u8m1(cb+74,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+271,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+723,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1013,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1955,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+360+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+720,d+360,120); memcpy(kd+720+120,d+360,120);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+64<=120; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+300,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+29,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+260,64),64);
      __riscv_vse8_v_u8m2(d+480+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+327,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+281,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1249,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1768,64),64);
      __riscv_vse8_v_u8m2(d+600+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+296,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+17,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1272,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1732,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2164,64),64);
      __riscv_vse8_v_u8m2(d+720+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+292,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+754,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+326,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1266,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1767,64),64);
      __riscv_vse8_v_u8m2(d+840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+585,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+56,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+289,64),64);
      __riscv_vse8_v_u8m2(d+960+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+308,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+48,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+287,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2038,64),64);
      __riscv_vse8_v_u8m2(d+1080+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+771,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+58,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1774,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2208,64),64);
      __riscv_vse8_v_u8m2(d+1320+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+312,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+244,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+722,64),64);
      __riscv_vse8_v_u8m2(d+1440+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+819,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+48,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+297,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1967,64),64);
      __riscv_vse8_v_u8m2(d+1560+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+324,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+762,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+322,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1552,64),64);
      __riscv_vse8_v_u8m2(d+1680+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+97,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+277,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+38,64),64);
      __riscv_vse8_v_u8m2(d+1800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+295,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+562,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+290,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2183,64),64);
      __riscv_vse8_v_u8m2(d+1920+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+315,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+578,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+316,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1253,64),64);
      __riscv_vse8_v_u8m2(d+2040+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+88,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+39,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+324,64),64);
      __riscv_vse8_v_u8m2(d+2280+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+246,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+357,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1067,64),64);
      __riscv_vse8_v_u8m2(d+2400+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+731,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+118,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1933,64),64);
      __riscv_vse8_v_u8m2(d+2520+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+550,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+806,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+506,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1746,64),64);
      __riscv_vse8_v_u8m2(d+3120+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+766,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+321,64),64);
      __riscv_vse8_v_u8m2(d+3720+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+596,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+59,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1214,64),64);
      __riscv_vse8_v_u8m2(d+3840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+106,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+526,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1682,64),64);
      __riscv_vse8_v_u8m2(d+3960+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+495,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+741,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+64,64),64);
      __riscv_vse8_v_u8m2(d+4080+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+295,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+325,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1305,64),64);
      __riscv_vse8_v_u8m2(d+4200+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+34,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+834,64),64);
      __riscv_vse8_v_u8m2(d+4440+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+345,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+282,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1241,64),64);
      __riscv_vse8_v_u8m2(d+4560+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+549,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+47,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1725,64),64);
      __riscv_vse8_v_u8m2(d+4680+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+67,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+780,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+558,64),64);
      __riscv_vse8_v_u8m2(d+4800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+350,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+293,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1295,64),64);
      __riscv_vse8_v_u8m2(d+4920+pos,a0,64); }
  }
  for (; pos<120; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(120-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+300,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+29,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+260,vl),vl);
      __riscv_vse8_v_u8m1(d+480+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+327,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+281,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1249,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1768,vl),vl);
      __riscv_vse8_v_u8m1(d+600+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+296,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+17,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1272,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1732,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2164,vl),vl);
      __riscv_vse8_v_u8m1(d+720+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+292,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+754,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+326,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1266,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1767,vl),vl);
      __riscv_vse8_v_u8m1(d+840+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+585,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+56,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+289,vl),vl);
      __riscv_vse8_v_u8m1(d+960+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+308,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+48,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+287,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2038,vl),vl);
      __riscv_vse8_v_u8m1(d+1080+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+771,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+58,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1774,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2208,vl),vl);
      __riscv_vse8_v_u8m1(d+1320+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+312,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+244,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+722,vl),vl);
      __riscv_vse8_v_u8m1(d+1440+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+819,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+48,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+297,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1967,vl),vl);
      __riscv_vse8_v_u8m1(d+1560+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+324,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+762,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+322,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1552,vl),vl);
      __riscv_vse8_v_u8m1(d+1680+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+97,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+277,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+38,vl),vl);
      __riscv_vse8_v_u8m1(d+1800+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+295,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+562,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+290,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2183,vl),vl);
      __riscv_vse8_v_u8m1(d+1920+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+315,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+578,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+316,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1253,vl),vl);
      __riscv_vse8_v_u8m1(d+2040+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+88,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+39,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+324,vl),vl);
      __riscv_vse8_v_u8m1(d+2280+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+246,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+357,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1067,vl),vl);
      __riscv_vse8_v_u8m1(d+2400+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+731,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+118,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1933,vl),vl);
      __riscv_vse8_v_u8m1(d+2520+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+550,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+806,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+506,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1746,vl),vl);
      __riscv_vse8_v_u8m1(d+3120+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+766,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+321,vl),vl);
      __riscv_vse8_v_u8m1(d+3720+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+596,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+59,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1214,vl),vl);
      __riscv_vse8_v_u8m1(d+3840+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+106,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+526,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1682,vl),vl);
      __riscv_vse8_v_u8m1(d+3960+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+495,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+741,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+64,vl),vl);
      __riscv_vse8_v_u8m1(d+4080+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+295,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+325,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1305,vl),vl);
      __riscv_vse8_v_u8m1(d+4200+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+34,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+834,vl),vl);
      __riscv_vse8_v_u8m1(d+4440+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+345,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+282,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1241,vl),vl);
      __riscv_vse8_v_u8m1(d+4560+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+549,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+47,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1725,vl),vl);
      __riscv_vse8_v_u8m1(d+4680+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+67,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+780,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+558,vl),vl);
      __riscv_vse8_v_u8m1(d+4800+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+350,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+293,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1295,vl),vl);
      __riscv_vse8_v_u8m1(d+4920+pos,a0,vl); }
    pos+=(int)vl;
  }
}
