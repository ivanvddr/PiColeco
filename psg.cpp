/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * psg.cpp : SN76489AN - 3 tone + noise, LFSR 15 bit (tap 0/1 -> bit14),
 *           attenuazione 2 dB/step, clock/16, resample 44100 con box filter.
 *           Ogni scrittura e' applicata al ciclo CPU esatto (psg_run).
 */
#include "coleco.h"
#include <string.h>

static const int16_t volTab[16] = {
  4096,3254,2584,2053,1631,1295,1029,821,649,516,410,325,258,205,163,0
};
#define SAMP_STEP ((uint32_t)(((uint64_t)CYCLES_PER_FRAME << 16) / SAMPLES_PER_FRAME))

typedef struct {
  uint8_t  latch, vol[4], noise;
  uint16_t tone[3], lfsr;
  int      count[4], out[4];
  uint32_t tickCarry, sampAcc;
  int32_t  sum, dc; uint32_t n;
  int      idx, last;
  int16_t  buf[SAMPLES_PER_FRAME];
} PSG;
static PSG p;

void psg_reset(void) {
  memset(&p, 0, sizeof(p));
  p.vol[0] = p.vol[1] = p.vol[2] = p.vol[3] = 15;
  p.lfsr = 0x4000;
  for (int i = 0; i < 4; i++) p.count[i] = 1;
}
const int16_t* psg_buffer(void) { return p.buf; }

void psg_write(uint8_t v) {
  int ch;
  if (v & 0x80) { p.latch = (v >> 4) & 7; ch = p.latch >> 1; }
  else ch = p.latch >> 1;
  if (p.latch & 1) { p.vol[ch] = v & 15; return; }        // data byte: aggiorna anche il volume
  if (ch == 3) { p.noise = v & 7; p.lfsr = 0x4000; }      // scrive noise -> reset LFSR
  else if (v & 0x80) p.tone[ch] = (uint16_t)((p.tone[ch] & 0x3F0) | (v & 15));
  else p.tone[ch] = (uint16_t)((p.tone[ch] & 0x00F) | ((v & 0x3F) << 4));
}

static inline void emit(int x) {
  p.dc += (x - p.dc) >> 8;                                // DC blocker
  int32_t y = x - p.dc;
  if (y > 32767) y = 32767; if (y < -32768) y = -32768;
  if (p.idx < SAMPLES_PER_FRAME) p.buf[p.idx++] = (int16_t)y;
  p.last = x;
}
static inline void tick(void) {
  for (int c = 0; c < 3; c++)
    if (--p.count[c] <= 0) {
      p.count[c] = p.tone[c] > 1 ? p.tone[c] : 1;
      p.out[c]   = p.tone[c] > 1 ? (p.out[c] ^ 1) : 1;    // periodo 0/1 = DC (usato per il PCM)
    }
  if (--p.count[3] <= 0) {
    int nf = p.noise & 3;
    p.count[3] = nf == 0 ? 0x10 : nf == 1 ? 0x20 : nf == 2 ? 0x40 : (p.tone[2] > 1 ? p.tone[2] : 1);
    p.out[3] ^= 1;
    if (p.out[3]) {                                       // shift solo sul fronte 0->1
      int fb = (p.noise & 4) ? ((p.lfsr & 1) ^ ((p.lfsr >> 1) & 1)) : (p.lfsr & 1);
      p.lfsr = (uint16_t)((p.lfsr >> 1) | (fb << 14));
    }
  }
}
void psg_beginFrame(void) { p.idx = 0; p.sum = 0; p.n = 0; }

void HOT(psg_run)(uint32_t cycles) {
  p.tickCarry += cycles;
  while (p.tickCarry >= 16) {                             // clock PSG = CPU/16
    p.tickCarry -= 16;
    tick();
    int s = 0;
    for (int c = 0; c < 3; c++) if (p.out[c]) s += volTab[p.vol[c]];
    if (p.lfsr & 1) s += volTab[p.vol[3]];
    p.sum += s; p.n++;
    p.sampAcc += (16u << 16);
    while (p.sampAcc >= SAMP_STEP) {                      // media dei tick = antialias
      p.sampAcc -= SAMP_STEP;
      emit(p.n ? (int)(p.sum / (int32_t)p.n) : s);
      p.sum = 0; p.n = 0;
    }
  }
}
void psg_endFrame(void) { while (p.idx < SAMPLES_PER_FRAME) emit(p.last); }