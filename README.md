# PiColeco

PiColeco is a ColecoVision emulator developed for the Raspberry Pi Pico (RP2040) using the Arduino IDE environment.
The project integrates support for the ILI9341 SPI display, cartridge (.col/.bin/.rom/.cv) loading from SD card, controls input, and digital I2S audio output.

# 🚀 Features
* Core: emulation of the 8-bit Zilog Z80 CPU @ 3.579545 MHz (complete interpreter, documented and undocumented flags XF/YF, internal WZ register), TMS9918A VDP (Graphic I, Graphic II, Text 40×24 and Multicolor modes, 32 sprites with 8/16 px size, ×2 zoom, early clock, 4-per-scanline limit with 5th-sprite flag and hardware collision detection, NMI at the start of VBLANK) and SN76489AN PSG (3 tone channels + white/periodic noise, 2 dB-per-step attenuation).
* Display: ILI9341 320×240 SPI support (native 256×192 framebuffer, screen borders repainted with the VDP backdrop colour).
* Storage: loading .col/.bin/.rom/.cv cartridge files (8–32 KB images; 24 KB cartridges get their last 8 KB mirrored at $E000–$FFFF) from MicroSD (with LittleFS fallback).
* Audio: I2S digital output at 44,100 Hz (736 mono samples per video frame) to a MAX98357A DAC/amplifier; every PSG register write is applied at the exact CPU cycle.
* Input: 5-way joystick (raw active-low codes of the original controller), left/right fire buttons, MENU key and virtual 12-key keypad overlay; a dedicated button injects the keypad "1" key.
* Menu: game browser with alphabetical list, SD/FLASH origin tag and paging.

# 🛠️ Hardware Requirements
To build the project, you will need the following components:
* Microcontroller: Raspberry Pi Pico (RP2040).
* Display: 2.8" ILI9341 SPI (320×240) with integrated SD reader.
* Audio:
  + MAX98357A I2S DAC + 3W class-D amplifier.
  + 3W / 4–8Ω speaker (connected in BTL between + and −).
* Input:
  + 1× directional board with 5-way switch + 4 buttons (A, B, C, MENU).

# 🔑 OS-7 BIOS (required)
The ColecoVision boots through the **OS-7 BIOS** (8 KB, mapped at $0000–$1FFF). This ROM is copyrighted and is **NOT included** in the repository: without it the emulator stops on a red `BIOS mancante` screen.
1. Obtain `coleco.rom` (8192 bytes) by dumping it from a real console you legally own.
2. Copy it onto the storage, either inside `/coleco` or in the volume root (uppercase/lowercase names are both accepted). Any of the following file names is recognised:
```
coleco.rom
colecovision.rom
bios.rom
bios.col
os7.u2
```
3. When using LittleFS instead of a physical SD card, place the file inside the local `data/coleco` folder before running the upload tool (see *Software Setup*).
4. Start the emulator: the BIOS is loaded once at boot, before the game browser opens.

# 🔌 Wiring
The Raspberry Pi Pico is the core of the system. Below are the detailed connections, divided by module.
The pinout is identical to PiInty, so the same hardware can run both emulators.

## 1. ILI9341 Display & SD Card
The display and SD card use two separate SPI buses to ensure maximum loading speed and video refresh rate.
The display pins are defined in the TFT_eSPI `User_Setup.h` (the table below shows the author's mapping, documented in `config.h`); the SD pins are hardcoded in `config.h`.
| Component | Module Pin | Pico Pin (GPIO) | Note |
| --- | --- | --- | --- |
| Display | VCC | VSYS | Powered directly from Pico |
|  | GND | GND |  |
|  | SDO (MISO) | GP16 | Unused (the panel is written to, never read) |
|  | LED | 3V3 |  |
|  | SCK | GP18 | Must match User_Setup.h |
|  | SDI (MOSI) | GP19 | Must match User_Setup.h |
|  | DC | GP20 | Must match User_Setup.h |
|  | RESET | GP21 | Must match User_Setup.h |
|  | CS | GP17 | Must match User_Setup.h |
| SD Card | SD_CS | GP13 |  |
|  | SD_SCK | GP10 |  |
|  | SD_MOSI | GP11 |  |
|  | SD_MISO | GP12 |  |

## 2. Audio (I2S → MAX98357A)
Audio is generated digitally through the PIO I2S peripheral at 44,100 Hz: no external low-pass filter is needed, because the MAX98357A integrates the DAC and the class-D amplifier.
| MAX98357A | Pico Pin (GPIO) | Note |
| --- | --- | --- |
| VIN | VSYS (5V) | Common GND shared with the Pico |
| GND | GND |  |
| BCLK | GP26 |  |
| LRC | GP27 | Generated automatically by the library (adjacent GPIO, not separately configurable) |
| DIN | GP28 | Data to the DAC |
| + / − | Speaker | BTL output: connect the speaker ONLY between + and −, never to GND |
* Samples are duplicated on L and R (mono), so the left / right / (L+R) strap of the SD pin of the amplifier is irrelevant.
* The GAIN pin can be left unconnected (default gain); the volume is set in software via `AUDIO_VOLUME` (default 70%).

## 3. Controls (5-way switch + buttons)
All inputs use internal pull-up resistors.
Each button closes the contact to GND (active low).
| GPIO | ColecoVision Function |
| --- | --- |
| GP2 | UP |
| GP3 | DOWN |
| GP4 | LEFT |
| GP5 | RIGHT |
| GP6 | CENTER (5th way of the directional switch) — in game opens the virtual keypad |
| GP7 | Action A — left fire button |
| GP8 | Action B — right fire button |
| GP9 | Action C — quick keypad "1" injection |
| GP14 | MENU — pause menu |
The 5-way switch is translated into the raw active-low joystick codes read by the OS-7 BIOS through the controller multiplexer (UP/RIGHT/DOWN/LEFT in bits 0–3 of the selected segment); A and B are the two fire contacts of the original hand controller (selected via ports $C0–$DF and $80–$9F).

# 📝 Technical Notes
* Power:
Pico powered via USB.
Display VCC from VSYS, LED backlight from 3V3.
MAX98357A powered from 5V with a common GND shared with the Pico.
* Dual-core architecture:
CORE0: Z80 + TMS9918A + SN76489 emulation, controller input, UI and audio synthesis (blocking I2S write).
CORE1: 8-bit index → RGB565 conversion and SPI DMA blit (12 bands of 16 lines, double-buffered band buffer) from two 8-bit 256×192 framebuffers (mutex + sequence handshake, "latest frame wins").
Handshake on the TFT SPI bus when menu/keypad take over the display (`videoStart`/`videoStop`).
* Video:
All four TMS9918A modes are rendered scanline-by-scanline while the CPU runs (Graphic I, Graphic II with per-third pattern/colour tables, Text 40×24 without sprites, Multicolor 4×4 cells).
Sprite engine: 8/16 px sprites, ×2 magnification, early clock (−32 px), 4 sprites per scanline with 5th-sprite flag, per-pixel hardware collision flag, $D0 table terminator.
16-colour TMS9918 palette rendered to RGB565; the border bars around the 256×192 picture are repainted only when the backdrop colour changes.
* I/O ports:
IN/OUT $BE–$BF = VDP VRAM data / address-register and status; OUT $80–$9F selects the keypad segment (and the right fire contact), OUT $C0–$DF selects the joystick segment (and the left fire contact); IN $E0–$FF returns the 4 bits of the selected player (bit 1 of the port address); OUT $E0–$FF writes the PSG with 32 wait states (≈9 µs between two writes, like the real chip).
* Cartridge loading:
Images of 8/16/24/32 KB are accepted; 24 KB cartridges get the last 8 KB mirrored at $E000–$FFFF, smaller images are wrapped to fill the 32 KB window. Images >32 KB (MegaCart) are rejected.
* Interrupts and timing:
NTSC frame = 59,736 Z80 T-states (228 cycles × 262 lines); the VDP raises NMI at the start of VBLANK (end of line 191) when enabled in VDP register 1; leftover cycles carry over to the next frame, so no timing drift accumulates.
* Audio:
The SN76489AN is clocked at CPU/16 and synthesised cycle-accurately: every register write lands on the exact CPU cycle.
Output is resampled to 736 mono samples per frame (44100 × 59736 / 3579545 ≈ 736) with a box filter (anti-aliasing), a DC blocker and the 2 dB-per-step attenuation table; tone period 0/1 produces a DC level (the trick used for PCM sample playback).
The blocking `audioWrite()` makes the I2S DMA queue the master clock of the whole emulation (6 × 368-sample buffers ≈ 3 frames of latency).
With `AUDIO_ENABLED 0` the frame is paced by `micros()` instead.
* Memory map:
OS-7 BIOS $0000–$1FFF; expansion $2000–$5FFF (open bus, reads $FF); 1 KB RAM mirrored across $6000–$7FFF; cartridge window $8000–$FFFF.
* Controller port:
The emulator generates the raw codes read by the OS-7 BIOS: joystick directions and fire buttons as active-low bits selected through the segment ports, and the 12-key keypad as a 4-bit active-low code (table derived from the OS-7 DECODER routine); virtual keypad presses are injected for 8 frames. Controller 2 is not connected.
* Serial diagnostics (USB @ 115200):
The BIOS path is printed at boot; each cartridge load prints name, size and the first header bytes (plus free heap); every 300 frames the log prints fps, emulated µs/frame, PC, SP, HALT and NMI state.
* SRAM placement:
Time-critical code (CPU interpreter, VDP renderer, PSG mixer, blit and I2S pump) is placed in internal SRAM out of the XIP path via `__not_in_flash_func` (the `HOT()` macro in `coleco.h`).

# 📂 Software Setup
The project is developed for Arduino IDE using the arduino-pico core (Earle Philhower RP2040 core).
Recommended board settings (as used by the author):
- Board: "Raspberry Pi Pico"
- CPU Frequency: 300 MHz
- Flash Size: 2 MB (FS: 1 MB for LittleFS)
- Optimize: -O3

## Required Libraries
Make sure you have installed:
- TFT_eSPI (configured for ILI9341 on Pico)
- SD, LittleFS and I2S (bundled with the arduino-pico core)

## TFT_eSPI Configuration:
```
Replace User_Setup.h with:<br/>
- Driver: ILI9341<br/>
- Pins: SCK GP18, MOSI GP19, CS GP17, DC GP20, RST GP21<br/>
- SPI_FREQUENCY: 62500000 (the full 256×192×16-bit frame is ≈12.6 ms of SPI transfer at this rate)<br/>
- DMA: Enabled<br/>
```
If you notice graphical glitches, reduce the SPI frequency.

## SD Card Structure
The emulator looks for cartridges inside the /coleco directory (falling back to the volume root).
Organize your SD card like this:
```
coleco/
├─ coleco.rom
├─ game1.col
├─ game2.bin
└─ game3.rom
```
BIOS files are skipped when scanning for games; up to 160 titles are listed (file names within 47 characters).

## Using LittleFS Instead of a Physical SD Card
Instead of using a physical SD card, you can store the BIOS and the games directly inside the Pico's onboard flash memory.
To do this, use the LittleFS Upload Tool for Arduino IDE, which uploads the contents of your local /data folder into the Pico's flash filesystem (the repository already ships the `data/coleco` folder, containing a `LEGGIMI.txt` note).
Official documentation:
Arduino-Pico LittleFS guide:
[https://arduino-pico.readthedocs.io/en/latest/filesystems.html](https://arduino-pico.readthedocs.io/en/latest/filesystems.html)
LittleFS Upload Tool (arduino-littlefs-upload):
[https://github.com/earlephilhower/arduino-littlefs-upload](https://github.com/earlephilhower/arduino-littlefs-upload)

# 🎮 Usage
1. **Startup**: On boot, the emulator loads the OS-7 BIOS from SD/LittleFS and then opens the game browser. If the BIOS is missing, a red "BIOS mancante" message is shown.
2. **Game Browser**: The header shows "PiColeco - @IV ColecoVision Emulator" with a counter (n/total); titles are listed alphabetically (14 rows per page) with their origin tag (SD or FLASH). UP/DOWN to move, LEFT/RIGHT to page, and press A or CENTER to boot the selected file.
3. **Virtual Keypad**: In game, press CENTER to overlay the original 12-key keypad (1 2 3 / 4 5 6 / 7 8 9 / * 0 #); select a key with the joystick and confirm with A or CENTER to inject it into the controller port (held for 8 frames). MENU or B closes the overlay.
4. **Pause Menu**: In game, press MENU: `Riprendi` (resume), `Tastierino` (keypad), `Reset` (console reset), `Esci` (unload the cartridge and return to the browser). Pressing B closes the menu and resumes.
5. **Fire Buttons**: A = left fire button, B = right fire button — exactly the two contacts of the original hand controller. C = quick injection of keypad "1" (used by most games to start or select the skill level), held for 8 frames.

# ⚡ Performance & Overclock
To achieve real-time emulation speed, the Raspberry Pi Pico is pushed beyond its factory specifications.
In config.h:
```
#define OVERCLOCK_KHZ       300000 // Overclock to 300MHz
```
The core voltage is raised to 1.30V (VREG_VOLTAGE_1_30) and `clk_peri` is re-declared from the real system clock, so SPI/PIO libraries compute their dividers from the actual frequency.
This configuration allows:
- Real-time execution of the 3.58 MHz Z80 core with TMS9918A and SN76489AN
- Exact 44,100 Hz I2S output used as the master clock of the emulation
- SPI DMA blit interleaved with the audio pumping
Timing strategy (real timing > framerate):
- The frame is paced by the I2S DMA queue: 736 samples @ 44.1 kHz ≈ one 60 Hz NTSC frame (16.7 ms).
- One emulated frame = 59,736 T-states; leftover cycles carry over to the next frame, so no timing drift accumulates.
- The emulated frame cost is printed every 300 frames on the USB serial log.
You may still notice slowdowns in some games, graphical glitches, or audio ticks due to timing desynchronization.

# ⚠️ Disclaimer
This project is provided "as is", for hobby and experimental use.
Overclock: 300 MHz with 1.30V core voltage may reduce microcontroller lifespan or cause thermal instability.
Hardware: The author is not responsible for damage to components (Pico, display, amplifier, speaker), overheating, or malfunctions caused by incorrect wiring or use of the provided software.
Risks: Any hardware or software modification is performed at the user's own risk.
Software: The OS-7 BIOS and the game ROMs are copyrighted works — dump them only from hardware/media you legally own. This repository does not contain and does not distribute any.

# 📄 License & Credits
Released under the GNU General Public License v3.0 (see LICENSE).
Browser, menu and audio pipeline follow the architecture of the author's previous Pico emulators (Pi64, PiLynx, PiInty).
**Author**: Ivan Vettori *ivanvddr*
**License**: GNU GPL v3.0

