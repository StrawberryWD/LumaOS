# LumaOS 5.0

A hobby 32-bit x86 operating system written from scratch (C, NASM): BIOS boot, protected mode, paging,
Ring 3 user programs, its own file system (LMFS) plus FAT12/16/32 and ISO 9660, a Material-style GUI and a shell.
It boots from a hard-disk image or from a live ISO (El Torito), in QEMU and VMware Workstation (firmware = BIOS).

```
git clone https://github.com/StrawberryWD/LumaOS && cd LumaOS
./build.sh            # -> lumaos-5.0.img (hard disk) and lumaos-5.0.iso (live CD)
./run.sh              # QEMU, hard disk, Bochs BGA 8 bpp      (./run.sh vmware = VMware SVGA II 32 bpp)
./run-cd.sh           # QEMU, boot the ISO
```

Full build instructions, prerequisites and the test suite: **[BUILD.md](BUILD.md)**.
Ready-made images are attached to every [Release](https://github.com/StrawberryWD/LumaOS/releases)
(`lumaos-5.0.iso`, and `LumaOS-5-vmware.zip` with `.vmx` files for VMware Workstation).

## What it has

| Area | Contents |
|---|---|
| Boot | MBR + 4-sector loader (INT 13h extensions with a CHS fallback), El Torito No-Emulation CD loader |
| CPU / memory | GDT/IDT, PIC/PIT, paging, physical frame pool, per-program address spaces, Ring 3 via `iret`, `int 0x80` syscalls |
| Programs | ELF32 `.sw` files, `fork` / `execve` / `wait`, `argc/argv`, environment variables and `PATH`, a small C library (`libluma`: stdio, printf, malloc, ...) |
| Storage | IDE PIO + ATAPI, MBR partitions, FAT12/16/32, LMFS (own file system with directories, bitmap allocator, `fsck`), ISO 9660, VFS |
| GUI | Bochs BGA (8 bpp) and VMware SVGA II (32 bpp) drivers, windows with z-order/drag/maximize, top bar, dock (left / bottom / right / hidden, in Settings), PS/2 keyboard and mouse |
| User programs with windows | `explorer.sw` (file manager), `textpad.sw` (editor), `help.sw` / `version.sw` / `info.sw`; programs draw through `win_open/win_draw/win_event`; several can be open at once (drag, raise, minimise, maximise) |

Details: [计划.md](计划.md) (the day-by-day plan and what each day delivered),
[doc/release-notes-5.0.md](doc/release-notes-5.0.md), [doc/demo.md](doc/demo.md), [doc/fs-layout.md](doc/fs-layout.md), [doc/lmfs-spec.md](doc/lmfs-spec.md), [doc/installer-spec.md](doc/installer-spec.md),
[doc/live-cd.md](doc/live-cd.md), [doc/iso9660-eltorito.md](doc/iso9660-eltorito.md), [doc/lmfs.txt](doc/lmfs.txt) (LMFS design diary).

## Using it

The GUI boots to an empty desktop. Click the **Terminal** icon in the dock (or press **Ctrl+T**) for the shell.
Type `help` for the commands. Programs are `.sw` files found through `PATH`
(`.:IDE3/System/Sys:IDE3/System/SysApp:IDE3/Public/App:RAM0/...`), so `ls`, `cat`, `explorer`, `textpad file.txt` work as bare names.
Live-CD boot: the writable root is `RAM0` (a RAM disk loaded from the CD); the CD itself is `CD0`, read-only.

## Installing to a hard disk

Boot the ISO (Live mode), open the Logo menu -> **Install LumaOS...** and follow the wizard (Welcome, License, Disk, Confirm, Install, Done).
It partitions the first IDE disk (MBR, type 0x4C, Active), formats it as LMFS, copies and verifies every file, writes the loader and
kernel, and writes the MBR last. When it says Done, remove the CD and click **Finish**: the machine restarts and boots from the disk
(root volume `HD0`, with `System/`, `Public/`, `Administrator/`, `User/User_1/`). The installer erases the whole selected disk.
In a virtual machine use an **IDE** virtual disk (VMware: disk type IDE; VirtualBox: PIIX4 IDE controller) - SATA/NVMe are not supported yet.
Details: `doc/installer-spec.md`.

## Source layout

```
boot/        MBR, hard-disk loader, El Torito CD loader (NASM)
kernel/      arch (GDT/IDT/ISR), core (kmain, clock, config, sysinfo), mm (pmm, paging, address spaces),
             proc, exec (ELF loader/runner), syscall, drivers (vga, keyboard, mouse, ide, ...), fs (fat, lmfs, iso9660, vfs),
             gui (window manager, user windows), shell (+ cmd/ built-in commands), env, lib
user/        user space: include/luma.h (the ABI), lib/ (libluma), programs/ (*.c -> *.sw)
tools/       build_user.sh, mkfs.lmfs, mkiso.py, mkfont.py, isoinfo.py
resources/   LUMAOS.CFG (resolution, theme, dock position, ...)
tests/       tests/dayNN_test_*.py: QEMU-driven tests; run_all.py = weekly full regression; retired/ = see doc/tests-retired.md
doc/         fs-layout.md (the System/ and Public/ tree on RAM0 and IDE3), welcome.txt
```

## Limits worth knowing

* `kernel.bin` must stay below 512 KB (`MAX_LOAD` in `build.sh`; loaded into 0x10000-0x8FFFF) and the kernel `.bss` must end below `0x300000`
  (the GUI back buffer); the build and `tests/day77d_test_userwin.py` check this.
* Up to 6 user-program windows at the same time (one per program, cooperative multitasking: a program that never calls `win_event`/`win_present`/`yield` freezes the others); user windows are drawn above the built-in Terminal/Settings windows; no sound, networking, or SMP.
* The dock position is read from `LUMAOS.CFG` on the CD; changes made in Settings are not saved across reboots.
