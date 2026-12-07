/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * ColecoAV.cpp : 2 framebuffer 8 bit + conversione a bande su core1 + I2S
 */
#include <Arduino.h>
#include <I2S.h>
#include <pico/mutex.h>
#include "ColecoAV.h"
#include "coleco.h"

TFT_eSPI tft;
static I2S i2s(OUTPUT);

static uint8_t  fbuf[2][SCREEN_W * SCREEN_H];
static uint16_t pal565[16], palRaw[16];
static uint16_t bandBuf[2][SCREEN_W * 16] __attribute__((aligned(4)));

static mutex_t vMtx;
static volatile int vLatest = -1, vShowing = -1;
static volatile uint32_t vSeq = 0, vShown = 0;
static volatile uint8_t vBorder = 0, vMode = 0, vBusy = 0;
static uint8_t lastBar = 0xFF;

void avInit() {
  for (int i = 0; i < 16; i++) {
    uint32_t c = cv_palette[i];
    uint16_t v = tft.color565(c >> 16, (c >> 8) & 255, c & 255);
    palRaw[i] = v; pal565[i] = (uint16_t)((v >> 8) | (v << 8));
  }
  mutex_init(&vMtx);
#if VIDEO_USE_DMA
  tft.initDMA();
#endif
#if AUDIO_ENABLED
  i2s.setBCLK(PIN_I2S_BCLK);
  i2s.setDATA(PIN_I2S_DIN);
  i2s.setBitsPerSample(16);
  i2s.setBuffers(6, 368);                 // ~3 frame di latenza
  i2s.begin(AUDIO_RATE);
#endif
}

void videoStart() { lastBar = 0xFF; vLatest = vShowing = -1; vSeq = vShown = 0; __sync_synchronize(); vMode = 1; }
void videoStop()  { vMode = 0; __sync_synchronize(); while (vBusy) delay(1); }

uint8_t* videoAcquire(int &idx) {
  mutex_enter_blocking(&vMtx);
  idx = (vShowing == 0) ? 1 : 0;
  mutex_exit(&vMtx);
  return fbuf[idx];
}
void videoPublish(int idx, uint8_t border) {
  mutex_enter_blocking(&vMtx);
  vLatest = idx; vBorder = border; vSeq++;
  mutex_exit(&vMtx);
}

static void HOT(pushFrame)(const uint8_t* fb, uint8_t border) {
#if VIDEO_BORDER
  if (border != lastBar) {
    lastBar = border;
    uint16_t c = palRaw[border & 15];
    tft.fillRect(0, 0, TFT_W, OFF_Y, c);
    tft.fillRect(0, TFT_H - OFF_Y, TFT_W, OFF_Y, c);
    tft.fillRect(0, OFF_Y, OFF_X, SCREEN_H, c);
    tft.fillRect(TFT_W - OFF_X, OFF_Y, OFF_X, SCREEN_H, c);
  }
#else
  (void)border;
#endif
  tft.startWrite();
  for (int band = 0; band < SCREEN_H / 16; band++) {
    uint16_t* out = bandBuf[band & 1];
    for (int r = 0; r < 16; r++) {
      const uint8_t* src = fb + (band * 16 + r) * SCREEN_W;
      uint16_t* d = out + r * SCREEN_W;
      for (int x = 0; x < SCREEN_W; x++) d[x] = pal565[src[x] & 15];
    }
#if VIDEO_USE_DMA
    tft.dmaWait();
    tft.pushImageDMA(OFF_X, OFF_Y + band * 16, SCREEN_W, 16, out);
#else
    tft.pushImage(OFF_X, OFF_Y + band * 16, SCREEN_W, 16, out);
#endif
  }
#if VIDEO_USE_DMA
  tft.dmaWait();
#endif
  tft.endWrite();
}

void HOT(avCore1Loop)() {
  if (vMode != 1) { delay(2); return; }
  vBusy = 1; __sync_synchronize();
  if (vMode == 1) {
    int idx = -1; uint8_t border = 0;
    mutex_enter_blocking(&vMtx);
    if (vSeq != vShown) { vShown = vSeq; vShowing = vLatest; idx = vShowing; border = vBorder; }
    mutex_exit(&vMtx);
    if (idx >= 0) {
      pushFrame(fbuf[idx], border);
      mutex_enter_blocking(&vMtx); vShowing = -1; mutex_exit(&vMtx);
    } else delayMicroseconds(300);
  }
  vBusy = 0;
}

void HOT(audioWrite)(const int16_t* mono) {
#if AUDIO_ENABLED
  static int16_t st[SAMPLES_PER_FRAME * 2];
  for (int i = 0; i < SAMPLES_PER_FRAME; i++) {
    int16_t s = (int16_t)((mono[i] * AUDIO_VOLUME) / 100);
    st[2 * i] = s; st[2 * i + 1] = s;
  }
  const uint8_t* p = (const uint8_t*)st; size_t left = sizeof(st);
  while (left) { size_t n = i2s.write(p, left); p += n; left -= n; if (!n) delayMicroseconds(100); }
#else
  static uint32_t next = 0;
  uint32_t period = 1000000ull * SAMPLES_PER_FRAME / AUDIO_RATE;
  if (!next) next = micros();
  next += period;
  while ((int32_t)(micros() - next) < 0) {}
#endif
}