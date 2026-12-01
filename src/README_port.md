## Tiny386 port

Port of [Tiny386](https://github.com/hchunhui/tiny386), a small x86 PC emulator (i386/i486, VGA, IDE, PS/2), which can boot Windows 95. Only for the UMS9117 chipset (Cortex-A7), SC6531 phones are too slow and don't have enough RAM.

* Status: experimental, builds but not yet tested on a real phone.

### Build

1. Download the sources and apply the patch:  
`$ make -f helper.make all patch`

2. Use the same instructions as for `fpdoom` with the `T117=1` option. The `USE_FPU=1` option enables x87 FPU emulation (not needed for Windows 95, requires floating point support from libc).

#### Building on Windows with Android NDK

`pack_reloc` can be replaced with the Python version, so no host C compiler is needed:

```
NDK=$LOCALAPPDATA/Android/Sdk/ndk/<version>
TC=$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin
$NDK/prebuilt/windows-x86_64/bin/make.exe T117=1 \
	CC="$TC/clang.exe --target=armv7a-linux-androideabi21" EXTRA_CFLAGS="-mno-movt" \
	OBJCOPY="$TC/llvm-objcopy.exe" NM="$TC/llvm-nm.exe" LD_EXTRA="-fuse-ld=lld" \
	PACK_RELOC="python ../pack_reloc/pack_reloc.py"
```

### Usage

`[system options] tiny386 [config.ini]`

The default config file is `tiny386.ini`, see the example in this directory. Files needed in the working directory (or on the SD card):

* `bios.bin`, `vgabios.bin`: SeaBIOS and VGA BIOS from the Tiny386 [releases](https://github.com/hchunhui/tiny386/releases).
* `win95.img`: raw hard disk image with Windows 95 installed (max 2GB). It's easier to install Windows on a PC using Tiny386 or QEMU (use `setup /im` if Setup complains about memory), then copy the image.

The screen is 320x240, VGA output (640x480) is scaled down 2:1, so the phone must be used in landscape orientation: `--rotate 3` (or `--rotate 1`).

Example for Nokia 215 4G (2024 model, LCD id 0x8181b3, boot key `*`, keymap/pinmap from TA-1618), USB boot:

```
$ ./spd_dump t117_exec_dist 0x314d fdl t117_fdl1.bin 0x6200 fdl tiny386.bin 0x801M
$ cd workdir && ../libc_server -- --rotate 3 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 tiny386
```

Disk access over USB is slow and read-only, booting from the SD card is preferred: put `tiny386.bin` (built with `LIBC_SDIO=3`) as `fpbin_t117/fpmain.bin` (or start it from `fpmenu`), the system options and `tiny386` in `fpbin_t117/config.txt`, and the BIOS, config and disk image files in the root of the SD card (or set the paths in `tiny386.ini` and pass its path as an argument), see [sdboot_t117](../sdboot_t117/README.md).

### Controls

There are two modes, keyboard (default) and mouse, switched with the `*` key. A small square in the top right corner shows the mode (blue = keyboard, yellow = mouse) and flashes white on every key press. Directions follow the screen rotation, digits are never rotated.

| Key(s)         | Mouse mode         | Keyboard mode      |
|----------------|--------------------|--------------------|
| Direction Pad  | move pointer       | arrows             |
| 2, 4, 6, 8     | move pointer       | digits             |
| 1, 3, 7, 9     | move diagonally    | digits             |
| D-pad Center, 5| left button        | Enter (5 = digit)  |
| 0              | right button       | 0                  |
| #              | Windows key        | Backspace          |
| Dial Key       | Tab                | Tab                |
| Left Soft Key  | Enter              | Enter              |
| Right Soft Key | Esc                | Esc                |
| *              | keyboard mode      | mouse mode         |
| Power + 1..9, 0| F1..F9, F10        | F1..F9, F10        |
| Power + Up/Down| PgUp/PgDn          | PgUp/PgDn          |
| Power + Left/Right | Home/End       | Home/End           |
| Power + Center | Space              | Space              |
| Power + *, #   | Y, N               | Y, N               |
| Power + RSoft  | Delete             | Delete             |
| Power + LSoft  | Ctrl+Alt+Del       | Ctrl+Alt+Del       |
| Power + Dial   | exit (hold 1 sec)  | exit (hold 1 sec)  |

### Issues

* No sound output.
* No real time clock, the date starts at 1998-01-01 on every boot.
* In USB mode (`LIBC_SDIO=0`) `libc_server` can't open files for update, so the hard disk runs in snapshot mode: written sectors are kept in RAM and lost on exit. Use the SD card build (`LIBC_SDIO=3`) to save changes to the disk image.
* `tiny386 --mouse config.ini` starts in mouse mode (for Windows).
