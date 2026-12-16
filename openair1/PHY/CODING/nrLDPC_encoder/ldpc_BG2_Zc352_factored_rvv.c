#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=352, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1479 expanded (8.55x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc352_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[2816] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+256<=352; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(cb+16,256);
      a1=__riscv_vle8_v_u8m8(cb+97,256);
      a2=__riscv_vle8_v_u8m8(cb+155,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+756,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+846,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+871,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1421,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1581,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2114,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2176,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2218,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2878,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2897,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2989,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3646,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3520,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4240,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4263,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4278,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4964,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5016,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5648,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5773,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5802,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6440,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+6458,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+6468,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+0+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+111,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+729,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4398,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4951,256),256);
      __riscv_vse8_v_u8m8(d+3520+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+173,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4255,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4950,256),256);
      __riscv_vse8_v_u8m8(d+6336+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+722,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1571,256),256);
      __riscv_vse8_v_u8m8(d+7744+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+110,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2244,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3670,256),256);
      __riscv_vse8_v_u8m8(d+8096+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+817,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1516,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6397,256),256);
      __riscv_vse8_v_u8m8(d+8448+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+72,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3656,256),256);
      __riscv_vse8_v_u8m8(d+8800+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+42,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4328,256),256);
      __riscv_vse8_v_u8m8(d+9504+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+768,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1432,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3669,256),256);
      __riscv_vse8_v_u8m8(d+9856+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+139,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2977,256),256);
      __riscv_vse8_v_u8m8(d+10208+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+1492,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3693,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5021,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6365,256),256);
      __riscv_vse8_v_u8m8(d+10560+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+73,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1562,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5057,256),256);
      __riscv_vse8_v_u8m8(d+12672+pos,a0,256); }
  }
  for (; pos+64<=352; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+16,64);
      a1=__riscv_vle8_v_u8m2(cb+97,64);
      a2=__riscv_vle8_v_u8m2(cb+155,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+756,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+846,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+871,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1421,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1581,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2114,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2176,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2218,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2878,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2897,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2989,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3646,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3520,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4240,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4263,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4278,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4964,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5016,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5648,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5773,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5802,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6440,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+6458,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6468,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+111,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+729,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4398,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4951,64),64);
      __riscv_vse8_v_u8m2(d+3520+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+173,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4255,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4950,64),64);
      __riscv_vse8_v_u8m2(d+6336+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+722,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1571,64),64);
      __riscv_vse8_v_u8m2(d+7744+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+110,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2244,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3670,64),64);
      __riscv_vse8_v_u8m2(d+8096+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+817,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1516,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6397,64),64);
      __riscv_vse8_v_u8m2(d+8448+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+72,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3656,64),64);
      __riscv_vse8_v_u8m2(d+8800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+42,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4328,64),64);
      __riscv_vse8_v_u8m2(d+9504+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+768,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1432,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3669,64),64);
      __riscv_vse8_v_u8m2(d+9856+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+139,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2977,64),64);
      __riscv_vse8_v_u8m2(d+10208+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+1492,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3693,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5021,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6365,64),64);
      __riscv_vse8_v_u8m2(d+10560+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+73,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1562,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5057,64),64);
      __riscv_vse8_v_u8m2(d+12672+pos,a0,64); }
  }
  for (; pos<352; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(352-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(cb+16,vl);
      a1=__riscv_vle8_v_u8m1(cb+97,vl);
      a2=__riscv_vle8_v_u8m1(cb+155,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+756,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+846,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+871,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1421,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+1581,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2114,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2176,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2218,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2878,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2897,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2989,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+3646,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3520,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+4240,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+4263,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4278,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+4964,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+5016,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5648,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+5773,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+5802,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6440,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+6458,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+6468,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+0+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+111,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+729,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4398,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4951,vl),vl);
      __riscv_vse8_v_u8m1(d+3520+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+173,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4255,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4950,vl),vl);
      __riscv_vse8_v_u8m1(d+6336+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+722,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1571,vl),vl);
      __riscv_vse8_v_u8m1(d+7744+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+110,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2244,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3670,vl),vl);
      __riscv_vse8_v_u8m1(d+8096+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+817,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1516,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6397,vl),vl);
      __riscv_vse8_v_u8m1(d+8448+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+72,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3656,vl),vl);
      __riscv_vse8_v_u8m1(d+8800+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+42,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4328,vl),vl);
      __riscv_vse8_v_u8m1(d+9504+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+768,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1432,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3669,vl),vl);
      __riscv_vse8_v_u8m1(d+9856+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+139,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2977,vl),vl);
      __riscv_vse8_v_u8m1(d+10208+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+1492,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3693,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5021,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6365,vl),vl);
      __riscv_vse8_v_u8m1(d+10560+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(cb+73,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1562,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5057,vl),vl);
      __riscv_vse8_v_u8m1(d+12672+pos,a0,vl); }
    pos+=(int)vl;
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,352); memcpy(kd+352,d,352);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+256<=352; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a1=__riscv_vle8_v_u8m8(cb+156,256);
      a2=__riscv_vle8_v_u8m8(cb+847,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1422,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2115,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4264,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6459,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+352+pos,a0,256); }
  }
  for (; pos+64<=352; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+0,64);
      a1=__riscv_vle8_v_u8m2(cb+156,64);
      a2=__riscv_vle8_v_u8m2(cb+847,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1422,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2115,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4264,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6459,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+352+pos,a0,64); }
  }
  for (; pos<352; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(352-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+0,vl);
      a1=__riscv_vle8_v_u8m1(cb+156,vl);
      a2=__riscv_vle8_v_u8m1(cb+847,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1422,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2115,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+4264,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6459,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+352+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+704,d+352,352); memcpy(kd+704+352,d+352,352);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+256<=352; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+704,256);
      a1=__riscv_vle8_v_u8m8(cb+17,256);
      a2=__riscv_vle8_v_u8m8(cb+2177,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2879,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3521,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4279,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4965,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5803,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+6469,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+704+pos,a0,256); }
  }
  for (; pos+64<=352; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+704,64);
      a1=__riscv_vle8_v_u8m2(cb+17,64);
      a2=__riscv_vle8_v_u8m2(cb+2177,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2879,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3521,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4279,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4965,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5803,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6469,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+704+pos,a0,64); }
  }
  for (; pos<352; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(352-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+704,vl);
      a1=__riscv_vle8_v_u8m1(cb+17,vl);
      a2=__riscv_vle8_v_u8m1(cb+2177,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2879,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+3521,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+4279,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4965,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+5803,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+6469,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+704+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+1408,d+704,352); memcpy(kd+1408+352,d+704,352);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+256<=352; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+1408,256);
      a1=__riscv_vle8_v_u8m8(kb+1,256);
      a2=__riscv_vle8_v_u8m8(cb+98,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+872,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2219,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2898,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5774,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+1056+pos,a0,256); }
  }
  for (; pos+64<=352; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1408,64);
      a1=__riscv_vle8_v_u8m2(kb+1,64);
      a2=__riscv_vle8_v_u8m2(cb+98,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+872,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2219,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2898,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5774,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+1056+pos,a0,64); }
  }
  for (; pos<352; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(352-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0; vuint8m1_t a1; vuint8m1_t a2;
      a0=__riscv_vle8_v_u8m1(kb+1408,vl);
      a1=__riscv_vle8_v_u8m1(kb+1,vl);
      a2=__riscv_vle8_v_u8m1(cb+98,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+872,vl),vl);
      a1=__riscv_vxor_vv_u8m1(a1,__riscv_vle8_v_u8m1(cb+2219,vl),vl);
      a2=__riscv_vxor_vv_u8m1(a2,__riscv_vle8_v_u8m1(cb+2898,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5774,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,a1,vl);
      a0=__riscv_vxor_vv_u8m1(a0,a2,vl);
      __riscv_vse8_v_u8m1(d+1056+pos,a0,vl); }
    pos+=(int)vl;
  }
  memcpy(kd+2112,d+1056,352); memcpy(kd+2112+352,d+1056,352);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+256<=352; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+787,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+86,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+771,256),256);
      __riscv_vse8_v_u8m8(d+1408+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+764,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+79,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+788,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3555,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5031,256),256);
      __riscv_vse8_v_u8m8(d+1760+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+733,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+47,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3674,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4938,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6491,256),256);
      __riscv_vse8_v_u8m8(d+2112+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+751,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2167,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+752,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3645,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4952,256),256);
      __riscv_vse8_v_u8m8(d+2464+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1569,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+53,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+735,256),256);
      __riscv_vse8_v_u8m8(d+2816+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+99,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+768,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+808,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5774,256),256);
      __riscv_vse8_v_u8m8(d+3168+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2253,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+91,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5103,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6360,256),256);
      __riscv_vse8_v_u8m8(d+3872+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+708,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+826,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2123,256),256);
      __riscv_vse8_v_u8m8(d+4224+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2239,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+29,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+795,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5659,256),256);
      __riscv_vse8_v_u8m8(d+4576+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+712,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2278,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+715,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4369,256),256);
      __riscv_vse8_v_u8m8(d+4928+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+103,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+744,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+137,256),256);
      __riscv_vse8_v_u8m8(d+5280+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+721,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1573,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+782,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6494,256),256);
      __riscv_vse8_v_u8m8(d+5632+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+766,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1571,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+838,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3543,256),256);
      __riscv_vse8_v_u8m8(d+5984+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+145,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+13,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+839,256),256);
      __riscv_vse8_v_u8m8(d+6688+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+877,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+832,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2868,256),256);
      __riscv_vse8_v_u8m8(d+7040+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2152,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+156,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5798,256),256);
      __riscv_vse8_v_u8m8(d+7392+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1461,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2257,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1444,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4966,256),256);
      __riscv_vse8_v_u8m8(d+9152+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2260,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+821,256),256);
      __riscv_vse8_v_u8m8(d+10912+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1550,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+116,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3593,256),256);
      __riscv_vse8_v_u8m8(d+11264+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+29,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1513,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5065,256),256);
      __riscv_vse8_v_u8m8(d+11616+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1449,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2274,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+11,256),256);
      __riscv_vse8_v_u8m8(d+11968+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+876,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+830,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3672,256),256);
      __riscv_vse8_v_u8m8(d+12320+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+167,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2150,256),256);
      __riscv_vse8_v_u8m8(d+13024+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+723,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+816,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3527,256),256);
      __riscv_vse8_v_u8m8(d+13376+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1513,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+109,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4934,256),256);
      __riscv_vse8_v_u8m8(d+13728+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+156,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2194,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1568,256),256);
      __riscv_vse8_v_u8m8(d+14080+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+712,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+836,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3526,256),256);
      __riscv_vse8_v_u8m8(d+14432+pos,a0,256); }
  }
  for (; pos+64<=352; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+787,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+86,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+771,64),64);
      __riscv_vse8_v_u8m2(d+1408+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+764,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+79,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+788,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3555,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5031,64),64);
      __riscv_vse8_v_u8m2(d+1760+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+733,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+47,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3674,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4938,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6491,64),64);
      __riscv_vse8_v_u8m2(d+2112+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+751,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2167,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+752,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3645,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4952,64),64);
      __riscv_vse8_v_u8m2(d+2464+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1569,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+53,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+735,64),64);
      __riscv_vse8_v_u8m2(d+2816+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+99,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+768,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+808,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5774,64),64);
      __riscv_vse8_v_u8m2(d+3168+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+2253,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+91,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5103,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6360,64),64);
      __riscv_vse8_v_u8m2(d+3872+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+708,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+826,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2123,64),64);
      __riscv_vse8_v_u8m2(d+4224+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+2239,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+29,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+795,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5659,64),64);
      __riscv_vse8_v_u8m2(d+4576+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+712,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2278,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+715,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4369,64),64);
      __riscv_vse8_v_u8m2(d+4928+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+103,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+744,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+137,64),64);
      __riscv_vse8_v_u8m2(d+5280+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+721,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1573,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+782,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+6494,64),64);
      __riscv_vse8_v_u8m2(d+5632+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+766,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1571,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+838,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3543,64),64);
      __riscv_vse8_v_u8m2(d+5984+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+145,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+13,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+839,64),64);
      __riscv_vse8_v_u8m2(d+6688+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+877,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+832,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2868,64),64);
      __riscv_vse8_v_u8m2(d+7040+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+2152,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+156,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5798,64),64);
      __riscv_vse8_v_u8m2(d+7392+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1461,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2257,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1444,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4966,64),64);
      __riscv_vse8_v_u8m2(d+9152+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+2260,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+821,64),64);
      __riscv_vse8_v_u8m2(d+10912+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1550,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+116,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3593,64),64);
      __riscv_vse8_v_u8m2(d+11264+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+29,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1513,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5065,64),64);
      __riscv_vse8_v_u8m2(d+11616+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1449,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2274,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+11,64),64);
      __riscv_vse8_v_u8m2(d+11968+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+876,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+830,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3672,64),64);
      __riscv_vse8_v_u8m2(d+12320+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+167,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2150,64),64);
      __riscv_vse8_v_u8m2(d+13024+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+723,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+816,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3527,64),64);
      __riscv_vse8_v_u8m2(d+13376+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1513,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+109,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4934,64),64);
      __riscv_vse8_v_u8m2(d+13728+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+156,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2194,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1568,64),64);
      __riscv_vse8_v_u8m2(d+14080+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+712,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+836,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3526,64),64);
      __riscv_vse8_v_u8m2(d+14432+pos,a0,64); }
  }
  for (; pos<352; ) {
    size_t vl=__riscv_vsetvl_e8m1((size_t)(352-pos));
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+787,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+86,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+771,vl),vl);
      __riscv_vse8_v_u8m1(d+1408+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+764,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+79,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+788,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3555,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5031,vl),vl);
      __riscv_vse8_v_u8m1(d+1760+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+733,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+47,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3674,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4938,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6491,vl),vl);
      __riscv_vse8_v_u8m1(d+2112+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+751,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2167,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+752,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3645,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4952,vl),vl);
      __riscv_vse8_v_u8m1(d+2464+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1569,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+53,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+735,vl),vl);
      __riscv_vse8_v_u8m1(d+2816+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+99,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+768,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+808,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5774,vl),vl);
      __riscv_vse8_v_u8m1(d+3168+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2253,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+91,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5103,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6360,vl),vl);
      __riscv_vse8_v_u8m1(d+3872+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+708,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+826,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2123,vl),vl);
      __riscv_vse8_v_u8m1(d+4224+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2239,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+29,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+795,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5659,vl),vl);
      __riscv_vse8_v_u8m1(d+4576+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+712,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2278,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+715,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4369,vl),vl);
      __riscv_vse8_v_u8m1(d+4928+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+103,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+744,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+137,vl),vl);
      __riscv_vse8_v_u8m1(d+5280+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+721,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1573,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+782,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+6494,vl),vl);
      __riscv_vse8_v_u8m1(d+5632+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+766,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+1571,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+838,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3543,vl),vl);
      __riscv_vse8_v_u8m1(d+5984+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+145,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+13,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+839,vl),vl);
      __riscv_vse8_v_u8m1(d+6688+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+877,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+832,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+2868,vl),vl);
      __riscv_vse8_v_u8m1(d+7040+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2152,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+156,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5798,vl),vl);
      __riscv_vse8_v_u8m1(d+7392+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1461,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2257,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1444,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4966,vl),vl);
      __riscv_vse8_v_u8m1(d+9152+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+2260,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+821,vl),vl);
      __riscv_vse8_v_u8m1(d+10912+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1550,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+116,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3593,vl),vl);
      __riscv_vse8_v_u8m1(d+11264+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+29,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1513,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+5065,vl),vl);
      __riscv_vse8_v_u8m1(d+11616+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1449,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2274,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+11,vl),vl);
      __riscv_vse8_v_u8m1(d+11968+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+876,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+830,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3672,vl),vl);
      __riscv_vse8_v_u8m1(d+12320+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+167,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2150,vl),vl);
      __riscv_vse8_v_u8m1(d+13024+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+723,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+816,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3527,vl),vl);
      __riscv_vse8_v_u8m1(d+13376+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+1513,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+109,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+4934,vl),vl);
      __riscv_vse8_v_u8m1(d+13728+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+156,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(kb+2194,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+1568,vl),vl);
      __riscv_vse8_v_u8m1(d+14080+pos,a0,vl); }
    { vuint8m1_t a0;
      a0=__riscv_vle8_v_u8m1(kb+712,vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+836,vl),vl);
      a0=__riscv_vxor_vv_u8m1(a0,__riscv_vle8_v_u8m1(cb+3526,vl),vl);
      __riscv_vse8_v_u8m1(d+14432+pos,a0,vl); }
    pos+=(int)vl;
  }
}
