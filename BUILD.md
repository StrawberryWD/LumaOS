# 构建和测试 LumaOS 5.0

在 Ubuntu 24.04（x86-64）上验证过：gcc 13.3、NASM 2.16、QEMU 8.2。构建过程不下载任何东西。

## 依赖

```
sudo apt install build-essential gcc-multilib nasm python3 dosfstools mtools qemu-system-x86
```

| 工具 | 用途 |
|---|---|
| 支持 32 位的 `gcc`（`-m32`）、`ld`、`ar` | 内核和用户程序（`-ffreestanding`，不用宿主 libc） |
| `nasm` | 引导扇区、加载器、入口和中断桩 |
| `python3`（3.8+） | `tools/mkfs.lmfs`、`tools/mkiso.py`、`tools/mkfont.py` 和测试夹具 |
| `dosfstools`、`mtools` | 嵌入磁盘镜像的 FAT12/16/32 测试卷 |
| `qemu-system-i386` | 运行镜像和测试 |
| `qemu-img`（可选） | 把镜像转成 VMware 用的 `.vmdk` |
| Python `pillow`（可选） | 图形界面测试的截图 |

## 构建

```
./build.sh                    # 图形版  -> lumaos-5.0.img + lumaos-5.0.iso（目标文件在 build/）
LUMAOS_TEXT=1 ./build.sh      # 文本模式版，用于无界面调试 -> lumaos-5.0-text.img（build-text/）
LUMAOS_PAD_KERNEL=480000 LUMAOS_TEXT=1 ./build.sh   # 仅测试用：填充 kernel.bin
LUMAOS_FORCE_CHS=1 ./build.sh # 加载器不使用 INT 13h 扩展（测试 CHS 路径）
```

第一次构建会在 `tests/` 下生成文件系统夹具，之后保留。`LUMAOS_KEEP_FIXTURES=1` 表示不重新生成。

构建顺序：汇编 `boot/` → 编译 `kernel/` → 链接 `kernel.elf`（入口 `_start` 在 `0x10000`，`.bss` 在 `0x100000`）→
`kernel.bin`（必须小于 512 KB）→ `tools/build_user.sh` 构建 `libluma.a` 和全部用户程序 → `tools/mkfs.lmfs` 打包进
LMFS 卷的 `System/Sys`、`System/SysApp`、`Public/App` → 50 MB 磁盘镜像 → `tools/mkiso.py` 生成 live ISO。

添加用户程序：把 `name.c` 放进 `user/programs/`（需要 `int main(int argc, char **argv)` 和
`#include "../include/luma.h"`），如果不应放在 `Public/App`，在 `build.sh` 的 `prog_dir()` 里加上名字，然后重新构建。

## 运行

```
./run.sh [std|vmware]         # 在 QEMU 里运行硬盘镜像；Ctrl+Alt+G 释放鼠标
./run-cd.sh [vmware] [--hd]   # 启动 lumaos-5.0.iso（可同时挂上硬盘）
```

VMware Workstation：新建固件为 **BIOS**（不是 UEFI）的虚拟机，客户机系统选 “Other”，把 `lumaos-5.0.iso`
挂为光驱（光驱优先启动）。Release 里的 `LumaOS-5-vmware.zip` 已经带好 `.vmx` 文件。

## 测试

每个 `tests/dayNN_test_*.py` 在 QEMU 里启动镜像，通过 QEMU monitor 操作并读取屏幕或内存。先构建两种版本，再在仓库根目录运行：

```
./build.sh && LUMAOS_TEXT=1 ./build.sh && ./build.sh      # 最后构建图形版
python3 tests/day77f_test_layout.py                         # 运行某一天的测试（约一两分钟）
```

测试对每项检查输出 `PASS` / `FAIL`，最后输出 `ALL PASS`。不要同时运行两个测试，有些测试会重建 `user-out/`。

## 安装程序测试

`tests/day86..91*_test_*.py` 覆盖磁盘探测、MBR、格式化、复制、写引导、图形向导和完整的首次启动流程
（`day91_test_firstboot.py`）。需要先构建图形版和文本版。

## 复现某个 Release

仓库里的 `releases/<tag>/` 保存该版本发布的 ISO 和 VMware 包；在对应提交上运行 `./build.sh` 可得到相同内容的
`lumaos-5.0.iso`。

## 常见问题

* `mkfs.fat and/or mtools not found`：安装 `dosfstools mtools`。
* `cannot find crt1.o` 或 `-m32` 报错：安装 `gcc-multilib`。
* 黑屏或停在 “Kernel loaded”：`kernel.bin` 太大或 `.bss` 超过 `0x300000`；用 `nm build/kernel.elf | grep _end` 检查。
* VMware 提示 “CPU disabled by the guest”：确认固件是 BIOS，并使用 Day 72 之后的版本。
