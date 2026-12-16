#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=384, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1473 expanded (8.51x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc384_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[3072] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+256<=384; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(cb+24,256);
      a1=__riscv_vle8_v_u8m8(cb+26,256);
      a2=__riscv_vle8_v_u8m8(cb+173,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+864,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+881,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+903,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1701,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1710,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2339,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2369,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2420,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3119,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3181,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3184,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3911,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3931,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4638,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4678,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4730,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5493,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5562,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6171,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+6257,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+6328,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6914,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+7083,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+7097,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+0+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+59,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+872,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4630,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5428,256),256);
      __riscv_vse8_v_u8m8(d+3840+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+186,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4614,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5422,256),256);
      __riscv_vse8_v_u8m8(d+6912+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+788,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1588,256),256);
      __riscv_vse8_v_u8m8(d+8448+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+106,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2390,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3935,256),256);
      __riscv_vse8_v_u8m8(d+8832+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+950,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1689,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6976,256),256);
      __riscv_vse8_v_u8m8(d+9216+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+45,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3861,256),256);
      __riscv_vse8_v_u8m8(d+9600+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+103,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4658,256),256);
      __riscv_vse8_v_u8m8(d+10368+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+838,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1647,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4008,256),256);
      __riscv_vse8_v_u8m8(d+10752+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+110,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3089,256),256);
      __riscv_vse8_v_u8m8(d+11136+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+1656,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3994,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5428,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6968,256),256);
      __riscv_vse8_v_u8m8(d+11520+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+25,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1687,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5546,256),256);
      __riscv_vse8_v_u8m8(d+13824+pos,a0,256); }
  }
  for (; pos+128<=384; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(cb+24,128);
      a1=__riscv_vle8_v_u8m4(cb+26,128);
      a2=__riscv_vle8_v_u8m4(cb+173,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+864,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+881,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+903,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1701,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+1710,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+2339,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2369,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2420,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3119,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3181,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3184,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3911,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3931,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+4638,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4678,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4730,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+5493,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+5562,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6171,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6257,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6328,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6914,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+7083,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+7097,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+0+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+59,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+872,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4630,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5428,128),128);
      __riscv_vse8_v_u8m4(d+3840+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+186,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4614,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5422,128),128);
      __riscv_vse8_v_u8m4(d+6912+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+788,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1588,128),128);
      __riscv_vse8_v_u8m4(d+8448+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+106,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2390,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3935,128),128);
      __riscv_vse8_v_u8m4(d+8832+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+950,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1689,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6976,128),128);
      __riscv_vse8_v_u8m4(d+9216+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+45,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3861,128),128);
      __riscv_vse8_v_u8m4(d+9600+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+103,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4658,128),128);
      __riscv_vse8_v_u8m4(d+10368+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+838,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1647,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4008,128),128);
      __riscv_vse8_v_u8m4(d+10752+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+110,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3089,128),128);
      __riscv_vse8_v_u8m4(d+11136+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+1656,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3994,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5428,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6968,128),128);
      __riscv_vse8_v_u8m4(d+11520+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(cb+25,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1687,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5546,128),128);
      __riscv_vse8_v_u8m4(d+13824+pos,a0,128); }
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,384); memcpy(kd+384,d,384);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+256<=384; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a1=__riscv_vle8_v_u8m8(cb+174,256);
      a2=__riscv_vle8_v_u8m8(cb+865,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1702,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2370,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4679,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+7084,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+384+pos,a0,256); }
  }
  for (; pos+128<=384; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+0,128);
      a1=__riscv_vle8_v_u8m4(cb+174,128);
      a2=__riscv_vle8_v_u8m4(cb+865,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1702,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2370,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4679,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7084,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+384+pos,a0,128); }
  }
  memcpy(kd+768,d+384,384); memcpy(kd+768+384,d+384,384);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+256<=384; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+768,256);
      a1=__riscv_vle8_v_u8m8(cb+27,256);
      a2=__riscv_vle8_v_u8m8(cb+2340,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3120,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3932,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4639,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5563,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+6329,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+6915,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+768+pos,a0,256); }
  }
  for (; pos+128<=384; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+768,128);
      a1=__riscv_vle8_v_u8m4(cb+27,128);
      a2=__riscv_vle8_v_u8m4(cb+2340,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3120,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+3932,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+4639,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5563,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+6329,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+6915,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+768+pos,a0,128); }
  }
  memcpy(kd+1536,d+768,384); memcpy(kd+1536+384,d+768,384);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+256<=384; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+1536,256);
      a1=__riscv_vle8_v_u8m8(kb+1,256);
      a2=__riscv_vle8_v_u8m8(cb+25,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+882,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2421,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3182,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6258,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+1152+pos,a0,256); }
  }
  for (; pos+128<=384; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0; vuint8m4_t a1; vuint8m4_t a2;
      a0=__riscv_vle8_v_u8m4(kb+1536,128);
      a1=__riscv_vle8_v_u8m4(kb+1,128);
      a2=__riscv_vle8_v_u8m4(cb+25,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+882,128),128);
      a1=__riscv_vxor_vv_u8m4(a1,__riscv_vle8_v_u8m4(cb+2421,128),128);
      a2=__riscv_vxor_vv_u8m4(a2,__riscv_vle8_v_u8m4(cb+3182,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6258,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,a1,128);
      a0=__riscv_vxor_vv_u8m4(a0,a2,128);
      __riscv_vse8_v_u8m4(d+1152+pos,a0,128); }
  }
  memcpy(kd+2304,d+1152,384); memcpy(kd+2304+384,d+1152,384);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+256<=384; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+797,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+72,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+842,256),256);
      __riscv_vse8_v_u8m8(d+1536+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+816,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+10,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+812,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3961,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5456,256),256);
      __riscv_vse8_v_u8m8(d+1920+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+952,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+129,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3932,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5476,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6961,256),256);
      __riscv_vse8_v_u8m8(d+2304+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+870,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2447,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+848,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4026,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5392,256),256);
      __riscv_vse8_v_u8m8(d+2688+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1688,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+118,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+838,256),256);
      __riscv_vse8_v_u8m8(d+3072+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+185,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+946,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+796,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6276,256),256);
      __riscv_vse8_v_u8m8(d+3456+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2458,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+32,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5468,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+7086,256),256);
      __riscv_vse8_v_u8m8(d+4224+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+779,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+807,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2397,256),256);
      __riscv_vse8_v_u8m8(d+4608+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2470,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+49,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+893,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6179,256),256);
      __riscv_vse8_v_u8m8(d+4992+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+789,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2467,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+787,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4726,256),256);
      __riscv_vse8_v_u8m8(d+5376+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+63,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+849,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+68,256),256);
      __riscv_vse8_v_u8m8(d+5760+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+903,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1600,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+855,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+7089,256),256);
      __riscv_vse8_v_u8m8(d+6144+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+777,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1542,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+926,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3863,256),256);
      __riscv_vse8_v_u8m8(d+6528+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+156,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+58,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+810,256),256);
      __riscv_vse8_v_u8m8(d+7296+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+921,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+844,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3133,256),256);
      __riscv_vse8_v_u8m8(d+7680+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2371,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+157,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+6319,256),256);
      __riscv_vse8_v_u8m8(d+8064+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1591,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2389,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1603,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5513,256),256);
      __riscv_vse8_v_u8m8(d+9984+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+2474,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+771,256),256);
      __riscv_vse8_v_u8m8(d+11904+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1553,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+84,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3848,256),256);
      __riscv_vse8_v_u8m8(d+12288+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+124,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1701,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5555,256),256);
      __riscv_vse8_v_u8m8(d+12672+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1713,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2316,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+173,256),256);
      __riscv_vse8_v_u8m8(d+13056+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+786,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+845,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4024,256),256);
      __riscv_vse8_v_u8m8(d+13440+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+37,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2335,256),256);
      __riscv_vse8_v_u8m8(d+14208+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+958,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+852,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3991,256),256);
      __riscv_vse8_v_u8m8(d+14592+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1593,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+93,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5508,256),256);
      __riscv_vse8_v_u8m8(d+14976+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+107,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2467,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1639,256),256);
      __riscv_vse8_v_u8m8(d+15360+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+828,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+915,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3847,256),256);
      __riscv_vse8_v_u8m8(d+15744+pos,a0,256); }
  }
  for (; pos+128<=384; pos+=128) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+797,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+72,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+842,128),128);
      __riscv_vse8_v_u8m4(d+1536+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+816,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+10,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+812,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3961,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5456,128),128);
      __riscv_vse8_v_u8m4(d+1920+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+952,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+129,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3932,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5476,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6961,128),128);
      __riscv_vse8_v_u8m4(d+2304+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+870,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2447,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+848,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4026,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5392,128),128);
      __riscv_vse8_v_u8m4(d+2688+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1688,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+118,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+838,128),128);
      __riscv_vse8_v_u8m4(d+3072+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+185,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+946,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+796,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6276,128),128);
      __riscv_vse8_v_u8m4(d+3456+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+2458,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+32,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5468,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7086,128),128);
      __riscv_vse8_v_u8m4(d+4224+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+779,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+807,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+2397,128),128);
      __riscv_vse8_v_u8m4(d+4608+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+2470,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+49,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+893,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6179,128),128);
      __riscv_vse8_v_u8m4(d+4992+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+789,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2467,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+787,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4726,128),128);
      __riscv_vse8_v_u8m4(d+5376+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+63,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+849,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+68,128),128);
      __riscv_vse8_v_u8m4(d+5760+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+903,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1600,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+855,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+7089,128),128);
      __riscv_vse8_v_u8m4(d+6144+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+777,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+1542,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+926,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3863,128),128);
      __riscv_vse8_v_u8m4(d+6528+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+156,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+58,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+810,128),128);
      __riscv_vse8_v_u8m4(d+7296+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+921,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+844,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3133,128),128);
      __riscv_vse8_v_u8m4(d+7680+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+2371,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+157,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+6319,128),128);
      __riscv_vse8_v_u8m4(d+8064+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1591,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2389,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1603,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5513,128),128);
      __riscv_vse8_v_u8m4(d+9984+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+2474,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+771,128),128);
      __riscv_vse8_v_u8m4(d+11904+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1553,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+84,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3848,128),128);
      __riscv_vse8_v_u8m4(d+12288+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+124,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1701,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5555,128),128);
      __riscv_vse8_v_u8m4(d+12672+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1713,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2316,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+173,128),128);
      __riscv_vse8_v_u8m4(d+13056+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+786,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+845,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+4024,128),128);
      __riscv_vse8_v_u8m4(d+13440+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+37,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2335,128),128);
      __riscv_vse8_v_u8m4(d+14208+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+958,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+852,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3991,128),128);
      __riscv_vse8_v_u8m4(d+14592+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+1593,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+93,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+5508,128),128);
      __riscv_vse8_v_u8m4(d+14976+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+107,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(kb+2467,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+1639,128),128);
      __riscv_vse8_v_u8m4(d+15360+pos,a0,128); }
    { vuint8m4_t a0;
      a0=__riscv_vle8_v_u8m4(kb+828,128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+915,128),128);
      a0=__riscv_vxor_vv_u8m4(a0,__riscv_vle8_v_u8m4(cb+3847,128),128);
      __riscv_vse8_v_u8m4(d+15744+pos,a0,128); }
  }
}
