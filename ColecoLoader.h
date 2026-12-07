/* ColecoLoader.h : storage (SD + LittleFS), BIOS OS-7 e cartucce .col 
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 */
#pragma once
#include <FS.h>
#include "config.h"
struct RomEntry { char name[48]; uint8_t src; };     // src 0 = SD, 1 = flash
extern RomEntry romList[MAX_ROMS];
extern int romCount;
void   storageInit(bool &sdOk, bool &flashOk);
fs::FS& storageFs(uint8_t src);
bool   loaderBios(bool sdOk, bool flashOk);
void   scanRoms(bool sdOk, bool flashOk);
bool   loaderCart(const RomEntry &e);
const char* loaderError();