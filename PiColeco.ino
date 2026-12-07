/*
 * PiColeco - ColecoVision emulator for Raspberry Pi Pico (RP2040)
 * Copyright (C) 2026 Ivan Vettori - GPLv3
 *
 * Board "Raspberry Pi Pico" (Earle Philhower core), CPU 300 MHz,
 * Flash 2MB (FS 1MB LittleFS), Optimize -O3. Librerie: TFT_eSPI + built-in.
 *
 * core0 : Z80 + TMS9918A + SN76489, input, UI, audio I2S bloccante
 * core1 : conversione 256x192 -> RGB565 e blit SPI/DMA a bande
 * Pacing: la coda DMA I2S e' il clock master (736 campioni = 1 frame NTSC)
 */
#include <Arduino.h>
#include "config.h"
#include "coleco.h"
#include "ColecoAV.h"
#include "ColecoPad.h"
#include "ColecoLoader.h"
#include "ColecoUI.h"
#ifdef ARDUINO_ARCH_RP2040
  #include <pico/stdlib.h>
  #include <hardware/vreg.h>
  #include <hardware/clocks.h>
#endif

static bool sdOk, flashOk;
static volatile bool coreGo = false;
static uint8_t keyRaw = 0x0F; static int keyFrames = 0;

static void overclock() {
#if defined(ARDUINO_ARCH_RP2040) && OVERCLOCK_KHZ
  vreg_set_voltage(VREG_VOLTAGE_1_30);
  sleep_ms(10);
  set_sys_clock_khz(OVERCLOCK_KHZ, true);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS,
                  OVERCLOCK_KHZ * 1000u, OVERCLOCK_KHZ * 1000u);
#endif
}

void setup() {
  overclock();
  Serial.begin(115200);
  padInit();
  tft.init(); tft.setRotation(TFT_ROTATION); tft.setSwapBytes(false); tft.fillScreen(TFT_BLACK);
  avInit();
  machine_init();
  storageInit(sdOk, flashOk);
  if (!loaderBios(sdOk, flashOk)) {
    uiMessage("BIOS mancante", loaderError(), TFT_RED);
    while (true) delay(1000);                       // serve coleco.rom (OS-7, 8192 byte)
  }
  scanRoms(sdOk, flashOk);
  coreGo = true;
}

void setup1() { while (!coreGo) delay(1); }
void loop1()  { avCore1Loop(); }

static bool startGame(int idx) {
  uiMessage("Caricamento...", romList[idx].name);
  if (!loaderCart(romList[idx])) { uiMessage("Errore", loaderError(), TFT_RED); delay(2500); return false; }
  machine_reset();
  Serial.printf("[mem] free heap %u bytes\n", (unsigned)rp2040.getFreeHeap());
  tft.fillScreen(TFT_BLACK);
  keyFrames = 0; keyRaw = 0x0F;
  videoStart();
  return true;
}

static void runGame() {
  static Buttons prev;
  uint32_t frames = 0, t0 = millis(), emuUs = 0;
  for (;;) {
    Buttons b; padRead(b);
    bool menu = b.menu && !prev.menu, kp = b.center && !prev.center;
    bool quick = b.c && !prev.c;
    prev = b;
    if (menu || kp) {
      videoStop();                                  // core1 lascia il TFT
      int act = kp ? MA_KEYPAD : uiPauseMenu();
      if (act == MA_KEYPAD) { int k = uiKeypad(); if (k >= 0) { keyRaw = KEYPAD_CODE[k]; keyFrames = QUICKKEY_FRAMES; } }
      else if (act == MA_RESET) machine_reset();
      else if (act == MA_EXIT) return;
      tft.fillScreen(TFT_BLACK);
      padRead(prev);
      videoStart();
      continue;
    }
    if (quick) { keyRaw = KEYPAD_CODE[0]; keyFrames = QUICKKEY_FRAMES; }   // tasto "1"

    cv_joy[0] = padJoy(b);
    cv_key[0] = keyFrames > 0 ? keyRaw : 0x0F;
    if (keyFrames > 0) keyFrames--;
    cv_joy[1] = 0xFF; cv_key[1] = 0x0F;             // pad 2 non collegato

    int idx; vdp_fb = videoAcquire(idx);
    uint32_t s = micros();
    machine_runFrame();
    emuUs += micros() - s;
    videoPublish(idx, vdp_border());
    audioWrite(psg_buffer());                       // blocca: pacing in tempo reale

    if (++frames == 300) {
      Serial.printf("fps %.2f  emu %lu us/frame  pc=%04X sp=%04X halt=%u nmi=%u\n",
                    300000.0f / (millis() - t0), emuUs / 300,
                    z80.pc, z80.sp, z80.halted, z80.nmi);
      frames = 0; emuUs = 0; t0 = millis();
    }
  }
}

void loop() {
  int idx = uiBrowser(sdOk, flashOk);
  if (startGame(idx)) { runGame(); scanRoms(sdOk, flashOk); }
}