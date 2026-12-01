# LumaOS 5.0 file-system layout

Volumes (names are what `mounts` shows):

| Volume | What | Writable |
|---|---|---|
| `IDE3` | LMFS partition on the hard-disk image (development / installed system) | yes |
| `RAM0` | live CD only: the LMFS system image copied from the CD into RAM | yes, lost at reboot |
| `CD0`  | the boot CD (ISO 9660), system resources | no |
| `IDE0`…`IDE2` | FAT12 / FAT16 / FAT32 test volumes embedded in the disk image | yes |

System volume (`RAM0` on the CD, `IDE3` on the disk) — the same tree on both:

```
System/
  Sys/        ls cat cp rename rm mkdir rmdir create echo head wc          command-line tools (.sw)
  SysApp/     explorer textpad help version info                           GUI programs (.sw)
Public/
  App/        hello args winhello putc fileio ... (examples, third-party programs go here)
  Doc/        welcome.txt (CD only)
```

`PATH` is `.:IDE3/System/Sys:IDE3/System/SysApp:IDE3/Public/App:RAM0/System/Sys:RAM0/System/SysApp:RAM0/Public/App`;
a command that is not a built-in runs `NAME.sw` from the first directory that has it.
`System/Lib` (libraries) and the other directories of the final 9.0 layout (see 计划.md) do not exist yet.

The ISO itself (`CD0`):

```
BOOT/KERNEL.BIN   the kernel (≤ 512 KB)            BOOT/LMFS.IMG   the system volume image (becomes RAM0)
FONTS/SYS8X8.FNT  the font                         ETC/LUMAOS.CFG  resolution, theme, dock position, ...
ETC/FIXTURE.TXT   test data (read-only file tests)
```

Test fixtures (`fixture.txt`, `empty.txt`, `bigfile.txt`, `data.sw`, `err.sw`, `fsops.sw`, `kday*/`) exist only on `IDE3` of the
development disk image; they are not part of the CD's system volume.
