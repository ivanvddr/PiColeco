/*
 * PiColeco - Copyright (C) 2026 Ivan Vettori - GPLv3
 * ColecoLoader.cpp
 */
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <strings.h>
#include "ColecoLoader.h"
#include "coleco.h"

RomEntry romList[MAX_ROMS];
int romCount = 0;
static const char* err = "";
static char romDir[2][24] = {ROM_DIR, ROM_DIR};
const char* loaderError() { return err; }

void storageInit(bool &sdOk, bool &flashOk) {
  SPI1.setRX(PIN_SD_MISO); SPI1.setTX(PIN_SD_MOSI); SPI1.setSCK(PIN_SD_SCK);
  sdOk = SD.begin(PIN_SD_CS, SPI1);
  flashOk = LittleFS.begin();
}
fs::FS& storageFs(uint8_t src) { return src == 0 ? (fs::FS&)SD : (fs::FS&)LittleFS; }

bool loaderBios(bool sdOk, bool flashOk) {
  static const char* const paths[] = {
    "/coleco/coleco.rom", "/coleco.rom", "/coleco/COLECO.ROM", "/COLECO.ROM",
    "/coleco/colecovision.rom", "/colecovision.rom", "/coleco/bios.rom", "/bios.rom",
    "/coleco/bios.col", "/bios.col", "/coleco/os7.u2", "/os7.u2", nullptr };
  for (int s = 0; s < 2; s++) {
    if ((s == 0 && !sdOk) || (s == 1 && !flashOk)) continue;
    fs::FS& fs = storageFs(s);
    for (const char* const* p = paths; *p; p++) {
      if (!fs.exists(*p)) continue;
      File f = fs.open(*p, "r");
      if (!f) continue;
      bool ok = f.size() >= 8192 && f.read(cv_bios, 8192) == 8192;
      f.close();
      if (ok) { Serial.printf("[bios] %s\n", *p); return true; }
    }
  }
  err = "BIOS coleco.rom mancante";
  return false;
}

static bool extIs(const char* n, const char* ext) {
  size_t l = strlen(n), k = strlen(ext);
  return l > k && strcasecmp(n + l - k, ext) == 0;
}
static int cmp(const void* a, const void* b) { return strcasecmp(((RomEntry*)a)->name, ((RomEntry*)b)->name); }

static void scanFs(uint8_t src) {
  fs::FS& fs = storageFs(src);
  const char* dirs[] = {ROM_DIR, "/"};
  int before = romCount;
  for (int d = 0; d < 2 && romCount == before; d++) {
    File dir = fs.open(dirs[d], "r");
    if (!dir || !dir.isDirectory()) continue;
    strcpy(romDir[src], dirs[d]);
    for (File f = dir.openNextFile(); f && romCount < MAX_ROMS; f = dir.openNextFile()) {
      if (f.isDirectory()) continue;
      const char* n = f.name();
      const char* base = strrchr(n, '/'); base = base ? base + 1 : n;
      if (!(extIs(base, ".col") || extIs(base, ".bin") || extIs(base, ".rom") || extIs(base, ".cv"))) continue;
      if (!strcasecmp(base, "coleco.rom") || !strcasecmp(base, "bios.rom") ||
          !strcasecmp(base, "bios.col") || !strcasecmp(base, "colecovision.rom")) continue;
      strncpy(romList[romCount].name, base, 47); romList[romCount].name[47] = 0;
      romList[romCount].src = src; romCount++;
    }
  }
}
void scanRoms(bool sdOk, bool flashOk) {
  romCount = 0;
  if (sdOk) scanFs(0);
  if (flashOk) scanFs(1);
  qsort(romList, romCount, sizeof(RomEntry), cmp);
}

bool loaderCart(const RomEntry &e) {
  char path[80];
  snprintf(path, sizeof(path), "%s%s%s", romDir[e.src], romDir[e.src][1] ? "/" : "", e.name);
  File f = storageFs(e.src).open(path, "r");
  if (!f) { err = "Impossibile aprire il file"; return false; }
  uint32_t n = f.size();
  if (!n) { f.close(); err = "File vuoto"; return false; }
  if (n > 0x8000) { f.close(); err = "ROM >32K (MegaCart) non supportata"; return false; }
  uint32_t got = f.read(cv_cart, n);                  // carica diretto nel buffer cartuccia
  f.close();
  if (got != n) { err = "Lettura incompleta"; return false; }
  if (!machine_loadCart(cv_cart, n)) { err = "Dimensione ROM non valida"; return false; }
  Serial.printf("[cart] %s  %lu byte  header %02X %02X\n", e.name, (unsigned long)n,
                cv_cart[0], cv_cart[1]);
  return true;
}