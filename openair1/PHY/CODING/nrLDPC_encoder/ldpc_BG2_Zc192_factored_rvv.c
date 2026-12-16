#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=192, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1469 expanded (8.49x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc192_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[1536] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+24,128);
      a1=__riscv_vle8_v_u8m4(cb+26,128);
      a2=__riscv_vle8_v_u8m4(cb+173,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+480,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+497,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+519,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+933,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+942,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1187,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1217,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1268,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1583,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1645,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1648,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1991,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2011,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2334,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2374,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2426,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2805,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2874,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3099,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3185,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3256,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3458,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3627,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3641,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+0+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+59,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+488,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2326,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2740,128),128);
      __riscv_vse8_v_u8m4(d+1920+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+186,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2310,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2734,128),128);
      __riscv_vse8_v_u8m4(d+3456+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+404,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+820,128),128);
      __riscv_vse8_v_u8m4(d+4224+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+106,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1238,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2015,128),128);
      __riscv_vse8_v_u8m4(d+4416+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+566,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+921,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3520,128),128);
      __riscv_vse8_v_u8m4(d+4608+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+45,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1941,128),128);
      __riscv_vse8_v_u8m4(d+4800+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+103,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2354,128),128);
      __riscv_vse8_v_u8m4(d+5184+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+454,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+879,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2088,128),128);
      __riscv_vse8_v_u8m4(d+5376+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+110,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1553,128),128);
      __riscv_vse8_v_u8m4(d+5568+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+888,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2074,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2740,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3512,128),128);
      __riscv_vse8_v_u8m4(d+5760+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+25,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+919,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2858,128),128);
      __riscv_vse8_v_u8m4(d+6912+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+24,64);
      a1=__riscv_vle8_v_u8m2(cb+26,64);
      a2=__riscv_vle8_v_u8m2(cb+173,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+480,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+497,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+519,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+933,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+942,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1187,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1217,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1268,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1583,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1645,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1648,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1991,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2011,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2334,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2374,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2426,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2805,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2874,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3099,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3185,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3256,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3458,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3627,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3641,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+59,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+488,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2326,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2740,64),64);
      __riscv_vse8_v_u8m2(d+1920+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+186,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2310,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2734,64),64);
      __riscv_vse8_v_u8m2(d+3456+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+404,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+820,64),64);
      __riscv_vse8_v_u8m2(d+4224+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+106,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1238,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2015,64),64);
      __riscv_vse8_v_u8m2(d+4416+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+566,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+921,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3520,64),64);
      __riscv_vse8_v_u8m2(d+4608+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+45,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1941,64),64);
      __riscv_vse8_v_u8m2(d+4800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+103,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2354,64),64);
      __riscv_vse8_v_u8m2(d+5184+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+454,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+879,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2088,64),64);
      __riscv_vse8_v_u8m2(d+5376+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+110,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1553,64),64);
      __riscv_vse8_v_u8m2(d+5568+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+888,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2074,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2740,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3512,64),64);
      __riscv_vse8_v_u8m2(d+5760+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+25,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+919,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2858,64),64);
      __riscv_vse8_v_u8m2(d+6912+pos,a0,64); }
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,192); memcpy(kd+192,d,192);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+0,128);
      a1=__riscv_vle8_v_u8m4(cb+174,128);
      a2=__riscv_vle8_v_u8m4(cb+481,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+934,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1218,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2375,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3628,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+192+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+0,64);
      a1=__riscv_vle8_v_u8m2(cb+174,64);
      a2=__riscv_vle8_v_u8m2(cb+481,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+934,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1218,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2375,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3628,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+192+pos,a0,64); }
  }
  memcpy(kd+384,d+192,192); memcpy(kd+384+192,d+192,192);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+384,128);
      a1=__riscv_vle8_v_u8m4(cb+27,128);
      a2=__riscv_vle8_v_u8m4(cb+1188,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1584,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2012,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2335,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2875,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3257,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3459,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+384+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+384,64);
      a1=__riscv_vle8_v_u8m2(cb+27,64);
      a2=__riscv_vle8_v_u8m2(cb+1188,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1584,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2012,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2335,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2875,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3257,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3459,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+384+pos,a0,64); }
  }
  memcpy(kd+768,d+384,192); memcpy(kd+768+192,d+384,192);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+768,128);
      a1=__riscv_vle8_v_u8m4(kb+1,128);
      a2=__riscv_vle8_v_u8m4(cb+25,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+498,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1269,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+1646,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3186,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+576+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+768,64);
      a1=__riscv_vle8_v_u8m2(kb+1,64);
      a2=__riscv_vle8_v_u8m2(cb+25,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+498,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1269,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+1646,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3186,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+576+pos,a0,64); }
  }
  memcpy(kd+1152,d+576,192); memcpy(kd+1152+192,d+576,192);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+128<=192; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+413,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+72,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+458,128),128);
      __riscv_vse8_v_u8m4(d+768+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+432,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+10,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+428,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2041,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2768,128),128);
      __riscv_vse8_v_u8m4(d+960+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+568,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+129,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2012,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2788,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3505,128),128);
      __riscv_vse8_v_u8m4(d+1152+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+486,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1295,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+464,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2106,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2704,128),128);
      __riscv_vse8_v_u8m4(d+1344+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+920,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+118,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+454,128),128);
      __riscv_vse8_v_u8m4(d+1536+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+185,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+562,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+412,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3204,128),128);
      __riscv_vse8_v_u8m4(d+1728+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1306,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+32,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2780,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3630,128),128);
      __riscv_vse8_v_u8m4(d+2112+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+395,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+423,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1245,128),128);
      __riscv_vse8_v_u8m4(d+2304+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1318,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+49,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+509,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3107,128),128);
      __riscv_vse8_v_u8m4(d+2496+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+405,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1315,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+403,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2422,128),128);
      __riscv_vse8_v_u8m4(d+2688+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+63,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+465,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+68,128),128);
      __riscv_vse8_v_u8m4(d+2880+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+519,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+832,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+471,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3633,128),128);
      __riscv_vse8_v_u8m4(d+3072+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+393,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+774,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+542,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1943,128),128);
      __riscv_vse8_v_u8m4(d+3264+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+156,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+58,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+426,128),128);
      __riscv_vse8_v_u8m4(d+3648+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+537,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+460,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1597,128),128);
      __riscv_vse8_v_u8m4(d+3840+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1219,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+157,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3247,128),128);
      __riscv_vse8_v_u8m4(d+4032+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+823,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1237,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+835,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2825,128),128);
      __riscv_vse8_v_u8m4(d+4992+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1322,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+387,128),128);
      __riscv_vse8_v_u8m4(d+5952+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+785,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+84,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1928,128),128);
      __riscv_vse8_v_u8m4(d+6144+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+124,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+933,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2867,128),128);
      __riscv_vse8_v_u8m4(d+6336+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+945,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1164,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+173,128),128);
      __riscv_vse8_v_u8m4(d+6528+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+402,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+461,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2104,128),128);
      __riscv_vse8_v_u8m4(d+6720+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+37,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1183,128),128);
      __riscv_vse8_v_u8m4(d+7104+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+574,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+468,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2071,128),128);
      __riscv_vse8_v_u8m4(d+7296+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+825,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+93,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2820,128),128);
      __riscv_vse8_v_u8m4(d+7488+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+107,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1315,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+871,128),128);
      __riscv_vse8_v_u8m4(d+7680+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+444,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+531,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1927,128),128);
      __riscv_vse8_v_u8m4(d+7872+pos,a0,128); }
  }
  for (; pos+64<=192; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+413,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+72,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+458,64),64);
      __riscv_vse8_v_u8m2(d+768+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+432,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+10,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+428,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2041,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2768,64),64);
      __riscv_vse8_v_u8m2(d+960+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+568,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+129,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2012,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2788,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3505,64),64);
      __riscv_vse8_v_u8m2(d+1152+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+486,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1295,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+464,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2106,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2704,64),64);
      __riscv_vse8_v_u8m2(d+1344+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+920,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+118,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+454,64),64);
      __riscv_vse8_v_u8m2(d+1536+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+185,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+562,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+412,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3204,64),64);
      __riscv_vse8_v_u8m2(d+1728+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1306,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+32,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2780,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3630,64),64);
      __riscv_vse8_v_u8m2(d+2112+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+395,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+423,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1245,64),64);
      __riscv_vse8_v_u8m2(d+2304+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1318,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+49,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+509,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3107,64),64);
      __riscv_vse8_v_u8m2(d+2496+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+405,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1315,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+403,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2422,64),64);
      __riscv_vse8_v_u8m2(d+2688+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+63,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+465,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+68,64),64);
      __riscv_vse8_v_u8m2(d+2880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+519,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+832,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+471,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3633,64),64);
      __riscv_vse8_v_u8m2(d+3072+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+393,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+774,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+542,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1943,64),64);
      __riscv_vse8_v_u8m2(d+3264+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+156,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+58,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+426,64),64);
      __riscv_vse8_v_u8m2(d+3648+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+537,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+460,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1597,64),64);
      __riscv_vse8_v_u8m2(d+3840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1219,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+157,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3247,64),64);
      __riscv_vse8_v_u8m2(d+4032+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+823,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1237,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+835,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2825,64),64);
      __riscv_vse8_v_u8m2(d+4992+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1322,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+387,64),64);
      __riscv_vse8_v_u8m2(d+5952+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+785,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+84,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1928,64),64);
      __riscv_vse8_v_u8m2(d+6144+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+124,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+933,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2867,64),64);
      __riscv_vse8_v_u8m2(d+6336+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+945,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1164,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+173,64),64);
      __riscv_vse8_v_u8m2(d+6528+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+402,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+461,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2104,64),64);
      __riscv_vse8_v_u8m2(d+6720+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+37,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1183,64),64);
      __riscv_vse8_v_u8m2(d+7104+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+574,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+468,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2071,64),64);
      __riscv_vse8_v_u8m2(d+7296+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+825,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+93,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2820,64),64);
      __riscv_vse8_v_u8m2(d+7488+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+107,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1315,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+871,64),64);
      __riscv_vse8_v_u8m2(d+7680+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+444,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+531,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1927,64),64);
      __riscv_vse8_v_u8m2(d+7872+pos,a0,64); }
  }
}
