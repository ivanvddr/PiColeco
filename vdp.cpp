/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * vdp.cpp : TMS9918A/TMS9928A - Graphic I, Graphic II, Text, Multicolor + sprite
 *           rendering scanline-by-scanline, interrupt su NMI a fine linea 191
 */
#include "coleco.h"
#include <string.h>

const uint32_t cv_palette[16] = {
  0x000000,0x000000,0x21C842,0x5EDC78,0x5455ED,0x7D76FC,0xD4524D,0x42EBF5,
  0xFC5554,0xFF7978,0xD4C154,0xE6CE80,0x21B03B,0xC95BBA,0xCCCCCC,0xFFFFFF
};

typedef struct {
  uint8_t  vram[0x4000];
  uint8_t  reg[8];
  uint8_t  status, first, wbuf, readBuf;
  uint16_t addr;
  int      line;
  uint32_t cyc;
} VDP;
static VDP vdp;
uint8_t* vdp_fb = 0;

void vdp_reset(void) {
  memset(vdp.vram, 0, sizeof(vdp.vram)); memset(vdp.reg, 0, 8);
  vdp.status = 0; vdp.first = 0; vdp.addr = 0; vdp.readBuf = 0; vdp.line = 0; vdp.cyc = 0;
}
uint8_t vdp_border(void) { return vdp.reg[7] & 0x0F; }

void vdp_writeData(uint8_t v) {
  vdp.first = 0;
  vdp.vram[vdp.addr] = v;
  vdp.addr = (uint16_t)((vdp.addr + 1) & 0x3FFF);
  vdp.readBuf = vdp.vram[vdp.addr];
}
void vdp_writeCtrl(uint8_t v) {
  if (!vdp.first) { vdp.wbuf = v; vdp.first = 1; return; }
  vdp.first = 0;
  vdp.addr = (uint16_t)(((v & 0x3F) << 8) | vdp.wbuf);
  if (v & 0x80) { vdp.reg[v & 7] = vdp.wbuf; return; }
  if (!(v & 0x40)) {                                  // indirizzo di lettura: read-ahead
    vdp.readBuf = vdp.vram[vdp.addr];
    vdp.addr = (uint16_t)((vdp.addr + 1) & 0x3FFF);
  }
}
uint8_t vdp_readData(void) {
  uint8_t v = vdp.readBuf;
  vdp.first = 0;
  vdp.readBuf = vdp.vram[vdp.addr];
  vdp.addr = (uint16_t)((vdp.addr + 1) & 0x3FFF);
  return v;
}
uint8_t vdp_readStatus(void) {
  uint8_t s = vdp.status;
  vdp.status &= 0x1F;                                 // azzera F, 5S, C
  vdp.first = 0;
  return s;
}

static void HOT(renderLine)(int y) {
  uint8_t* out = vdp_fb + y * SCREEN_W;
  const uint8_t r0 = vdp.reg[0], r1 = vdp.reg[1];
  const uint8_t back = vdp.reg[7] & 0x0F;
  if (!(r1 & 0x40)) { memset(out, back, SCREEN_W); return; }

  const uint16_t nameBase = (uint16_t)((vdp.reg[2] & 0x0F) << 10);
  const int mode = (r1 & 0x10) ? 1 : (r1 & 0x08) ? 3 : (r0 & 0x02) ? 2 : 0;

  if (mode == 1) {                                    // TEXT 40x24 (6x8, niente sprite)
    uint8_t fg = vdp.reg[7] >> 4, bg = back;
    if (!fg) fg = back;
    memset(out, back, SCREEN_W);
    const uint16_t patBase = (uint16_t)((vdp.reg[4] & 7) << 11);
    int row = y & 7;
    for (int c = 0; c < 40; c++) {
      uint8_t n = vdp.vram[(uint16_t)((nameBase + (y >> 3) * 40 + c) & 0x3FFF)];
      uint8_t p = vdp.vram[(uint16_t)((patBase + n * 8 + row) & 0x3FFF)];
      uint8_t* d = out + 8 + c * 6;
      for (int b = 0; b < 6; b++) d[b] = (p & (0x80 >> b)) ? fg : bg;
    }
    return;
  }
  if (mode == 3) {                                    // MULTICOLOR 64x48 celle 4x4
    const uint16_t patBase = (uint16_t)((vdp.reg[4] & 7) << 11);
    for (int c = 0; c < 32; c++) {
      uint8_t n = vdp.vram[(uint16_t)((nameBase + (y >> 3) * 32 + c) & 0x3FFF)];
      uint8_t p = vdp.vram[(uint16_t)((patBase + n * 8 + ((y >> 2) & 7)) & 0x3FFF)];
      uint8_t hi = p >> 4, lo = p & 15;
      uint8_t* d = out + c * 8;
      for (int b = 0; b < 8; b++) d[b] = (b & 4) ? (lo ? lo : back) : (hi ? hi : back);
    }
  } else {                                            // GRAPHIC I / II
    const uint16_t patBase = (uint16_t)((vdp.reg[4] & 7) << 11);
    const uint16_t colBase = (uint16_t)(vdp.reg[3] << 6);
    const uint16_t patMask = (uint16_t)(((vdp.reg[4] & 3) << 11) | 0x7FF);
    const uint16_t colMask = (uint16_t)(((vdp.reg[3] & 0x7F) << 6) | 0x3F);
    const uint16_t pb2 = (uint16_t)((vdp.reg[4] & 4) << 11);
    const uint16_t cb2 = (uint16_t)((vdp.reg[3] & 0x80) << 6);
    const int row = y & 7, third = y >> 6;
    for (int c = 0; c < 32; c++) {
      uint8_t n = vdp.vram[(uint16_t)((nameBase + (y >> 3) * 32 + c) & 0x3FFF)];
      uint8_t p, ct;
      if (mode == 0) {
        p  = vdp.vram[(uint16_t)((patBase + n * 8 + row) & 0x3FFF)];
        ct = vdp.vram[(uint16_t)((colBase + (n >> 3)) & 0x3FFF)];
      } else {
        uint16_t off = (uint16_t)((((third << 8) | n) << 3) | row);
        p  = vdp.vram[(uint16_t)(pb2 | (off & patMask))];
        ct = vdp.vram[(uint16_t)(cb2 | (off & colMask))];
      }
      uint8_t fg = ct >> 4, bg = ct & 15;
      if (!fg) fg = back;
      if (!bg) bg = back;
      uint8_t* d = out + c * 8;
      for (int b = 0; b < 8; b++) d[b] = (p & (0x80 >> b)) ? fg : bg;
    }
  }

  // ---------------- sprite ----------------
  const uint16_t satBase = (uint16_t)((vdp.reg[5] & 0x7F) << 7);
  const uint16_t spgBase = (uint16_t)((vdp.reg[6] & 7) << 11);
  const int size = (r1 & 0x02) ? 16 : 8;
  const int mag  = (r1 & 0x01) ? 2 : 1;
  const int h    = size * mag;
  int n = 0, fifth = -1;
  uint32_t bits[4]; int sx[4]; uint8_t sc[4];
  uint32_t occ[8]; memset(occ, 0, sizeof(occ));
  int collision = 0;

  for (int s = 0; s < 32; s++) {
    uint16_t a = (uint16_t)(satBase + s * 4);
    uint8_t sy = vdp.vram[a];
    if (sy == 0xD0) break;                            // terminatore tabella
    int top = sy + 1, dy = y - top;
    if (dy < 0 || dy >= h) continue;
    int x = vdp.vram[(uint16_t)(a + 1)];
    uint8_t cn = vdp.vram[(uint16_t)(a + 2)];
    uint8_t cl = vdp.vram[(uint16_t)(a + 3)];
    if (cl & 0x80) x -= 32;                           // early clock
    int rr = (mag == 2) ? (dy >> 1) : dy;
    uint32_t m;
    if (size == 8) m = vdp.vram[(uint16_t)((spgBase + cn * 8 + rr) & 0x3FFF)];
    else {
      int b0 = cn & 0xFE, q = (rr >= 8) ? 1 : 0;
      uint8_t pl = vdp.vram[(uint16_t)((spgBase + (b0 + q) * 8 + (rr & 7)) & 0x3FFF)];
      uint8_t pr = vdp.vram[(uint16_t)((spgBase + (b0 + q + 2) * 8 + (rr & 7)) & 0x3FFF)];
      m = (uint32_t)((pl << 8) | pr);
    }
    int w = size;
    if (mag == 2) {                                   // zoom x2: duplica ogni bit
      uint32_t e = 0;
      for (int b = 0; b < w; b++) if (m & (1u << (w - 1 - b))) e |= 3u << (2 * (w - 1 - b));
      m = e; w *= 2;
    }
    for (int b = 0; b < w; b++) {                     // collision su tutti gli sprite di riga
      if (!(m & (1u << (w - 1 - b)))) continue;
      int px = x + b;
      if (px < 0 || px >= SCREEN_W) continue;
      if (occ[px >> 5] & (1u << (px & 31))) collision = 1;
      occ[px >> 5] |= 1u << (px & 31);
    }
    if (n < 4) { bits[n] = m; sx[n] = x; sc[n] = cl & 15; n++; }
    else if (fifth < 0) fifth = s;
  }
  if (fifth >= 0 && !(vdp.status & 0x40)) vdp.status = (uint8_t)((vdp.status & 0xA0) | 0x40 | fifth);
  if (collision) vdp.status |= 0x20;

  for (int i = n - 1; i >= 0; i--) {                  // indice minore = priorita' maggiore
    if (!sc[i]) continue;
    int w = h;
    for (int b = 0; b < w; b++) {
      if (!(bits[i] & (1u << (w - 1 - b)))) continue;
      int px = sx[i] + b;
      if (px >= 0 && px < SCREEN_W) out[px] = sc[i];
    }
  }
}

void HOT(vdp_tick)(int cycles) {
  vdp.cyc += (uint32_t)cycles;
  while (vdp.cyc >= CYCLES_PER_LINE) {
    vdp.cyc -= CYCLES_PER_LINE;
    if (vdp.line < SCREEN_H && vdp_fb) renderLine(vdp.line);
    vdp.line++;
    if (vdp.line == SCREEN_H) {                       // inizio VBLANK
      vdp.status |= 0x80;
      if (vdp.reg[1] & 0x20) z80.nmi = 1;
    }
    if (vdp.line >= LINES_PER_FRAME) vdp.line = 0;
  }
}