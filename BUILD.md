# Building and testing LumaOS 5.0

Tested on Ubuntu 24.04 (x86-64 host): gcc 13.3, NASM 2.16, QEMU 8.2, Python 3.13. Nothing is downloaded during the build.

## Prerequisites

```
sudo apt install build-essential gcc-multilib nasm python3 dosfstools mtools qemu-system-x86
```

| Tool | Used for |
|---|---|
| `gcc` with 32-bit support (`-m32`), `ld`, `ar` | kernel and user programs (`-ffreestanding`, no host libc) |
| `nasm` | boot sector, loader, entry/interrupt stubs |
| `python3` (3.8+) | `tools/mkfs.lmfs`, `tools/mkiso.py`, `tools/mkfont.py`, fixtures |
| `dosfstools`, `mtools` (`mkfs.fat`, `mcopy`) | FAT12/16/32 test volumes embedded in the disk image |
| `qemu-system-i386` | running the image and the tests |
| `qemu-img` (optional) | turning the image into a `.vmdk` for VMware |
| Python `pillow` (optional) | screenshots in the GUI tests (`pip install pillow`) |

## Build

```
./build.sh                    # GUI build   -> lumaos-5.0.img + lumaos-5.0.iso     (objects in build/)
LUMAOS_TEXT=1 ./build.sh      # text-mode build for headless debugging -> lumaos-5.0-text.img (build-text/)
LUMAOS_PAD_KERNEL=480000 LUMAOS_TEXT=1 ./build.sh   # test only: pads kernel.bin (tests/day78a_test_bigkernel.py)
LUMAOS_FORCE_CHS=1 ./build.sh # loader that never uses INT 13h extensions (tests the CHS fallback)
```

The first build also generates the file-system fixtures under `tests/` (`mkfs.fat`, `mtools`); they are
kept afterwards. `LUMAOS_KEEP_FIXTURES=1` keeps them without regenerating. A clean checkout builds in about ten seconds.

What the build does, in order: assemble `boot/` -> compile `kernel/` -> link `kernel.elf` (entry `_start` at `0x10000`,
`.bss` at `0x100000`) -> `kernel.bin` (must be < 512 KB) -> `tools/build_user.sh` builds `libluma.a` and every
`user/programs/*.c` into `user-out/*.sw` -> `tools/mkfs.lmfs` packs them into the LMFS volumes under
`System/Sys`, `System/SysApp`, `Public/App` -> the 50 MB disk image (MBR, loader, kernel, LMFS, FAT fixtures) ->
`tools/mkiso.py` makes the live ISO (`BOOT/CDBOOT.BIN`, `BOOT/KERNEL.BIN`, `BOOT/LMFS.IMG`, font, config).

To add a user program: put `name.c` in `user/programs/` (it needs `int main(int argc, char **argv)` and `#include "../include/luma.h"`),
add its name to `prog_dir()` in `build.sh` if it should not live in `Public/App`, and rebuild.

## Run

```
./run.sh [std|vmware]    # hard-disk image in QEMU (std = Bochs BGA 8 bpp, vmware = SVGA II 32 bpp); Ctrl+Alt+G releases the mouse
./run-cd.sh [vmware] [--hd]   # boot lumaos-5.0.iso (optionally with the disk attached)
```

VMware Workstation: create a VM with **BIOS** firmware (not UEFI), guest OS "Other", attach `lumaos-5.0.iso` as the CD-ROM
(boot order: CD first) or the disk image converted with
`qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse lumaos-5.0.img lumaos-5.0.vmdk`.
The Release's `LumaOS-5-vmware.zip` contains ready-made `.vmx` files.

## Tests

Each `tests/dayNN_test_*.py` boots the image in QEMU, drives it through the QEMU monitor and reads the text screen or
memory. Build both variants first, then run from the repository root:

```
./build.sh && LUMAOS_TEXT=1 ./build.sh && ./build.sh      # GUI build last, so lumaos-5.0.iso is the GUI one
python3 tests/day77f_test_layout.py                         # one day's test (about a minute or two)
```

Tests print `PASS` / `FAIL` per check and end with `ALL PASS`. They create scratch images under `build-text/`.
Do not run two tests at the same time: several of them rebuild `user-out/`.

## Installer tests

`tests/day86..91*_test_*.py` cover disk probing, MBR, format, copy, boot-write, the GUI wizard and the full first-boot flow
(`day91_test_firstboot.py`: wizard install -> restart -> boot from the disk alone -> write a file -> reboot -> data persists -> `lmfscheck`).
They need both `./build.sh` and `LUMAOS_TEXT=1 ./build.sh` first; the GUI ones create `build-text/d90b-disk.img` (a 64 MB image).

## Reproducing a Release

`releases/<tag>/` in the repository holds the ISO and VMware zip published for that tag; `./build.sh` on the tagged
commit produces the same `lumaos-5.0.iso` content (timestamps inside the ISO excepted).

## Troubleshooting

* `mkfs.fat and/or mtools not found`: install `dosfstools mtools`; without them the FAT fixtures cannot be generated.
* `cannot find crt1.o` / `-m32` errors: install `gcc-multilib`.
* Black screen or hang at "Kernel loaded": `kernel.bin` too big or `.bss` over `0x300000`; check `nm build/kernel.elf | grep _end`
  and that `_start` is the first function (`nm -n build/kernel.elf | grep -m1 ' [Tt] '` shows `00010000 T _start`).
* VMware "CPU disabled by the guest": make sure the firmware is BIOS and use a build from Day 72 or later.
