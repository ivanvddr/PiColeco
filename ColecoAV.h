/* ColecoAV.h : video (core1, DMA) e audio (I2S bloccante = pacing del frame) 
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 */
#pragma once
#include <TFT_eSPI.h>
#include <stdint.h>
extern TFT_eSPI tft;

void avInit();
void avCore1Loop();
void videoStart();
void videoStop();
uint8_t* videoAcquire(int &idx);
void videoPublish(int idx, uint8_t border);
void audioWrite(const int16_t* mono);