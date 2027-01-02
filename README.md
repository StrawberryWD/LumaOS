# LumaOS 5.0

一个从零编写的业余 32 位 x86 操作系统（C、NASM）：BIOS 启动、保护模式、分页、Ring 3 用户程序、自研文件系统
（LMFS）以及 FAT12/16/32 和 ISO 9660、Material 风格的图形界面和命令行。
可以从硬盘镜像或 live ISO（El Torito）启动，支持 QEMU 和 VMware Workstation（固件选 BIOS）。

```
git clone https://github.com/StrawberryWD/LumaOS && cd LumaOS
./build.sh            # -> lumaos-5.0.img（硬盘）和 lumaos-5.0.iso（live CD）
./run.sh              # QEMU 从硬盘启动，Bochs BGA 8 位色（./run.sh vmware = VMware SVGA II 32 位色）
./run-cd.sh           # QEMU 从 ISO 启动
```

完整的构建步骤、依赖和测试说明见 **[BUILD.md](BUILD.md)**。
每个 [Release](https://github.com/StrawberryWD/LumaOS/releases) 都附带可直接使用的镜像
（`lumaos-5.0.iso`，以及带 `.vmx` 文件的 `LumaOS-5-vmware.zip`）。

## 功能

| 方面 | 内容 |
|---|---|
| 启动 | MBR + 4 扇区加载器（INT 13h 扩展，可退回 CHS）、El Torito 无仿真光盘加载器 |
| CPU / 内存 | GDT/IDT、PIC/PIT、分页、物理页框池、每个程序独立地址空间、`iret` 进入 Ring 3、`int 0x80` 系统调用 |
| 程序 | ELF32 `.sw` 文件、`fork` / `execve` / `wait`、`argc/argv`、环境变量与 `PATH`、小型 C 库（`libluma`） |
| 存储 | IDE PIO + ATAPI、MBR 分区、FAT12/16/32、LMFS（目录、位图分配、`fsck`）、ISO 9660、VFS |
| 图形界面 | Bochs BGA（8 位色）和 VMware SVGA II（32 位色）驱动，窗口层叠 / 拖动 / 最大化，顶栏，停靠栏（左 / 下 / 右 / 隐藏），PS/2 键盘鼠标 |
| 中文 | 简体、繁体、英文界面，中文终端和中文文件名（LMFS）。中文输入法尚未完成 |
| 图形程序 | `explorer.sw`（资源管理器）、`textpad.sw`（记事本）、`setup.sw`（安装程序）、`help.sw` / `version.sw` / `info.sw` |

更多资料：[计划.md](计划.md)（逐日计划和每天的成果）、[doc/release-notes-5.0.md](doc/release-notes-5.0.md)、
[doc/demo.md](doc/demo.md)、[doc/fs-layout.md](doc/fs-layout.md)、[doc/lmfs-spec.md](doc/lmfs-spec.md)、
[doc/installer-spec.md](doc/installer-spec.md)、[doc/live-cd.md](doc/live-cd.md)、
[doc/iso9660-eltorito.md](doc/iso9660-eltorito.md)、[doc/lmfs.txt](doc/lmfs.txt)（LMFS 设计日记）。部分资料仍是英文。

## 使用

图形界面启动后是一个空桌面。点停靠栏的**终端**图标（或按 **Ctrl+T**）打开命令行，输入 `help` 查看命令。
程序是 `.sw` 文件，通过 `PATH` 查找，所以 `ls`、`cat`、`explorer`、`textpad 文件名` 可以直接输入。
从光盘启动时，可写的根目录是 `RAM0`（从光盘载入的内存盘），光盘本身是只读的 `CD0`。

## 安装到硬盘

从 ISO 启动，打开左上角菜单 → **安装 LumaOS...**，按向导操作（欢迎、许可、磁盘、确认、安装、完成）。
安装程序会在第一块 IDE 硬盘上分区（MBR，类型 0x4C，活动）、格式化为 LMFS、复制并校验全部文件、写入加载器和内核，
最后才写 MBR。完成后取出光盘并点**完成**，机器重启后从硬盘启动（根卷 `HD0`）。
**安装程序会清除所选整块硬盘。**虚拟机里请使用 **IDE** 虚拟硬盘，暂不支持 SATA / NVMe。
发布包里的 `LumaOS-iso.vmx` 已经自带一块 64 MB 空白 IDE 硬盘。详见 `doc/installer-spec.md`。

## 源码结构

```
boot/        MBR、硬盘加载器、El Torito 光盘加载器（NASM）
kernel/      arch, core, mm, proc, exec, syscall, drivers, fs, gui, shell, env, lib
user/        用户空间：include/luma.h（ABI）、lib/（libluma）、programs/（*.c -> *.sw）
tools/       build_user.sh, mkfs.lmfs, mkiso.py, mkfont.py, isoinfo.py
resources/   LUMAOS.CFG（分辨率、主题、停靠栏位置等）
tests/       dayNN_test_*.py：用 QEMU 驱动的测试；run_all.py = 全量回归
doc/         设计文档和系统卷里的欢迎文件
```

## 需要注意的限制

* `kernel.bin` 必须小于 512 KB，内核 `.bss` 必须结束在 `0x300000` 之前（图形后备缓冲区）。
* 最多同时打开 6 个用户程序窗口（每个程序一个，协作式多任务：不调用 `win_event` / `win_present` / `yield` 的程序会卡住其他程序）。
* 文件名最长 55 字节（约 18 个汉字）。FAT 长文件名和光盘 Joliet 不支持。
* 没有声音、网络和多核支持。
* 停靠栏位置从光盘上的 `LUMAOS.CFG` 读取，在“设置”里的改动重启后不保留。
