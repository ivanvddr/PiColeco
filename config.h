/*
 * PiColeco - ColecoVision emulator for Raspberry Pi Pico (RP2040)
 * Copyright (C) 2026 Ivan Vettori - GPLv3
 * config.h : pin map e costanti globali (stesso cablaggio di PiInty)
 */
#pragma once

// ---- Overclock -------------------------------------------------------------
#define OVERCLOCK_KHZ       300000     // VREG 1.30V + clk_peri riallineato

// ---- Display: pin in User_Setup.h (TFT_eSPI) -------------------------------
//   SCK GP18, MOSI GP19, MISO GP16 (unused), CS GP17, DC GP20, RST GP21
//   SPI_FREQUENCY 62500000  (serve: 256*192*2 byte = 12.6 ms/frame)
#define TFT_ROTATION        1
#define VIDEO_USE_DMA       1
#define VIDEO_BORDER        1          // bordo col colore di backdrop del VDP

// ---- SD card (SPI1) --------------------------------------------------------
#define PIN_SD_SCK          10
#define PIN_SD_MOSI         11
#define PIN_SD_MISO         12
#define PIN_SD_CS           13

// ---- I2S -> MAX98357A (LRCLK = BCLK+1 = GP27) ------------------------------
#define PIN_I2S_DIN         28
#define PIN_I2S_BCLK        26
#define AUDIO_ENABLED       1          // 0 = pacing con micros()
#define AUDIO_VOLUME        70         // %

// ---- Controller (attivi bassi, pull-up interni) ----------------------------
#define PIN_UP              2
#define PIN_DOWN            3
#define PIN_LEFT            4
#define PIN_RIGHT           5
#define PIN_CENTER          6          // in game: tastierino virtuale
#define PIN_BTN_A           7          // fuoco sinistro (bit4)
#define PIN_BTN_B           8          // fuoco destro   (bit5)
#define PIN_BTN_C           9          // tasto rapido keypad "1"
#define PIN_MENU            14
#define QUICKKEY_FRAMES     8

// ---- Timing ColecoVision NTSC ----------------------------------------------
#define CPU_HZ              3579545u
#define CYCLES_PER_LINE     228        // 3.579545 MHz / 15.699 kHz
#define LINES_PER_FRAME     262
#define CYCLES_PER_FRAME    (CYCLES_PER_LINE * LINES_PER_FRAME)   // 59736
#define AUDIO_RATE          44100
#define SAMPLES_PER_FRAME   736        // 44100 / 59.9227 = 735.96
#define PSG_WAITSTATES      32         // il SN76489 richiede ~9 us fra due scritture

// ---- Video -----------------------------------------------------------------
#define SCREEN_W            256
#define SCREEN_H            192
#define TFT_W               320
#define TFT_H               240
#define OFF_X               ((TFT_W - SCREEN_W) / 2)   // 32
#define OFF_Y               ((TFT_H - SCREEN_H) / 2)   // 24

#define ROM_DIR             "/coleco"
#define MAX_ROMS            160