/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * ColecoPad.h : switch 5 vie + tasti -> hand controller ColecoVision
 *   joystick attivo basso: b0 UP b1 RIGHT b2 DOWN b3 LEFT b4 fireL b5 fireR
 *   keypad: codice 4 bit attivo basso (tabella ricavata dall'OS-7 DECODER)
 */
#pragma once
#include <Arduino.h>
#include "config.h"

struct Buttons { bool up, down, left, right, center, a, b, c, menu; };

inline void padInit() {
  const uint8_t pins[] = {PIN_UP, PIN_DOWN, PIN_LEFT, PIN_RIGHT, PIN_CENTER,
                          PIN_BTN_A, PIN_BTN_B, PIN_BTN_C, PIN_MENU};
  for (uint8_t p : pins) pinMode(p, INPUT_PULLUP);
}
inline void padRead(Buttons &b) {
  b.up = !digitalRead(PIN_UP);       b.down = !digitalRead(PIN_DOWN);
  b.left = !digitalRead(PIN_LEFT);   b.right = !digitalRead(PIN_RIGHT);
  b.center = !digitalRead(PIN_CENTER);
  b.a = !digitalRead(PIN_BTN_A);     b.b = !digitalRead(PIN_BTN_B);
  b.c = !digitalRead(PIN_BTN_C);     b.menu = !digitalRead(PIN_MENU);
}
inline uint8_t padJoy(const Buttons &b) {
  uint8_t v = 0xFF;
  if (b.up)    v &= ~0x01;
  if (b.right) v &= ~0x02;
  if (b.down)  v &= ~0x04;
  if (b.left)  v &= ~0x08;
  if (b.a)     v &= ~0x10;
  if (b.b)     v &= ~0x20;
  return v;
}
// indice: 0..9 = cifre, 10 = '*', 11 = '#'
static const uint8_t KEYPAD_CODE[12] = {0x0D,0x07,0x0C,0x02,0x03,0x0E,0x05,0x01,0x0B,0x09,0x0A,0x06};
static const char    KEYPAD_LBL[12][3] = {"1","2","3","4","5","6","7","8","9","*","0","#"};