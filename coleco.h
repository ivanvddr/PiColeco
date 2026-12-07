/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * coleco.h : API del core di emulazione (nessuna dipendenza da Arduino)
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "config.h"

#ifdef ARDUINO_ARCH_RP2040
  #include <pico.h>
  #define HOT(f) __not_in_flash_func(f)      // hot path in SRAM, fuori dal XIP
#else
  #define HOT(f) f
#endif

// ---------------- Z80 ----------------
typedef struct {
  uint8_t a,f,b,c,d,e,h,l;
  uint8_t a2,f2,b2,c2,d2,e2,h2,l2;
  uint16_t ix,iy,sp,pc,wz;
  uint8_t i,r,iff1,iff2,im,halted,nmi,irq,eiDelay;
} Z80;
extern Z80 z80;
void z80_initTables(void);
void z80_reset(void);
int  z80_step(void);                       // 1 istruzione, ritorna i T-states

static inline uint16_t BC(void){ return (uint16_t)((z80.b<<8)|z80.c); }
static inline uint16_t DE(void){ return (uint16_t)((z80.d<<8)|z80.e); }
static inline uint16_t HL(void){ return (uint16_t)((z80.h<<8)|z80.l); }
static inline uint16_t AF(void){ return (uint16_t)((z80.a<<8)|z80.f); }
static inline void setBC(uint16_t v){ z80.b=v>>8; z80.c=(uint8_t)v; }
static inline void setDE(uint16_t v){ z80.d=v>>8; z80.e=(uint8_t)v; }
static inline void setHL(uint16_t v){ z80.h=v>>8; z80.l=(uint8_t)v; }
static inline void setAF(uint16_t v){ z80.a=v>>8; z80.f=(uint8_t)v; }

// ---------------- mappa memoria ----------------
// 0000-1FFF BIOS OS-7 | 2000-5FFF expansion | 6000-7FFF 1K RAM mirror | 8000-FFFF cart
extern uint8_t  cv_bios[0x2000];
extern uint8_t  cv_ram[0x400];
extern uint8_t  cv_cart[0x8000];
extern uint32_t cv_cartMask;
extern uint32_t cv_ioWait;

static inline uint8_t mem_read(uint16_t a) {
  if (a >= 0x8000) return cv_cart[(a - 0x8000) & cv_cartMask];
  if (a <  0x2000) return cv_bios[a];
  if (a >= 0x6000) return cv_ram[a & 0x3FF];
  return 0xFF;
}
static inline void mem_write(uint16_t a, uint8_t v) {
  if (a >= 0x6000 && a < 0x8000) cv_ram[a & 0x3FF] = v;
}
uint8_t cv_in(uint8_t port);
void    cv_out(uint8_t port, uint8_t v);

// ---------------- VDP TMS9918A ----------------
extern uint8_t* vdp_fb;                    // 256x192, un indice colore 0..15 per pixel
extern const uint32_t cv_palette[16];
void    vdp_reset(void);
void    vdp_tick(int cycles);
void    vdp_writeData(uint8_t v);          // porta BE
void    vdp_writeCtrl(uint8_t v);          // porta BF
uint8_t vdp_readData(void);
uint8_t vdp_readStatus(void);
uint8_t vdp_border(void);

// ---------------- PSG SN76489AN ----------------
void psg_reset(void);
void psg_write(uint8_t v);                 // porta FF
void psg_beginFrame(void);
void psg_run(uint32_t cycles);
void psg_endFrame(void);
const int16_t* psg_buffer(void);

// ---------------- macchina ----------------
extern uint8_t cv_joy[2];   // attivi bassi: b0 up b1 right b2 down b3 left b4 fireL b5 fireR
extern uint8_t cv_key[2];   // codice keypad attivo basso (0x0F = nessuno)
void machine_init(void);
void machine_reset(void);
void machine_runFrame(void);
bool machine_loadCart(const uint8_t* data, uint32_t size);