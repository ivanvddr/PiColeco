/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * z80.cpp : interprete Z80 completo, flag documentati e non documentati (X/Y, WZ)
 */
#include "coleco.h"

Z80 z80;

#define SF 0x80
#define ZF 0x40
#define YF 0x20
#define HF 0x10
#define XF 0x08
#define VF 0x04
#define NF 0x02
#define CF 0x01

static uint8_t  parTab[256];
static uint16_t daaTab[2048];
static uint8_t  tMain[256], tTaken[256], tCB[256], tED[256], tXY[256];

void z80_initTables(void) {
  static const uint8_t base[256] = {
     4,10, 7, 6, 4, 4, 7, 4, 4,11, 7, 6, 4, 4, 7, 4,
     8,10, 7, 6, 4, 4, 7, 4,12,11, 7, 6, 4, 4, 7, 4,
     7,10,16, 6, 4, 4, 7, 4, 7,11,16, 6, 4, 4, 7, 4,
     7,10,13, 6,11,11,10, 4, 7,11,13, 6, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     7, 7, 7, 7, 7, 7, 4, 7, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
     5,10,10,10,10,11, 7,11, 5,10,10, 0,10,17, 7,11,
     5,10,10,11,10,11, 7,11, 5, 4,10,11,10, 0, 7,11,
     5,10,10,19,10,11, 7,11, 5, 4,10, 4,10, 0, 7,11,
     5,10,10, 4,10,11, 7,11, 5, 6,10, 4,10, 0, 7,11 };
  for (int i = 0; i < 256; i++) {
    tMain[i] = base[i]; tXY[i] = base[i] + 4; tTaken[i] = 0; tCB[i] = 8; tED[i] = 8;
    int p = 0; for (int b = 0; b < 8; b++) p ^= (i >> b) & 1;
    parTab[i] = p ? 0 : VF;
  }
  for (int i = 0; i < 256; i++) if ((i & 7) == 6) tCB[i] = ((i >> 6) == 1) ? 12 : 15;
  for (int i = 0x40; i < 0x80; i++) {
    switch (i & 7) {
      case 0: case 1: tED[i] = 12; break;
      case 2: tED[i] = 15; break;
      case 3: tED[i] = 20; break;
      case 5: tED[i] = 14; break;
      case 7: tED[i] = (i < 0x60) ? 9 : 18; break;
    }
  }
  for (int i = 0xA0; i < 0xC0; i++) if ((i & 0x0F) < 4) tED[i] = 16;
  tXY[0x34] = tXY[0x35] = 23; tXY[0x36] = 19; tXY[0xE3] = 23;
  for (int i = 0x40; i < 0xC0; i++) if ((i & 7) == 6 && i != 0x76) tXY[i] = 19;
  tTaken[0x10] = tTaken[0x20] = tTaken[0x28] = tTaken[0x30] = tTaken[0x38] = 5;
  for (int i = 0xC0; i < 0x100; i += 8) { tTaken[i] = 6; tTaken[i + 4] = 7; }
  for (int a = 0; a < 256; a++)
    for (int fl = 0; fl < 8; fl++) {                 // DAA: indice = A*8 + C|N<<1|H<<2
      int c = fl & 1, n = (fl >> 1) & 1, h = (fl >> 2) & 1;
      int corr = 0, nc = c;
      if (h || (a & 15) > 9) corr |= 0x06;
      if (c || a > 0x99) { corr |= 0x60; nc = 1; }
      int r = (n ? (a - corr) : (a + corr)) & 0xFF;
      int nh = n ? (h && (a & 15) < 6) : ((a & 15) > 9);
      int f = (r & (SF|YF|XF)) | (r ? 0 : ZF) | parTab[r] | (nh ? HF : 0) | (n ? NF : 0) | (nc ? CF : 0);
      daaTab[(a << 3) | fl] = (uint16_t)((r << 8) | f);
    }
}

void z80_reset(void) {
  z80.a = z80.f = 0xFF; z80.sp = 0xFFFF; z80.pc = 0; z80.i = z80.r = 0;
  z80.ix = z80.iy = 0; z80.iff1 = z80.iff2 = z80.im = 0;
  z80.halted = z80.nmi = z80.irq = z80.eiDelay = 0; z80.wz = 0;
}

static inline uint8_t  fetch(void)   { uint8_t v = mem_read(z80.pc++); z80.r = (z80.r & 0x80) | ((z80.r + 1) & 0x7F); return v; }
static inline uint8_t  fetchNR(void) { return mem_read(z80.pc++); }
static inline uint16_t fetch16(void) { uint16_t l = fetchNR(); return (uint16_t)(l | (fetchNR() << 8)); }
static inline void push16(uint16_t v) { z80.sp -= 2; mem_write(z80.sp, (uint8_t)v); mem_write((uint16_t)(z80.sp + 1), (uint8_t)(v >> 8)); }
static inline uint16_t pop16(void) { uint16_t l = mem_read(z80.sp); l |= mem_read((uint16_t)(z80.sp + 1)) << 8; z80.sp += 2; return l; }
static inline uint8_t* regPtr(int n) {
  static uint8_t dummy;
  switch (n) { case 0: return &z80.b; case 1: return &z80.c; case 2: return &z80.d; case 3: return &z80.e;
               case 4: return &z80.h; case 5: return &z80.l; case 7: return &z80.a; default: return &dummy; }
}

// ---- ALU ----
static inline void add8(uint8_t v, int c) {
  uint8_t a = z80.a; unsigned r = a + v + c; uint8_t q = (uint8_t)r;
  z80.f = (q & (SF|YF|XF)) | (q ? 0 : ZF) | ((a ^ v ^ q) & HF) | ((r >> 8) & CF)
        | (((a ^ v ^ 0x80) & (a ^ q) & 0x80) ? VF : 0);
  z80.a = q;
}
static inline void sub8(uint8_t v, int c, int store) {
  uint8_t a = z80.a; unsigned r = a - v - c; uint8_t q = (uint8_t)r;
  z80.f = (q & (SF|YF|XF)) | (q ? 0 : ZF) | ((a ^ v ^ q) & HF) | ((r >> 8) & CF) | NF
        | (((a ^ v) & (a ^ q) & 0x80) ? VF : 0);
  if (store) z80.a = q; else z80.f = (z80.f & ~(XF|YF)) | (v & (XF|YF));   // CP: X/Y dall'operando
}
static inline void logic8(uint8_t v, int op) {           // 0 AND, 1 XOR, 2 OR
  uint8_t q = op == 0 ? (z80.a & v) : op == 1 ? (z80.a ^ v) : (z80.a | v);
  z80.f = (q & (SF|YF|XF)) | (q ? 0 : ZF) | parTab[q] | (op == 0 ? HF : 0);
  z80.a = q;
}
static inline uint8_t inc8(uint8_t v) {
  uint8_t q = v + 1;
  z80.f = (z80.f & CF) | (q & (SF|YF|XF)) | (q ? 0 : ZF) | ((q & 15) ? 0 : HF) | ((v == 0x7F) ? VF : 0);
  return q;
}
static inline uint8_t dec8(uint8_t v) {
  uint8_t q = v - 1;
  z80.f = (z80.f & CF) | (q & (SF|YF|XF)) | (q ? 0 : ZF) | (((v & 15) == 0) ? HF : 0) | NF | ((v == 0x80) ? VF : 0);
  return q;
}
static inline void add16(uint16_t v) {
  uint16_t h = HL(); uint32_t r = h + v;
  z80.f = (z80.f & (SF|ZF|VF)) | (((h ^ v ^ r) >> 8) & HF) | ((r >> 16) & CF) | ((r >> 8) & (XF|YF));
  z80.wz = h + 1; setHL((uint16_t)r);
}
static inline void addXY(uint16_t* xy, uint16_t v) {
  uint16_t h = *xy; uint32_t r = h + v;
  z80.f = (z80.f & (SF|ZF|VF)) | (((h ^ v ^ r) >> 8) & HF) | ((r >> 16) & CF) | ((r >> 8) & (XF|YF));
  z80.wz = h + 1; *xy = (uint16_t)r;
}
static inline void adchl(uint16_t v) {
  uint16_t h = HL(); uint32_t r = h + v + (z80.f & CF);
  z80.f = ((r >> 16) & CF) | (((h ^ v ^ r) >> 8) & HF) | ((r >> 8) & (SF|XF|YF))
        | ((r & 0xFFFF) ? 0 : ZF) | ((((h ^ v ^ 0x8000) & (h ^ r)) & 0x8000) ? VF : 0);
  z80.wz = h + 1; setHL((uint16_t)r);
}
static inline void sbchl(uint16_t v) {
  uint16_t h = HL(); uint32_t r = h - v - (z80.f & CF);
  z80.f = ((r >> 16) & CF) | (((h ^ v ^ r) >> 8) & HF) | ((r >> 8) & (SF|XF|YF)) | NF
        | ((r & 0xFFFF) ? 0 : ZF) | ((((h ^ v) & (h ^ r)) & 0x8000) ? VF : 0);
  z80.wz = h + 1; setHL((uint16_t)r);
}
static inline uint8_t rot8(int y, uint8_t v) {
  int c = z80.f & CF, nc; uint8_t q;
  switch (y) {
    case 0: nc = v >> 7; q = (uint8_t)((v << 1) | nc); break;
    case 1: nc = v & 1;  q = (uint8_t)((v >> 1) | (nc << 7)); break;
    case 2: nc = v >> 7; q = (uint8_t)((v << 1) | c); break;
    case 3: nc = v & 1;  q = (uint8_t)((v >> 1) | (c << 7)); break;
    case 4: nc = v >> 7; q = (uint8_t)(v << 1); break;
    case 5: nc = v & 1;  q = (uint8_t)((v >> 1) | (v & 0x80)); break;
    case 6: nc = v >> 7; q = (uint8_t)((v << 1) | 1); break;      // SLL (undocumented)
    default:nc = v & 1;  q = (uint8_t)(v >> 1); break;
  }
  z80.f = (q & (SF|YF|XF)) | (q ? 0 : ZF) | parTab[q] | (nc ? CF : 0);
  return q;
}
static inline void bit8(int y, uint8_t v, int mem) {
  uint8_t q = v & (1 << y);
  uint8_t xy = mem ? (z80.wz >> 8) : v;                 // BIT n,(HL): X/Y da WZ
  z80.f = (z80.f & CF) | (q & SF) | (q ? 0 : (ZF|VF)) | HF | (xy & (XF|YF));
}
static inline void rotA(int y) {                        // RLCA RRCA RLA RRA
  int c = z80.f & CF, nc; uint8_t a = z80.a;
  switch (y) {
    case 0: nc = a >> 7; a = (uint8_t)((a << 1) | nc); break;
    case 1: nc = a & 1;  a = (uint8_t)((a >> 1) | (nc << 7)); break;
    case 2: nc = a >> 7; a = (uint8_t)((a << 1) | c); break;
    default:nc = a & 1;  a = (uint8_t)((a >> 1) | (c << 7)); break;
  }
  z80.f = (z80.f & (SF|ZF|VF)) | (a & (XF|YF)) | (nc ? CF : 0);
  z80.a = a;
}

// ---- prefisso ED ----
static int HOT(ed_op)(uint8_t op) {
  int t = tED[op];
  int y = (op >> 3) & 7, z = op & 7;
  switch (op) {
    case 0x47: z80.i = z80.a; break;
    case 0x4F: z80.r = z80.a; break;
    case 0x57: case 0x5F: {
      uint8_t v = (op == 0x57) ? z80.i : z80.r;
      z80.a = v;
      z80.f = (z80.f & CF) | (v & (SF|YF|XF)) | (v ? 0 : ZF) | (z80.iff2 ? VF : 0);
    } break;
    case 0x67: { uint8_t v = mem_read(HL()); mem_write(HL(), (uint8_t)((v >> 4) | (z80.a << 4)));
                 z80.a = (z80.a & 0xF0) | (v & 0x0F);
                 z80.f = (z80.f & CF) | (z80.a & (SF|YF|XF)) | (z80.a ? 0 : ZF) | parTab[z80.a];
                 z80.wz = HL() + 1; } break;                                   // RRD
    case 0x6F: { uint8_t v = mem_read(HL()); mem_write(HL(), (uint8_t)((v << 4) | (z80.a & 0x0F)));
                 z80.a = (z80.a & 0xF0) | (v >> 4);
                 z80.f = (z80.f & CF) | (z80.a & (SF|YF|XF)) | (z80.a ? 0 : ZF) | parTab[z80.a];
                 z80.wz = HL() + 1; } break;                                   // RLD
    case 0x44: case 0x4C: case 0x54: case 0x5C: case 0x64: case 0x6C: case 0x74: case 0x7C: {
      uint8_t a = z80.a; z80.a = 0; sub8(a, 0, 1); } break;                    // NEG
    case 0x46: case 0x4E: case 0x66: case 0x6E: z80.im = 0; break;
    case 0x56: case 0x76: z80.im = 1; break;
    case 0x5E: case 0x7E: z80.im = 2; break;
    case 0x45: case 0x55: case 0x5D: case 0x65: case 0x6D: case 0x75: case 0x7D:
      z80.iff1 = z80.iff2; z80.pc = pop16(); z80.wz = z80.pc; break;           // RETN
    case 0x4D: z80.pc = pop16(); z80.wz = z80.pc; break;                       // RETI
    case 0xA0: case 0xA8: case 0xB0: case 0xB8: {                              // LDI/LDD/LDIR/LDDR
      int inc = (op & 8) ? -1 : 1;
      uint8_t v = mem_read(HL()); mem_write(DE(), v);
      setHL(HL() + inc); setDE(DE() + inc); setBC(BC() - 1);
      uint8_t n = v + z80.a;
      z80.f = (z80.f & (SF|ZF|CF)) | ((n & 8) ? XF : 0) | ((n & 2) ? YF : 0) | (BC() ? VF : 0);
      if ((op & 0x10) && BC()) { z80.pc -= 2; z80.wz = z80.pc + 1; t += 5; }
    } break;
    case 0xA1: case 0xA9: case 0xB1: case 0xB9: {                              // CPI/CPD/CPIR/CPDR
      int inc = (op & 8) ? -1 : 1;
      uint8_t v = mem_read(HL()); uint8_t c = z80.f & CF;
      sub8(v, 0, 0);
      uint8_t q = z80.a - v;
      int hf = (z80.f & HF) ? 1 : 0;
      uint8_t n = (uint8_t)(q - hf);
      z80.f = (z80.f & ~(XF|YF)) | ((n & 8) ? XF : 0) | ((n & 2) ? YF : 0);
      setHL(HL() + inc); setBC(BC() - 1);
      z80.f = (z80.f & ~VF) | (BC() ? VF : 0) | c;
      z80.wz += inc;
      if ((op & 0x10) && BC() && !(z80.f & ZF)) { z80.pc -= 2; z80.wz = z80.pc + 1; t += 5; }
    } break;
    case 0xA2: case 0xAA: case 0xB2: case 0xBA: {                              // INI/IND/INIR/INDR
      int inc = (op & 8) ? -1 : 1;
      uint8_t v = cv_in(z80.c); mem_write(HL(), v);
      setHL(HL() + inc); z80.b = dec8(z80.b);
      z80.f = (z80.f & ~ZF) | (z80.b ? 0 : ZF) | NF;
      z80.wz = BC() + inc;
      if ((op & 0x10) && z80.b) { z80.pc -= 2; t += 5; }
    } break;
    case 0xA3: case 0xAB: case 0xB3: case 0xBB: {                              // OUTI/OUTD/OTIR/OTDR
      int inc = (op & 8) ? -1 : 1;
      cv_out(z80.c, mem_read(HL()));
      setHL(HL() + inc); z80.b = dec8(z80.b);
      z80.f = (z80.f & ~ZF) | (z80.b ? 0 : ZF) | NF;
      z80.wz = BC() + inc;
      if ((op & 0x10) && z80.b) { z80.pc -= 2; t += 5; }
    } break;
    default:
      if (op >= 0x40 && op < 0x80) {
        switch (z) {
          case 0: { uint8_t v = cv_in(z80.c); if (y != 6) *regPtr(y) = v;      // IN r,(C)
                    z80.f = (z80.f & CF) | (v & (SF|YF|XF)) | (v ? 0 : ZF) | parTab[v];
                    if (y == 7) z80.wz = BC() + 1; } break;
          case 1: { cv_out(z80.c, (y == 6) ? 0 : *regPtr(y));                  // OUT (C),r
                    if (y == 7) z80.wz = BC() + 1; } break;
          case 2: { int rp = y >> 1;
                    uint16_t v = rp == 0 ? BC() : rp == 1 ? DE() : rp == 2 ? HL() : z80.sp;
                    if (y & 1) adchl(v); else sbchl(v); } break;
          case 3: { int rp = y >> 1; uint16_t a = fetch16();
                    uint16_t v = rp == 0 ? BC() : rp == 1 ? DE() : rp == 2 ? HL() : z80.sp;
                    if (y & 1) { v = mem_read(a) | (mem_read((uint16_t)(a + 1)) << 8);
                                 if (rp == 0) setBC(v); else if (rp == 1) setDE(v);
                                 else if (rp == 2) setHL(v); else z80.sp = v; }
                    else { mem_write(a, (uint8_t)v); mem_write((uint16_t)(a + 1), (uint8_t)(v >> 8)); }
                    z80.wz = a + 1; } break;
        }
      }
      break;
  }
  return t;
}

int HOT(z80_step)(void) {
  // ---- interrupt ----
  if (z80.nmi) {                                        // VDP INT -> NMI (0x0066)
    z80.nmi = 0; z80.halted = 0; z80.iff2 = z80.iff1; z80.iff1 = 0;
    z80.r = (z80.r & 0x80) | ((z80.r + 1) & 0x7F);
    push16(z80.pc); z80.pc = 0x0066; z80.wz = 0x0066;
    return 11;
  }
  int allow = !z80.eiDelay; z80.eiDelay = 0;
  if (allow && z80.irq && z80.iff1) {
    z80.irq = 0; z80.halted = 0; z80.iff1 = z80.iff2 = 0;
    z80.r = (z80.r & 0x80) | ((z80.r + 1) & 0x7F);
    if (z80.im == 2) { uint16_t v = (uint16_t)((z80.i << 8) | 0xFF);
                       push16(z80.pc); z80.pc = mem_read(v) | (mem_read((uint16_t)(v + 1)) << 8);
                       z80.wz = z80.pc; return 19; }
    push16(z80.pc); z80.pc = 0x0038; z80.wz = 0x0038; return 13;
  }
  if (z80.halted) { z80.r = (z80.r & 0x80) | ((z80.r + 1) & 0x7F); return 4; }

  int t = 0, idx = 0;                                   // idx: 1 = IX, 2 = IY
  uint8_t op = fetch();
  while (op == 0xDD || op == 0xFD) { idx = (op == 0xDD) ? 1 : 2; t += 4; op = fetch(); }
  if (idx) t -= 4;                                      // tXY[] include gia' un prefisso

  uint16_t xy = idx == 1 ? z80.ix : idx == 2 ? z80.iy : HL();
  uint8_t xh = (uint8_t)(xy >> 8), xl = (uint8_t)xy;
  uint16_t ea = 0;

  if (op == 0xCB) {
    uint8_t cb;
    if (idx) { ea = (uint16_t)(xy + (int8_t)fetchNR()); cb = fetchNR(); z80.wz = ea; }
    else     { cb = fetch(); ea = HL(); }
    int x = cb >> 6, y = (cb >> 3) & 7, z = cb & 7;
    uint8_t v = (idx || z == 6) ? mem_read(ea) : *regPtr(z);
    uint8_t q = v;
    if (x == 0) q = rot8(y, v);
    else if (x == 1) bit8(y, v, idx || z == 6);
    else if (x == 2) q = v & ~(1 << y);
    else q = v | (1 << y);
    if (x != 1) {
      if (idx) { mem_write(ea, q); if (z != 6) *regPtr(z) = q; }   // DDCB undocumented
      else if (z == 6) mem_write(ea, q);
      else *regPtr(z) = q;
    }
    t += idx ? (x == 1 ? 20 : 23) : tCB[cb];
    return t;
  }
  if (op == 0xED) { t += ed_op(fetch()) + (idx ? 4 : 0); return t; }

  if (op >= 0x40 && op < 0x80) {                        // LD r,r'
    if (op == 0x76) { z80.halted = 1; return t + tMain[0x76] + (idx ? 4 : 0); }
    int d = (op >> 3) & 7, s = op & 7;
    int mem = (d == 6 || s == 6);
    if (mem) { ea = idx ? (uint16_t)(xy + (int8_t)fetchNR()) : HL(); z80.wz = ea; }
    uint8_t v;
    if (s == 6) v = mem_read(ea);
    else if (idx && !mem && s == 4) v = xh;
    else if (idx && !mem && s == 5) v = xl;
    else v = *regPtr(s);
    if (d == 6) mem_write(ea, v);
    else if (idx && !mem && d == 4) xh = v;
    else if (idx && !mem && d == 5) xl = v;
    else *regPtr(d) = v;
    t += idx ? tXY[op] : tMain[op];
  } else if (op >= 0x80 && op < 0xC0) {                 // ALU A,r
    int s = op & 7, a = (op >> 3) & 7;
    uint8_t v;
    if (s == 6) { ea = idx ? (uint16_t)(xy + (int8_t)fetchNR()) : HL(); z80.wz = ea; v = mem_read(ea); }
    else if (idx && s == 4) v = xh;
    else if (idx && s == 5) v = xl;
    else v = *regPtr(s);
    switch (a) {
      case 0: add8(v, 0); break;
      case 1: add8(v, z80.f & CF); break;
      case 2: sub8(v, 0, 1); break;
      case 3: sub8(v, z80.f & CF, 1); break;
      case 4: logic8(v, 0); break;
      case 5: logic8(v, 1); break;
      case 6: logic8(v, 2); break;
      default: sub8(v, 0, 0); break;
    }
    t += idx ? tXY[op] : tMain[op];
  } else if (op < 0x40) {
    int y = (op >> 3) & 7, z = op & 7;
    int mem = (z == 4 || z == 5 || z == 6) && y == 6;
    if (mem) { ea = idx ? (uint16_t)(xy + (int8_t)fetchNR()) : HL(); if (idx) z80.wz = ea; }
    switch (z) {
      case 0:
        switch (y) {
          case 0: break;                                                   // NOP
          case 1: { uint8_t a = z80.a, f = z80.f; z80.a = z80.a2; z80.f = z80.f2;
                    z80.a2 = a; z80.f2 = f; } break;                       // EX AF,AF'
          case 2: { int8_t d = (int8_t)fetchNR(); z80.b--;
                    if (z80.b) { z80.pc += d; z80.wz = z80.pc; t += tTaken[op]; } } break;
          case 3: { int8_t d = (int8_t)fetchNR(); z80.pc += d; z80.wz = z80.pc; } break;
          default: { int8_t d = (int8_t)fetchNR();
                     int cc = (y == 4) ? !(z80.f & ZF) : (y == 5) ? (z80.f & ZF)
                            : (y == 6) ? !(z80.f & CF) : (z80.f & CF);
                     if (cc) { z80.pc += d; z80.wz = z80.pc; t += tTaken[op]; } } break;
        } break;
      case 1:
        if (y & 1) {                                                       // ADD HL/IX,rr
          uint16_t v = (y == 1) ? BC() : (y == 3) ? DE()
                     : (y == 5) ? (idx ? (uint16_t)((xh << 8) | xl) : HL()) : z80.sp;
          if (idx) { uint16_t tmp = (xh << 8) | xl; addXY(&tmp, v); xh = tmp >> 8; xl = (uint8_t)tmp; }
          else add16(v);
        } else {                                                           // LD rr,nn
          uint16_t v = fetch16();
          if (y == 0) setBC(v); else if (y == 2) setDE(v);
          else if (y == 4) { if (idx) { xh = v >> 8; xl = (uint8_t)v; } else setHL(v); }
          else z80.sp = v;
        } break;
      case 2:
        switch (y) {
          case 0: mem_write(BC(), z80.a); z80.wz = (uint16_t)((z80.a << 8) | ((BC() + 1) & 0xFF)); break;
          case 1: z80.a = mem_read(BC()); z80.wz = BC() + 1; break;
          case 2: mem_write(DE(), z80.a); z80.wz = (uint16_t)((z80.a << 8) | ((DE() + 1) & 0xFF)); break;
          case 3: z80.a = mem_read(DE()); z80.wz = DE() + 1; break;
          case 4: { uint16_t a = fetch16(); uint16_t v = idx ? (uint16_t)((xh << 8) | xl) : HL();
                    mem_write(a, (uint8_t)v); mem_write((uint16_t)(a + 1), (uint8_t)(v >> 8));
                    z80.wz = a + 1; } break;
          case 5: { uint16_t a = fetch16(); uint16_t v = mem_read(a) | (mem_read((uint16_t)(a + 1)) << 8);
                    if (idx) { xh = v >> 8; xl = (uint8_t)v; } else setHL(v); z80.wz = a + 1; } break;
          case 6: { uint16_t a = fetch16(); mem_write(a, z80.a);
                    z80.wz = (uint16_t)((z80.a << 8) | ((a + 1) & 0xFF)); } break;
          default:{ uint16_t a = fetch16(); z80.a = mem_read(a); z80.wz = a + 1; } break;
        } break;
      case 3:                                                              // INC/DEC rr
        if (y & 1) { if (y == 1) setBC(BC() - 1); else if (y == 3) setDE(DE() - 1);
                     else if (y == 5) { if (idx) { uint16_t v = ((xh << 8) | xl) - 1; xh = v >> 8; xl = (uint8_t)v; }
                                        else setHL(HL() - 1); }
                     else z80.sp--; }
        else { if (y == 0) setBC(BC() + 1); else if (y == 2) setDE(DE() + 1);
               else if (y == 4) { if (idx) { uint16_t v = ((xh << 8) | xl) + 1; xh = v >> 8; xl = (uint8_t)v; }
                                  else setHL(HL() + 1); }
               else z80.sp++; }
        break;
      case 4: case 5: {                                                    // INC/DEC r
        uint8_t v; int isInc = (z == 4);
        if (y == 6) v = mem_read(ea);
        else if (idx && y == 4) v = xh;
        else if (idx && y == 5) v = xl;
        else v = *regPtr(y);
        v = isInc ? inc8(v) : dec8(v);
        if (y == 6) mem_write(ea, v);
        else if (idx && y == 4) xh = v;
        else if (idx && y == 5) xl = v;
        else *regPtr(y) = v;
      } break;
      case 6: {                                                            // LD r,n
        uint8_t v = fetchNR();
        if (y == 6) mem_write(ea, v);
        else if (idx && y == 4) xh = v;
        else if (idx && y == 5) xl = v;
        else *regPtr(y) = v;
      } break;
      default:
        switch (y) {
          case 0: case 1: case 2: case 3: rotA(y); break;
          case 4: setAF(daaTab[(z80.a << 3) | ((z80.f & CF) ? 1 : 0) | ((z80.f & NF) ? 2 : 0)
                              | ((z80.f & HF) ? 4 : 0)]); break;
          case 5: z80.a ^= 0xFF;                                           // CPL
                  z80.f = (z80.f & (SF|ZF|VF|CF)) | HF | NF | (z80.a & (XF|YF)); break;
          case 6: z80.f = (z80.f & (SF|ZF|VF)) | CF | (z80.a & (XF|YF)); break;   // SCF
          default: { int c = z80.f & CF;                                   // CCF
                     z80.f = (z80.f & (SF|ZF|VF)) | (c ? HF : 0) | (c ? 0 : CF) | (z80.a & (XF|YF)); } break;
        } break;
    }
    t += idx ? tXY[op] : tMain[op];
  } else {
    switch (op) {
      case 0xC6: add8(fetchNR(), 0); break;
      case 0xCE: add8(fetchNR(), z80.f & CF); break;
      case 0xD6: sub8(fetchNR(), 0, 1); break;
      case 0xDE: sub8(fetchNR(), z80.f & CF, 1); break;
      case 0xE6: logic8(fetchNR(), 0); break;
      case 0xEE: logic8(fetchNR(), 1); break;
      case 0xF6: logic8(fetchNR(), 2); break;
      case 0xFE: sub8(fetchNR(), 0, 0); break;
      case 0xC3: { uint16_t a = fetch16(); z80.pc = a; z80.wz = a; } break;
      case 0xC2: case 0xCA: case 0xD2: case 0xDA: case 0xE2: case 0xEA: case 0xF2: case 0xFA: {
        uint16_t a = fetch16(); z80.wz = a;
        int y = (op >> 3) & 7;   // 0 NZ 1 Z 2 NC 3 C 4 PO 5 PE 6 P 7 M
        int cc = (y == 0) ? !(z80.f & ZF) : (y == 1) ? (z80.f & ZF) : (y == 2) ? !(z80.f & CF) : (y == 3) ? (z80.f & CF)
               : (y == 4) ? !(z80.f & VF) : (y == 5) ? (z80.f & VF) : (y == 6) ? !(z80.f & SF) : (z80.f & SF);
        if (cc) z80.pc = a;
      } break;
      case 0xCD: { uint16_t a = fetch16(); push16(z80.pc); z80.pc = a; z80.wz = a; } break;
      case 0xC4: case 0xCC: case 0xD4: case 0xDC: case 0xE4: case 0xEC: case 0xF4: case 0xFC: {
        uint16_t a = fetch16(); z80.wz = a;
        int y = (op >> 3) & 7;
        int cc = (y == 0) ? !(z80.f & ZF) : (y == 1) ? (z80.f & ZF) : (y == 2) ? !(z80.f & CF) : (y == 3) ? (z80.f & CF)
               : (y == 4) ? !(z80.f & VF) : (y == 5) ? (z80.f & VF) : (y == 6) ? !(z80.f & SF) : (z80.f & SF);
        if (cc) { push16(z80.pc); z80.pc = a; t += tTaken[op]; }
      } break;
      case 0xC9: z80.pc = pop16(); z80.wz = z80.pc; break;
      case 0xC0: case 0xC8: case 0xD0: case 0xD8: case 0xE0: case 0xE8: case 0xF0: case 0xF8: {
        int y = (op >> 3) & 7;
        int cc = (y == 0) ? !(z80.f & ZF) : (y == 1) ? (z80.f & ZF) : (y == 2) ? !(z80.f & CF) : (y == 3) ? (z80.f & CF)
               : (y == 4) ? !(z80.f & VF) : (y == 5) ? (z80.f & VF) : (y == 6) ? !(z80.f & SF) : (z80.f & SF);
        if (cc) { z80.pc = pop16(); z80.wz = z80.pc; t += tTaken[op]; }
      } break;
      case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF:
        push16(z80.pc); z80.pc = op & 0x38; z80.wz = z80.pc; break;
      case 0xC1: setBC(pop16()); break;
      case 0xD1: setDE(pop16()); break;
      case 0xE1: { uint16_t v = pop16(); if (idx) { xh = v >> 8; xl = (uint8_t)v; } else setHL(v); } break;
      case 0xF1: setAF(pop16()); break;
      case 0xC5: push16(BC()); break;
      case 0xD5: push16(DE()); break;
      case 0xE5: push16(idx ? (uint16_t)((xh << 8) | xl) : HL()); break;
      case 0xF5: push16(AF()); break;
      case 0xD3: { uint8_t p = fetchNR(); cv_out(p, z80.a);
                   z80.wz = (uint16_t)((z80.a << 8) | ((p + 1) & 0xFF)); } break;
      case 0xDB: { uint8_t p = fetchNR(); z80.a = cv_in(p);
                   z80.wz = (uint16_t)((z80.a << 8) | (p + 1)); } break;
      case 0xD9: { uint8_t t8;
        t8 = z80.b; z80.b = z80.b2; z80.b2 = t8; t8 = z80.c; z80.c = z80.c2; z80.c2 = t8;
        t8 = z80.d; z80.d = z80.d2; z80.d2 = t8; t8 = z80.e; z80.e = z80.e2; z80.e2 = t8;
        t8 = z80.h; z80.h = z80.h2; z80.h2 = t8; t8 = z80.l; z80.l = z80.l2; z80.l2 = t8; } break;
      case 0xE3: { uint16_t v = mem_read(z80.sp) | (mem_read((uint16_t)(z80.sp + 1)) << 8);
                   uint16_t o = idx ? (uint16_t)((xh << 8) | xl) : HL();
                   mem_write(z80.sp, (uint8_t)o); mem_write((uint16_t)(z80.sp + 1), (uint8_t)(o >> 8));
                   if (idx) { xh = v >> 8; xl = (uint8_t)v; } else setHL(v); z80.wz = v; } break;
      case 0xE9: z80.pc = idx ? (uint16_t)((xh << 8) | xl) : HL(); break;
      case 0xEB: { uint8_t t8 = z80.h; z80.h = z80.d; z80.d = t8;
                   t8 = z80.l; z80.l = z80.e; z80.e = t8; } break;
      case 0xF3: z80.iff1 = z80.iff2 = 0; break;
      case 0xFB: z80.iff1 = z80.iff2 = 1; z80.eiDelay = 1; break;
      case 0xF9: z80.sp = idx ? (uint16_t)((xh << 8) | xl) : HL(); break;
      default: break;
    }
    t += idx ? tXY[op] : tMain[op];
  }
  if (idx == 1) z80.ix = (uint16_t)((xh << 8) | xl);
  else if (idx == 2) z80.iy = (uint16_t)((xh << 8) | xl);
  return t;
}