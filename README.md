# FP_Win95

Windows 95 running on a **Nokia 215 4G** — a $30 feature phone with a Unisoc UMS9117 SoC (Cortex-A7, 64 MB RAM, 240×320 screen).

Built on [Tiny386](https://github.com/hchunhui/tiny386), a small x86 PC emulator (i386/i486 with VGA, IDE disk, PS/2 keyboard and mouse), ported to the phone using the [FPDoom](https://github.com/ilyakurdyukov/fpdoom) bare-metal runtime.

## How it works

The emulator runs bare-metal on the phone's ARM CPU — no operating system, no Android, no Linux. The phone boots via USB using the same loader chain as FPDoom:

```
PC (spd_dump) ──USB──▶ BootROM ──▶ t117_fdl1.bin ──▶ tiny386.bin
                                                        │
                                                        ▼
                                                   x86 emulation
                                                   SeaBIOS → Windows 95
```

The hard disk image (`win95.img`) is served from the PC over USB. Writes go to a RAM snapshot (~45 MB capacity) and are lost on reboot. For persistent storage, boot from an SD card instead.

## Running

### What you need

1. A Nokia 215 4G (2024 model) with a USB cable.
2. The **WinUSB driver** for the phone's download mode (`1782:4D00`). If FPDoom already works from this PC, the driver is installed.
3. A raw disk image with Windows 95 installed: copy it to `workdir/win95.img` (max 2 GB). The image is not included. Install Windows using Tiny386 on a PC or QEMU (`setup /im` if Setup complains about memory), then copy the image.

### Boot

1. Double-click `run_usb_win95.bat`. A window says "waiting for phone".
2. Disconnect the cable, remove and reinsert the battery (don't turn the phone on).
3. Hold `*` and connect the cable.
4. Hold the phone **sideways** (landscape). The screen is rotated, and the arrow keys rotate with it.

Windows starts in **mouse mode** (yellow square in the top-right corner). Press `*` to switch to keyboard mode (blue square).

Expect a slow boot — every file is read from the PC over USB. The display is 320×240 (VGA 640×480 scaled down 2:1).

### Boot from SD card

Copy the contents of `sdcard/` to a FAT32-formatted SD card. Place `win95.img` on the card. Boot the phone with the SD card inserted — no USB connection needed after the initial load.

## Keys

`*` toggles between keyboard and mouse mode. The square in the top-right corner shows the current mode: **blue** = keyboard, **yellow** = mouse. It flashes white on each keypress.

| Key | Keyboard mode | Mouse mode |
|---|---|---|
| Arrows | Arrow keys | Move cursor |
| 2, 4, 6, 8 | Digits | Move cursor |
| 1, 3, 7, 9 | Digits | Diagonal movement |
| 5 | 5 | Left click |
| Center | Enter | Left click |
| 0 | 0 | Right click |
| `#` | Backspace | Windows key |
| Dial | Tab | Tab |
| Left softkey | Enter | Enter |
| Right softkey | Esc | Esc |
| Power + 1–9, 0 | F1–F10 | F1–F10 |
| Power + arrows | PgUp, PgDn, Home, End | PgUp, PgDn, Home, End |

## Supported phones

The `maps/` directory contains keymap and pinmap files for other UMS9117-based phones. To use a different phone, copy its `keymap.bin` and `pinmap.bin` to `workdir/`.

| Phone | Directory |
|---|---|
| Nokia 215 4G (TA-1618) | Default in `workdir/` |
| Nokia 225 4G (TA-1276/1278) | `maps/nokia_ta1276/`, `maps/nokia_ta1278/` |
| Nokia 215 4G (TA-1474) | `maps/nokia_ta1474/` |
| Nokia 220 4G (TA-1543/1553) | `maps/nokia_ta1543/`, `maps/nokia_ta1553/` |
| Nokia 110 4G (TA-1381) | `maps/nokia_ta1381/` |
| HMD 105 4G (TA-1711) | `maps/hmd_ta1711/` |
| Cat B40 | `maps/cat_b40/` |
| Philips E6500 | `maps/philips_e6500/` |
| INOI 140/240/244/284 | `maps/inoi_140/` etc. |
| Maxcom MM445 | `maps/maxcom_mm445/` |
| iPro K6 | `maps/ipro_k6/` |
| iTOP P100 | `maps/itop_p100/` |
| Chakeyake T190 | `maps/chakeyake_t190/` |
| BQ 1800L | `maps/bq_1800l/` |

## USB disk snapshot

`libc_server` opens the disk image read-only. All writes are kept in a RAM snapshot (~45 MB). The image on the PC is never modified, and changes are lost on reboot. If the snapshot fills up, the emulator prints `snapshot: out of memory` and the OS gets write errors.

## Building from source

The port source is in `src/`. It patches [Tiny386](https://github.com/hchunhui/tiny386) and builds on top of [FPDoom](https://github.com/ilyakurdyukov/fpdoom):

```bash
cd src
make -f helper.make all patch   # download and patch sources
make T117=1                     # build for UMS9117
```

Requires the Android NDK toolchain. See `src/README_port.md` for details and Windows build instructions.

## Repo structure

```
FP_Win95/
├── README.md              This file
├── LICENSE                BSD 3-Clause (Tiny386)
├── tiny386.bin            Phone binary (bare-metal ARM)
├── run_usb_win95.bat      Boot script (USB)
├── run_pc_win95.bat       Run on PC (for testing)
├── workdir/               Runtime files (BIOS, keymaps, config)
├── maps/                  Keymaps for other UMS9117 phones
├── sdcard/                Files for SD card boot
├── pc/                    PC version of Tiny386 (for testing/installing Win95)
├── src/                   Port source code and patches
├── spd_dump.exe           USB loader tool
├── t117_fdl1.bin          First-stage loader
├── libc_server.exe        USB disk server
├── fphelper_t117.exe      Helper tool
├── unpac.exe              PAC unpacker
└── libusb-1.0.dll         USB library
```

## Credits

- [Tiny386](https://github.com/hchunhui/tiny386) by Chunhui He — the x86 emulator (BSD 3-Clause)
- [FPDoom](https://github.com/ilyakurdyukov/fpdoom) by Ilya Kurdyukov — bare-metal runtime for feature phones (Unlicense)
- [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) by Ilya Kurdyukov — USB loader tools (Unlicense)
- [fplinux](https://github.com/fplinux/fplinux) — Linux on feature phones (our UMS9117 drivers are based on fplinux)
- [SeaBIOS](https://www.seabios.org/) — x86 BIOS (LGPL-3.0)

## License

Tiny386: BSD 3-Clause ([`LICENSE`](LICENSE)).
FPDoom runtime and loader tools: Unlicense (public domain).
Our port code (`src/`): same as Tiny386 (BSD 3-Clause).
