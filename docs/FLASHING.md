# Flashing Pollen onto a Kali

Pollen is built for the Daisy bootloader (`APP_TYPE = BOOT_SRAM`): the bootloader sits in the STM32's 128 KB internal flash, stores `Pollen.bin` in QSPI flash at `0x90040000`, and copies it into SRAM at every power-up. The stock Kali firmware instead lives in internal flash and has no Daisy bootloader. So the first time there are two steps: install the bootloader (this replaces the stock firmware), then upload Pollen. After that, updates are only the second step.

Tested on the module from Windows (PowerShell, dfu-util 0.11) on 2026-12-07; what went wrong on the way is in [notes/M1.md](notes/M1.md), Found on the module.

## You need

- `Pollen.bin`: `make firmware` → `build/firmware/Pollen.bin`, or the CI artifact / release.
- The Daisy bootloader that matches Pollen's libDaisy (v9.0.0): `lib/libDaisy/core/dsy_bootloader_v6_4-intdfu-2000ms.bin`. Use this file, not whichever version a web tool installs by default.
- A micro-USB **data** cable to the Patch SM on the back of the Kali.
- Either [dfu-util](https://dfu-util.sourceforge.net/) 0.11 or later (macOS: `brew install dfu-util`; Debian/Ubuntu: `apt install dfu-util`; Windows: `win64` in [dfu-util-0.11-binaries.tar.xz](https://dfu-util.sourceforge.net/releases/dfu-util-0.11-binaries.tar.xz)). Don't use dfu-util 0.10 on Windows: it misreads files (`File ID 0000:0000 does not match device` for a plain `.bin`, and a wrong vendor ID even after `dfu-suffix` tags the file), a regression 0.11's ChangeLog fixes ("suffix check regression on Windows with Large File Support") or Chrome / Edge for the [Daisy Web Programmer](https://electro-smith.github.io/Programmer).
- Windows only: the DFU device needs the WinUSB driver ([Zadig](https://zadig.akeo.ie/)). Do it for both the STM32 "DFU in FS Mode" device and, after step 1, the Daisy bootloader device if Windows lists it separately.

Keep Eurorack power **off** while the USB cable is plugged in. USB powers the Patch SM on its own.

## 1. Install the Daisy bootloader (once)

1. Hold the **BOOT** button on the Patch SM, plug in USB (or press and release RESET), then let go of BOOT. The STM32's own DFU device appears (USB `0483:df11`, "DFU in FS Mode"). On a Kali the right sync LED lights.
2. Write the bootloader to internal flash:

   ```sh
   make -C app program-boot
   ```

   which is

   ```sh
   dfu-util -a 0 -s 0x08000000:leave -D lib/libDaisy/core/dsy_bootloader_v6_4-intdfu-2000ms.bin -d 0483:df11
   ```

   With the Web Programmer instead: Connect, pick "DFU in FS Mode", choose the bootloader `.bin` as the file and Program. This is the same route the stock firmware's own update instructions use for `Kali.bin`, so it writes to internal flash.

`dfu-util` may end with `Error during download get_status` after `:leave`: that is the chip resetting, not a failure. It should first print `Download done.`; if it doesn't, nothing was written, and the stock firmware still starts on the next reset.

In PowerShell, `-d ,0483:df11` (libDaisy's Makefile form, with the leading comma) fails with `Missing argument in parameter list`: the comma is PowerShell's array operator. Write `-d 0483:df11` as above, or quote it (`-d ",0483:df11"`). `dfu-util -l` lists the DFU devices it can see; if it shows none, the driver isn't WinUSB yet (Zadig).

## 2. Upload Pollen

1. Enter the Daisy bootloader. Straight after step 1 it is already there (no app in QSPI yet). Later: press RESET on the Patch SM, then press BOOT within the bootloader's 2 s window (its LED pulses); it then waits indefinitely. Pollen has no menu route into the bootloader, so a performance can't fall into it by accident.
2. Upload:

   ```sh
   make flash
   ```

   which builds and then runs

   ```sh
   dfu-util -a 0 -s 0x90040000:leave -D build/firmware/Pollen.bin -d 0483:df11
   ```

   With the Web Programmer: Connect, pick the Daisy bootloader device, choose `Pollen.bin`, Program. If the module doesn't start Pollen afterwards, use dfu-util, which names the QSPI address explicitly.
3. Unplug USB, power the rack. Pollen starts about 2 s after power-up (the bootloader's window), with the boot screen and a 100 ms fade-in.

Settings and user presets live in 64 KB of QSPI at `0x7E0000`, which neither step writes, so updates keep them. To start from defaults, hold the left encoder at power-up (safe boot), or SYSTEM → INIT ALL.

## Back to the stock firmware

Download `Kali.bin` from the [Kali releases](https://github.com/joemisra/kali) and flash it as its instructions say (hold BOOT, plug in, "DFU in FS Mode", Program). That overwrites the Daisy bootloader in internal flash, so the stock firmware runs as before; Pollen's image stays in QSPI, unused. To come back to Pollen, repeat both steps above.
