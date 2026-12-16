#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=288, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1481 expanded (8.56x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc288_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[2304] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+256<=288; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(cb+2,256);
      a1=__riscv_vle8_v_u8m8(cb+18,256);
      a2=__riscv_vle8_v_u8m8(cb+94,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+601,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+681,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+695,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1204,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1272,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+1762,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1819,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1821,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2325,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2407,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2413,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2883,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2945,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3528,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3539,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3570,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4080,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4129,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4676,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4718,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4735,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5233,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5262,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5310,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+0+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+46,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+617,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3557,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4128,256),256);
      __riscv_vse8_v_u8m8(d+2880+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+17,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3562,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4174,256),256);
      __riscv_vse8_v_u8m8(d+5184+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+630,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1284,256),256);
      __riscv_vse8_v_u8m8(d+6336+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+68,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1843,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2936,256),256);
      __riscv_vse8_v_u8m8(d+6624+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+606,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1194,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5285,256),256);
      __riscv_vse8_v_u8m8(d+6912+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+128,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2943,256),256);
      __riscv_vse8_v_u8m8(d+7200+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+13,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3466,256),256);
      __riscv_vse8_v_u8m8(d+7776+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+682,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1229,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2923,256),256);
      __riscv_vse8_v_u8m8(d+8064+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+133,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2329,256),256);
      __riscv_vse8_v_u8m8(d+8352+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+1239,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2936,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4136,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5254,256),256);
      __riscv_vse8_v_u8m8(d+8640+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+121,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1281,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4058,256),256);
      __riscv_vse8_v_u8m8(d+10368+pos,a0,256); }
  }
  for (; pos<288; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(288-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+2,vl);
      a1=__riscv_vle8_v_u8m1(cb+18,vl);
      a2=__riscv_vle8_v_u8m1(cb+94,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+601,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+681,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+695,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1204,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1272,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+1762,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1819,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1821,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2325,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2407,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2413,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2883,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2945,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+3528,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3539,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3570,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+4080,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+4129,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4676,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+4718,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+4735,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5233,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+5262,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+5310,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+46,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+617,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3557,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4128,vl),vl);
      __riscv_vse8_v_u8m1(d+2880+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+17,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3562,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4174,vl),vl);
      __riscv_vse8_v_u8m1(d+5184+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+630,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1284,vl),vl);
      __riscv_vse8_v_u8m1(d+6336+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+68,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1843,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2936,vl),vl);
      __riscv_vse8_v_u8m1(d+6624+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+606,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1194,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5285,vl),vl);
      __riscv_vse8_v_u8m1(d+6912+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+128,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2943,vl),vl);
      __riscv_vse8_v_u8m1(d+7200+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+13,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3466,vl),vl);
      __riscv_vse8_v_u8m1(d+7776+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+682,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1229,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2923,vl),vl);
      __riscv_vse8_v_u8m1(d+8064+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+133,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2329,vl),vl);
      __riscv_vse8_v_u8m1(d+8352+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+1239,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2936,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4136,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5254,vl),vl);
      __riscv_vse8_v_u8m1(d+8640+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+121,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1281,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4058,vl),vl);
      __riscv_vse8_v_u8m1(d+10368+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,288); memcpy(kd+288,d,288);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+256<=288; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a1=__riscv_vle8_v_u8m8(cb+3,256);
      a2=__riscv_vle8_v_u8m8(cb+602,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1205,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1763,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3571,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5311,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+288+pos,a0,256); }
  }
  for (; pos<288; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(288-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+0,vl);
      a1=__riscv_vle8_v_u8m1(cb+3,vl);
      a2=__riscv_vle8_v_u8m1(cb+602,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1205,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1763,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3571,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5311,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+288+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+576,d+288,288); memcpy(kd+576+288,d+288,288);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+256<=288; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+576,256);
      a1=__riscv_vle8_v_u8m8(cb+19,256);
      a2=__riscv_vle8_v_u8m8(cb+1822,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2408,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2946,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3540,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4130,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4677,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5234,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+576+pos,a0,256); }
  }
  for (; pos<288; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(288-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+576,vl);
      a1=__riscv_vle8_v_u8m1(cb+19,vl);
      a2=__riscv_vle8_v_u8m1(cb+1822,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2408,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2946,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3540,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4130,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+4677,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+5234,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+576+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+1152,d+576,288); memcpy(kd+1152+288,d+576,288);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+256<=288; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+1152,256);
      a1=__riscv_vle8_v_u8m8(kb+1,256);
      a2=__riscv_vle8_v_u8m8(cb+95,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+682,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1820,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2414,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4719,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+864+pos,a0,256); }
  }
  for (; pos<288; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(288-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+1152,vl);
      a1=__riscv_vle8_v_u8m1(kb+1,vl);
      a2=__riscv_vle8_v_u8m1(cb+95,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+682,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1820,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2414,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4719,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+864+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+1728,d+864,288); memcpy(kd+1728+288,d+864,288);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+256<=288; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+627,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+42,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+600,256),256);
      __riscv_vse8_v_u8m8(d+1152+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+647,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+40,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+716,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2964,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4169,256),256);
      __riscv_vse8_v_u8m8(d+1440+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+715,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+109,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2967,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4139,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5317,256),256);
      __riscv_vse8_v_u8m8(d+1728+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+684,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1793,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+673,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3015,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4067,256),256);
      __riscv_vse8_v_u8m8(d+2016+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1240,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+70,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+645,256),256);
      __riscv_vse8_v_u8m8(d+2304+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+24,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+625,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+673,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4648,256),256);
      __riscv_vse8_v_u8m8(d+2592+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1792,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+28,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4062,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5300,256),256);
      __riscv_vse8_v_u8m8(d+3168+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+707,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+609,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1850,256),256);
      __riscv_vse8_v_u8m8(d+3456+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1775,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+76,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+613,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4670,256),256);
      __riscv_vse8_v_u8m8(d+3744+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+706,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1825,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+719,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3507,256),256);
      __riscv_vse8_v_u8m8(d+4032+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+96,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+704,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+139,256),256);
      __riscv_vse8_v_u8m8(d+4320+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+604,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1160,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+624,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5193,256),256);
      __riscv_vse8_v_u8m8(d+4608+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+641,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1194,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+696,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2923,256),256);
      __riscv_vse8_v_u8m8(d+4896+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+41,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+79,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+604,256),256);
      __riscv_vse8_v_u8m8(d+5472+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+654,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+578,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2407,256),256);
      __riscv_vse8_v_u8m8(d+5760+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1809,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+91,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4683,256),256);
      __riscv_vse8_v_u8m8(d+6048+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1252,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1861,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1294,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4060,256),256);
      __riscv_vse8_v_u8m8(d+7488+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1867,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+656,256),256);
      __riscv_vse8_v_u8m8(d+8928+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1223,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+32,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2969,256),256);
      __riscv_vse8_v_u8m8(d+9216+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1287,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4038,256),256);
      __riscv_vse8_v_u8m8(d+9504+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1177,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1842,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+37,256),256);
      __riscv_vse8_v_u8m8(d+9792+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+669,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+636,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3017,256),256);
      __riscv_vse8_v_u8m8(d+10080+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+97,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1784,256),256);
      __riscv_vse8_v_u8m8(d+10656+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+577,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+577,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2950,256),256);
      __riscv_vse8_v_u8m8(d+10944+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1294,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+119,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4064,256),256);
      __riscv_vse8_v_u8m8(d+11232+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+73,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1830,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1158,256),256);
      __riscv_vse8_v_u8m8(d+11520+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+595,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+624,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2927,256),256);
      __riscv_vse8_v_u8m8(d+11808+pos,a0,256); }
  }
  for (; pos<288; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(288-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+627,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+42,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+600,vl),vl);
      __riscv_vse8_v_u8m1(d+1152+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+647,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+40,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+716,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2964,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4169,vl),vl);
      __riscv_vse8_v_u8m1(d+1440+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+715,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+109,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2967,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4139,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5317,vl),vl);
      __riscv_vse8_v_u8m1(d+1728+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+684,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1793,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+673,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3015,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4067,vl),vl);
      __riscv_vse8_v_u8m1(d+2016+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1240,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+70,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+645,vl),vl);
      __riscv_vse8_v_u8m1(d+2304+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+24,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+625,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+673,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4648,vl),vl);
      __riscv_vse8_v_u8m1(d+2592+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1792,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+28,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4062,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5300,vl),vl);
      __riscv_vse8_v_u8m1(d+3168+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+707,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+609,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1850,vl),vl);
      __riscv_vse8_v_u8m1(d+3456+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1775,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+76,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+613,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4670,vl),vl);
      __riscv_vse8_v_u8m1(d+3744+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+706,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1825,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+719,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3507,vl),vl);
      __riscv_vse8_v_u8m1(d+4032+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+96,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+704,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+139,vl),vl);
      __riscv_vse8_v_u8m1(d+4320+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+604,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1160,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+624,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5193,vl),vl);
      __riscv_vse8_v_u8m1(d+4608+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+641,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1194,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+696,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2923,vl),vl);
      __riscv_vse8_v_u8m1(d+4896+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+41,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+79,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+604,vl),vl);
      __riscv_vse8_v_u8m1(d+5472+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+654,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+578,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2407,vl),vl);
      __riscv_vse8_v_u8m1(d+5760+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1809,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+91,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4683,vl),vl);
      __riscv_vse8_v_u8m1(d+6048+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1252,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1861,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1294,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4060,vl),vl);
      __riscv_vse8_v_u8m1(d+7488+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1867,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+656,vl),vl);
      __riscv_vse8_v_u8m1(d+8928+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1223,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+32,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2969,vl),vl);
      __riscv_vse8_v_u8m1(d+9216+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1287,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4038,vl),vl);
      __riscv_vse8_v_u8m1(d+9504+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1177,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1842,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+37,vl),vl);
      __riscv_vse8_v_u8m1(d+9792+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+669,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+636,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3017,vl),vl);
      __riscv_vse8_v_u8m1(d+10080+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+97,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1784,vl),vl);
      __riscv_vse8_v_u8m1(d+10656+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+577,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+577,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2950,vl),vl);
      __riscv_vse8_v_u8m1(d+10944+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1294,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+119,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4064,vl),vl);
      __riscv_vse8_v_u8m1(d+11232+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+73,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1830,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1158,vl),vl);
      __riscv_vse8_v_u8m1(d+11520+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+595,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+624,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2927,vl),vl);
      __riscv_vse8_v_u8m1(d+11808+pos,a0,vl); }
    pos+=(int)vl;
  }
}
