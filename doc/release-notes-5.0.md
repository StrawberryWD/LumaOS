# LumaOS 5.0 — release notes

**LumaOS 5.0** is the end of the 12-week plan in `计划.md`: a hobby x86 OS written from scratch that boots from a live ISO or a hard-disk image
(QEMU, VMware Workstation with BIOS firmware; VirtualBox-style IDE CD layouts are covered by `tests/day81_test_finaliso.py`).

## What is in the box
* `lumaos-5.0.iso` — the live CD (El Torito, no emulation): kernel, system volume (LMFS → `RAM0`), fonts, config. `SHA256SUMS` lists its checksum.
* `LumaOS-5-vmware.zip` — `.vmx` + `.vmdk` for VMware Workstation (`LumaOS-hd.vmx` boots the prepared hard-disk image, the ISO file boots live).
* Source (this repository) and documentation: `README.md`, `BUILD.md`, `doc/fs-layout.md`, `doc/lmfs-spec.md`, `doc/demo.md`, `doc/live-cd.md`, `doc/iso9660-eltorito.md`.

## Highlights (by week)
| Weeks | Delivered |
|---|---|
| 1–4 | boot, protected mode, drivers, FAT12/16/32, shell |
| 5–6 | LMFS: superblock, inodes, bitmaps, directories, files with indirect blocks, create/read/write/delete/mkdir |
| 7–9 | ELF loader, user stack, `int 0x80` syscalls, paging, per-program address spaces, Ring 3, fault handling |
| 10 | ISO 9660 / El Torito, `mkiso`, live CD with RAM-disk system volume, Material-style GUI, resolutions, VMware SVGA |
| 11 | robustness (FAT cache, fsck, soak/stress tests, errno), libc pieces: putchar/printf/malloc/stdio, `execve`, `fork` |
| 12 | stdin, file writes, core utilities as programs, GUI syscalls, Explorer + Textpad, clean FS layout (`System/Sys`, `System/SysApp`, `Public/App`), multi-window user programs, 512 KB kernel limit, warning-free build, Final ISO, demo, LMFS spec |

## Known limits
* No installer yet (planned after 5.0: a Windows 95-style GUI installer that installs to the hard disk).
* Cooperative multitasking: a program that never yields or waits blocks the others (Ctrl+C kills the focused window's program).
* One window per program; user windows are drawn above the built-in ones.
* LMFS 1.0: files ≤ 270 336 bytes, directories ≤ 128 entries, no journal/timestamps (see `doc/lmfs-spec.md`).
* BIOS boot only; the CD must be on an IDE controller (no AHCI/SATA, no USB).
* The live CD is not persistent: `RAM0` is lost at reboot.

## Verification
`python3 tests/run_all.py` runs every QEMU-driven test in `tests/` in sequence (about 1–3 hours); `tools/lmfscheck.py` checks LMFS volumes independently of the kernel.
