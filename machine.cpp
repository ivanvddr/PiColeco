/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * machine.cpp : mappa memoria, porte I/O, controller, loop di frame
 *
 *  IN  $BE = VRAM data      IN  $BF = VDP status
 *  OUT $BE = VRAM data      OUT $BF = VDP addr/registro
 *  OUT $80-$9F = seleziona segmento keypad + fuoco destro
 *  OUT $C0-$DF = seleziona segmento joystick + fuoco sinistro
 *  IN  $E0-$FF = controller (bit1: 0 = pad1, 1 = pad2)
 *  OUT $E0-$FF = PSG (con 32 T-states di wait, come l'hardware)
 */
#include "coleco.h"
#include <string.h>

uint8_t  cv_bios[0x2000], cv_ram[0x400], cv_cart[0x8000];
uint32_t cv_cartMask = 0x7FFF, cv_ioWait = 0;
uint8_t  cv_joy[2] = {0xFF,0xFF}, cv_key[2] = {0x0F,0x0F};
static uint8_t  seg = 0;
static uint32_t frameCarry = 0;

void machine_init(void) { z80_initTables(); memset(cv_ram, 0, sizeof(cv_ram)); }

void machine_reset(void) {
  z80_reset(); vdp_reset(); psg_reset();
  memset(cv_ram, 0, sizeof(cv_ram));
  seg = 0; frameCarry = 0; cv_ioWait = 0;
  cv_joy[0] = cv_joy[1] = 0xFF; cv_key[0] = cv_key[1] = 0x0F;
}

bool machine_loadCart(const uint8_t* d, uint32_t size) {
  if (!size || size > 0x8000) return false;           // >32K = MegaCart, non supportata
  if (size == 0x6000) {                               // 24K: mirror degli ultimi 8K in E000-FFFF
    if (d != cv_cart) memcpy(cv_cart, d, 0x6000);
    memcpy(cv_cart + 0x6000, cv_cart + 0x4000, 0x2000);
  } else {
    for (uint32_t off = 0; off < 0x8000; off += size) {
      uint32_t n = size; if (off + n > 0x8000) n = 0x8000 - off;
      if (off) memcpy(cv_cart + off, d, n);
      else if (d != cv_cart) memcpy(cv_cart, d, n);
    }
  }
  cv_cartMask = 0x7FFF;
  return true;
}

uint8_t HOT(cv_in)(uint8_t port) {
  switch (port & 0xE0) {
    case 0xA0: return (port & 1) ? vdp_readStatus() : vdp_readData();
    case 0xE0: {
      int c = (port & 2) >> 1;
      if (seg == 0) return (uint8_t)((cv_key[c] & 0x0F) | ((cv_joy[c] & 0x20) ? 0x70 : 0x30));
      return (uint8_t)((cv_joy[c] & 0x0F) | ((cv_joy[c] & 0x10) ? 0x70 : 0x30));
    }
    default: return 0xFF;
  }
}
void HOT(cv_out)(uint8_t port, uint8_t v) {
  switch (port & 0xE0) {
    case 0x80: seg = 0; break;
    case 0xA0: if (port & 1) vdp_writeCtrl(v); else vdp_writeData(v); break;
    case 0xC0: seg = 1; break;
    case 0xE0: psg_write(v); cv_ioWait += PSG_WAITSTATES; break;
    default: break;
  }
}

void machine_runFrame(void) {
  uint32_t target = CYCLES_PER_FRAME - frameCarry, done = 0;
  psg_beginFrame();
  while (done < target) {
    int t = z80_step();
    if (cv_ioWait) { t += (int)cv_ioWait; cv_ioWait = 0; }
    done += (uint32_t)t;
    vdp_tick(t);
    psg_run((uint32_t)t);
  }
  frameCarry = done - target;                         // riporto: nessuna deriva di timing
  psg_endFrame();
}