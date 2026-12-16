#include <string.h>
#include <riscv_vector.h>
// generated: BG2 Zc=256, RVV (staged e8m8/m4/m2/m1), factored
// 173 terms vs 1477 expanded (8.54x); no lag, no epilogue, any Zc
static inline void ldpc_BG2_Zc256_byte_rvv(uint8_t *c,uint8_t *d) {
  uint8_t kd[2048] __attribute__((aligned(64))); // P0..P3, each twice
  int pos;

  // pass 1: P0 and the kernel-free extension rows (12 rows)
  pos=0;
  for (; pos+256<=256; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(cb+8,256);
      a1=__riscv_vle8_v_u8m8(cb+80,256);
      a2=__riscv_vle8_v_u8m8(cb+166,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+519,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+625,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+628,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1081,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1227,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+1561,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1579,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1701,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2099,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2205,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2300,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2663,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2684,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3260,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3280,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3297,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+3637,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3739,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4113,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4319,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4335,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4735,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4812,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4859,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+0+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+11,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+697,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3072,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3701,256),256);
      __riscv_vse8_v_u8m8(d+2560+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+220,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3266,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3634,256),256);
      __riscv_vse8_v_u8m8(d+4608+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+734,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1087,256),256);
      __riscv_vse8_v_u8m8(d+5632+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+23,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1771,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2798,256),256);
      __riscv_vse8_v_u8m8(d+5888+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+558,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1163,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4616,256),256);
      __riscv_vse8_v_u8m8(d+6144+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+228,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2716,256),256);
      __riscv_vse8_v_u8m8(d+6400+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+8,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3223,256),256);
      __riscv_vse8_v_u8m8(d+6912+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+610,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1125,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2695,256),256);
      __riscv_vse8_v_u8m8(d+7168+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+18,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2076,256),256);
      __riscv_vse8_v_u8m8(d+7424+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+1095,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2800,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3593,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4692,256),256);
      __riscv_vse8_v_u8m8(d+7680+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(cb+140,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1062,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3738,256),256);
      __riscv_vse8_v_u8m8(d+9216+pos,a0,256); }
  }

  // P0 doubled once: every kernel rotation reads this scratch
  memcpy(kd,d,256); memcpy(kd+256,d,256);

  // pass 2: kernel row P1 = rot(P0,0) + 6 systematic
  pos=0;
  for (; pos+256<=256; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+0,256);
      a1=__riscv_vle8_v_u8m8(cb+9,256);
      a2=__riscv_vle8_v_u8m8(cb+629,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1228,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1562,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3261,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4813,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+256+pos,a0,256); }
  }
  memcpy(kd+512,d+256,256); memcpy(kd+512+256,d+256,256);

  // pass 3: kernel row P2 = rot(P1,0) + 8 systematic
  pos=0;
  for (; pos+256<=256; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+512,256);
      a1=__riscv_vle8_v_u8m8(cb+167,256);
      a2=__riscv_vle8_v_u8m8(cb+1702,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2301,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+2685,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+3298,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3740,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+4320,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+4860,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+512+pos,a0,256); }
  }
  memcpy(kd+1024,d+512,256); memcpy(kd+1024+256,d+512,256);

  // pass 4: kernel row P3 = rot(P2,0) rot(P0,1) + 5 systematic
  pos=0;
  for (; pos+256<=256; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0; vuint8m8_t a1; vuint8m8_t a2;
      a0=__riscv_vle8_v_u8m8(kb+1024,256);
      a1=__riscv_vle8_v_u8m8(kb+1,256);
      a2=__riscv_vle8_v_u8m8(cb+81,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+626,256),256);
      a1=__riscv_vxor_vv_u8m8(a1,__riscv_vle8_v_u8m8(cb+1580,256),256);
      a2=__riscv_vxor_vv_u8m8(a2,__riscv_vle8_v_u8m8(cb+2100,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4336,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,a1,256);
      a0=__riscv_vxor_vv_u8m8(a0,a2,256);
      __riscv_vse8_v_u8m8(d+768+pos,a0,256); }
  }
  memcpy(kd+1536,d+768,256); memcpy(kd+1536+256,d+768,256);

  // pass 5: 27 extension rows that reference the kernel
  pos=0;
  for (; pos+256<=256; pos+=256) {
    const uint8_t *cb=c+pos,*kb=kd+pos; (void)cb; (void)kb;
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+583,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+179,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+726,256),256);
      __riscv_vse8_v_u8m8(d+1024+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+615,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+231,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+553,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2754,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3743,256),256);
      __riscv_vse8_v_u8m8(d+1280+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+670,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+155,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2788,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3629,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4636,256),256);
      __riscv_vse8_v_u8m8(d+1536+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+515,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1652,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+641,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2707,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3724,256),256);
      __riscv_vse8_v_u8m8(d+1792+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1254,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+142,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+606,256),256);
      __riscv_vse8_v_u8m8(d+2048+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+61,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+759,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+715,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4301,256),256);
      __riscv_vse8_v_u8m8(d+2304+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1592,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+11,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3820,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4818,256),256);
      __riscv_vse8_v_u8m8(d+2816+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+526,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+575,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1647,256),256);
      __riscv_vse8_v_u8m8(d+3072+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1758,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+83,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+514,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4134,256),256);
      __riscv_vse8_v_u8m8(d+3328+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+515,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1768,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+627,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3217,256),256);
      __riscv_vse8_v_u8m8(d+3584+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+175,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+725,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+51,256),256);
      __riscv_vse8_v_u8m8(d+3840+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+520,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1266,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+715,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4750,256),256);
      __riscv_vse8_v_u8m8(d+4096+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+626,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1088,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+766,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2684,256),256);
      __riscv_vse8_v_u8m8(d+4352+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+185,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+87,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+532,256),256);
      __riscv_vse8_v_u8m8(d+4864+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+541,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+538,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2153,256),256);
      __riscv_vse8_v_u8m8(d+5120+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1746,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+76,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+4138,256),256);
      __riscv_vse8_v_u8m8(d+5376+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1184,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1658,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1053,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3727,256),256);
      __riscv_vse8_v_u8m8(d+6656+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1537,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+618,256),256);
      __riscv_vse8_v_u8m8(d+7936+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1190,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+242,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2604,256),256);
      __riscv_vse8_v_u8m8(d+8192+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+235,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1156,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3748,256),256);
      __riscv_vse8_v_u8m8(d+8448+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1109,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1572,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+147,256),256);
      __riscv_vse8_v_u8m8(d+8704+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+575,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+569,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2600,256),256);
      __riscv_vse8_v_u8m8(d+8960+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+219,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1687,256),256);
      __riscv_vse8_v_u8m8(d+9472+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+550,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+543,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2626,256),256);
      __riscv_vse8_v_u8m8(d+9728+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+1058,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+239,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+3756,256),256);
      __riscv_vse8_v_u8m8(d+9984+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+75,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(kb+1656,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+1024,256),256);
      __riscv_vse8_v_u8m8(d+10240+pos,a0,256); }
    { vuint8m8_t a0;
      a0=__riscv_vle8_v_u8m8(kb+630,256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+641,256),256);
      a0=__riscv_vxor_vv_u8m8(a0,__riscv_vle8_v_u8m8(cb+2789,256),256);
      __riscv_vse8_v_u8m8(d+10496+pos,a0,256); }
  }
}
