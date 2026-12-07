/* ColecoUI.h : browser giochi, menu di pausa, tastierino virtuale 
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 */
#pragma once
#include <stdint.h>
enum MenuAction { MA_RESUME, MA_KEYPAD, MA_RESET, MA_EXIT };
void uiMessage(const char* l1, const char* l2 = nullptr, uint16_t color = 0xFFFF);
int  uiBrowser(bool sdOk, bool flashOk);
int  uiPauseMenu();
int  uiKeypad();                       // 0..11 (10='*', 11='#') o -1