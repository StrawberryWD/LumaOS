# LumaOS live CD（Day 59-63）

```
BIOS ──El Torito 无仿真──▶ cdboot.bin（0x7C00，2048 B）                       Day 59
        │  按 Boot Info Table（LBA/长度）读取 KERNEL.BIN，每次 INT 13h AH=42h 读 16 扇区
        ▼
     内核 @0x10000  ◀── 启动信息 @0x600："LBI1"、驱动器号、media=1、内核和 LMFS 的 LBA+长度、ISO 扇区数
        │  kmain：boot_is_cd() → 跳过硬盘自检                                  Day 61
        ▼
     live_init()：                                                              Day 62/63
        在 4 个 IDE 位置做 ATAPI IDENTIFY PACKET → 找到 LBA 16 的 PVD 与启动信息相符的光驱
        挂载 ISO 9660  → CD0（只读）      → FONTS/SYS8X8.FNT、ETC/LUMAOS.CFG
        BOOT/LMFS.IMG  → 内存 0x600000（内存盘）→ 挂载 LMFS → RAM0（可写，当前根目录）
        启动图形界面 → live_apply_config()：分辨率、主题、桌面图标
```

ISO 布局（`tools/mkiso.py`，由 `build.sh` 生成）：`BOOT/CDBOOT.BIN`、`BOOT/KERNEL.BIN`、`BOOT/LMFS.IMG`、
`FONTS/SYS8X8.FNT`、`ETC/LUMAOS.CFG`。

运行：`qemu-system-i386 -cdrom lumaos-5.0.iso -boot d`（不需要硬盘）。可用命令：`mounts`、`cdinfo`、
`config`、`font`、`ls CD0/ETC`、`read CD0/ETC/LUMAOS.CFG`、`run hello.sw`。
