#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=320, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1483 expanded (8.57x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc320_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[2560] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+256<=320; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(cb+19,256);
      a1=__riscv_vle8_v_u8m8(cb+136,256);
      a2=__riscv_vle8_v_u8m8(cb+319,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+677,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+733,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+959,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1294,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1599,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2018,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2043,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2239,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2568,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2661,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2879,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3345,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3519,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3851,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3927,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4159,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4536,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4799,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5172,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5227,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5439,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5805,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5814,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+6079,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+0+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+657,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3996,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4500,256),256);
      __riscv_vse8_v_u8m8(d+3200+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3858,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4566,256),256);
      __riscv_vse8_v_u8m8(d+5760+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+640,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1284,256),256);
      __riscv_vse8_v_u8m8(d+7040+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1995,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3358,256),256);
      __riscv_vse8_v_u8m8(d+7360+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+640,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1349,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5847,256),256);
      __riscv_vse8_v_u8m8(d+7680+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3265,256),256);
      __riscv_vse8_v_u8m8(d+8000+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3872,256),256);
      __riscv_vse8_v_u8m8(d+8640+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+640,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1406,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3310,256),256);
      __riscv_vse8_v_u8m8(d+8960+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2714,256),256);
      __riscv_vse8_v_u8m8(d+9280+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+1280,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3235,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4531,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5894,256),256);
      __riscv_vse8_v_u8m8(d+9600+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1343,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4562,256),256);
      __riscv_vse8_v_u8m8(d+11520+pos,a0,256); }
  }
  for (; pos+64<=320; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(cb+19,64);
      a1=__riscv_vle8_v_u8m2(cb+136,64);
      a2=__riscv_vle8_v_u8m2(cb+319,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+677,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+733,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+959,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1294,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1599,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2018,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2043,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2239,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2568,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2661,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2879,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3345,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3519,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3851,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3927,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4159,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+4536,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+4799,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5172,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5227,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5439,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5805,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5814,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+6079,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+0+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+657,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3996,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4500,64),64);
      __riscv_vse8_v_u8m2(d+3200+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3858,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4566,64),64);
      __riscv_vse8_v_u8m2(d+5760+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+640,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1284,64),64);
      __riscv_vse8_v_u8m2(d+7040+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1995,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3358,64),64);
      __riscv_vse8_v_u8m2(d+7360+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+640,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1349,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5847,64),64);
      __riscv_vse8_v_u8m2(d+7680+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3265,64),64);
      __riscv_vse8_v_u8m2(d+8000+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3872,64),64);
      __riscv_vse8_v_u8m2(d+8640+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+640,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1406,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3310,64),64);
      __riscv_vse8_v_u8m2(d+8960+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2714,64),64);
      __riscv_vse8_v_u8m2(d+9280+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+1280,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3235,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4531,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5894,64),64);
      __riscv_vse8_v_u8m2(d+9600+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(cb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1343,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4562,64),64);
      __riscv_vse8_v_u8m2(d+11520+pos,a0,64); }
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,320); memcpy(kd+320,d,320);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+256<=320; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a1=__riscv_vle8_v_u8m8(cb+0,256);
      a2=__riscv_vle8_v_u8m8(cb+640,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1280,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1920,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3840,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5760,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+320+pos,a0,256); }
  }
  for (; pos+64<=320; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+0,64);
      a1=__riscv_vle8_v_u8m2(cb+0,64);
      a2=__riscv_vle8_v_u8m2(cb+640,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1280,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+1920,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3840,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5760,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+320+pos,a0,64); }
  }
  memcpy(kd+640,d+320,320); memcpy(kd+640+320,d+320,320);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+256<=320; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+640,256);
      a1=__riscv_vle8_v_u8m8(cb+137,256);
      a2=__riscv_vle8_v_u8m8(cb+2044,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2560,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3200,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3928,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4480,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+5120,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+5815,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+640+pos,a0,256); }
  }
  for (; pos+64<=320; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+640,64);
      a1=__riscv_vle8_v_u8m2(cb+137,64);
      a2=__riscv_vle8_v_u8m2(cb+2044,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2560,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+3200,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+3928,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4480,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+5120,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+5815,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+640+pos,a0,64); }
  }
  memcpy(kd+1280,d+640,320); memcpy(kd+1280+320,d+640,320);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+256<=320; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+1280,256);
      a1=__riscv_vle8_v_u8m8(kb+1,256);
      a2=__riscv_vle8_v_u8m8(cb+20,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+734,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2019,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2569,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5228,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+960+pos,a0,256); }
  }
  for (; pos+64<=320; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0; vuint8m2_t a1; vuint8m2_t a2;
      a0=__riscv_vle8_v_u8m2(kb+1280,64);
      a1=__riscv_vle8_v_u8m2(kb+1,64);
      a2=__riscv_vle8_v_u8m2(cb+20,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+734,64),64);
      a1=__riscv_vxor_vv_u8m2(a1,__riscv_vle8_v_u8m2(cb+2019,64),64);
      a2=__riscv_vxor_vv_u8m2(a2,__riscv_vle8_v_u8m2(cb+2569,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5228,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,a1,64);
      a0=__riscv_vxor_vv_u8m2(a0,a2,64);
      __riscv_vse8_v_u8m2(d+960+pos,a0,64); }
  }
  memcpy(kd+1920,d+960,320); memcpy(kd+1920+320,d+960,320);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+256<=320; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+797,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+776,256),256);
      __riscv_vse8_v_u8m8(d+1280+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+704,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+771,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3342,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4621,256),256);
      __riscv_vse8_v_u8m8(d+1600+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+788,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3324,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4579,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5805,256),256);
      __riscv_vse8_v_u8m8(d+1920+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+736,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1998,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3245,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4628,256),256);
      __riscv_vse8_v_u8m8(d+2240+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1367,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+705,256),256);
      __riscv_vse8_v_u8m8(d+2560+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+51,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+725,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5217,256),256);
      __riscv_vse8_v_u8m8(d+2880+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1922,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4487,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5764,256),256);
      __riscv_vse8_v_u8m8(d+3520+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+688,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2033,256),256);
      __riscv_vse8_v_u8m8(d+3840+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1946,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+752,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5222,256),256);
      __riscv_vse8_v_u8m8(d+4160+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+697,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1947,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3978,256),256);
      __riscv_vse8_v_u8m8(d+4480+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+73,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+739,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      __riscv_vse8_v_u8m8(d+4800+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+751,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1423,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5839,256),256);
      __riscv_vse8_v_u8m8(d+5120+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+749,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1298,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3224,256),256);
      __riscv_vse8_v_u8m8(d+5440+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+154,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+798,256),256);
      __riscv_vse8_v_u8m8(d+6080+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+744,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2708,256),256);
      __riscv_vse8_v_u8m8(d+6400+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1953,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+5137,256),256);
      __riscv_vse8_v_u8m8(d+6720+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1293,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1927,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1280,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4580,256),256);
      __riscv_vse8_v_u8m8(d+8320+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1940,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      __riscv_vse8_v_u8m8(d+9920+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1402,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3220,256),256);
      __riscv_vse8_v_u8m8(d+10240+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+13,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1280,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4568,256),256);
      __riscv_vse8_v_u8m8(d+10560+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1299,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1998,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      __riscv_vse8_v_u8m8(d+10880+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+646,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3357,256),256);
      __riscv_vse8_v_u8m8(d+11200+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2064,256),256);
      __riscv_vse8_v_u8m8(d+11840+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+659,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3293,256),256);
      __riscv_vse8_v_u8m8(d+12160+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1418,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+0,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4504,256),256);
      __riscv_vse8_v_u8m8(d+12480+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+36,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+2063,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1280,256),256);
      __riscv_vse8_v_u8m8(d+12800+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+695,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+640,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3202,256),256);
      __riscv_vse8_v_u8m8(d+13120+pos,a0,256); }
  }
  for (; pos+64<=320; pos+=64) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+797,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+776,64),64);
      __riscv_vse8_v_u8m2(d+1280+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+704,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+771,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3342,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4621,64),64);
      __riscv_vse8_v_u8m2(d+1600+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+788,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3324,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4579,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5805,64),64);
      __riscv_vse8_v_u8m2(d+1920+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+736,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1998,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3245,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4628,64),64);
      __riscv_vse8_v_u8m2(d+2240+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1367,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+705,64),64);
      __riscv_vse8_v_u8m2(d+2560+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+51,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+725,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5217,64),64);
      __riscv_vse8_v_u8m2(d+2880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1922,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4487,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5764,64),64);
      __riscv_vse8_v_u8m2(d+3520+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+688,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2033,64),64);
      __riscv_vse8_v_u8m2(d+3840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1946,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+752,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5222,64),64);
      __riscv_vse8_v_u8m2(d+4160+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+697,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1947,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3978,64),64);
      __riscv_vse8_v_u8m2(d+4480+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+73,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+739,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      __riscv_vse8_v_u8m2(d+4800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+751,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1423,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5839,64),64);
      __riscv_vse8_v_u8m2(d+5120+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+749,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1298,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3224,64),64);
      __riscv_vse8_v_u8m2(d+5440+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+154,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+798,64),64);
      __riscv_vse8_v_u8m2(d+6080+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+744,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+2708,64),64);
      __riscv_vse8_v_u8m2(d+6400+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1953,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+5137,64),64);
      __riscv_vse8_v_u8m2(d+6720+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1293,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1927,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1280,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4580,64),64);
      __riscv_vse8_v_u8m2(d+8320+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1940,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      __riscv_vse8_v_u8m2(d+9920+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1402,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3220,64),64);
      __riscv_vse8_v_u8m2(d+10240+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+13,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1280,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4568,64),64);
      __riscv_vse8_v_u8m2(d+10560+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1299,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+1998,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      __riscv_vse8_v_u8m2(d+10880+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+646,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3357,64),64);
      __riscv_vse8_v_u8m2(d+11200+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+0,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2064,64),64);
      __riscv_vse8_v_u8m2(d+11840+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+659,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3293,64),64);
      __riscv_vse8_v_u8m2(d+12160+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+1418,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+0,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+4504,64),64);
      __riscv_vse8_v_u8m2(d+12480+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+36,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(kb+2063,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+1280,64),64);
      __riscv_vse8_v_u8m2(d+12800+pos,a0,64); }
    { vuint8m2_t a0;
      a0=__riscv_vle8_v_u8m2(kb+695,64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+640,64),64);
      a0=__riscv_vxor_vv_u8m2(a0,__riscv_vle8_v_u8m2(cb+3202,64),64);
      __riscv_vse8_v_u8m2(d+13120+pos,a0,64); }
  }
}
