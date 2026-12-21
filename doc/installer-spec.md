# LumaOS 安装器规格（Installer / Setup）— Day 85

目标：做一个 **流程仿 Windows 95、外观用 Material UI（圆角、扁平、强调色，和系统其余部分一致）的 GUI 安装向导**，它是 **用户态程序（Ring 3 的 `.sw`）**，
从 LumaOS 安装光盘启动后，把系统 **真正写到硬盘**，拔掉光盘后能从硬盘独立启动进入 Shell 和 GUI。

## 1. 两种模式

| | Live 模式 | 安装态（已装好） |
|---|---|---|
| 启动介质 | 光盘（El Torito），`boot_is_cd()==1` | 硬盘 MBR → loader → kernel |
| 根卷 | `RAM0`（光盘里的 LMFS.IMG 拷进内存）+ `CD0`（ISO9660） | `HD0`（硬盘上的 LMFS 分区） |
| 写盘 | 默认不写任何硬盘；只有 Setup 可以（见 §5） | 正常读写 `HD0` |
| 入口 | 桌面 / Dock 的 “Setup” 图标，程序 `System/SysApp/setup.sw` | 无 Setup（`boot_is_cd()==0` 时磁盘原始访问被拒绝） |

内核启动时的判断：`boot_is_cd()` → Live；否则扫描 `0x80` 号盘 MBR，找到 **类型 0x4C（LumaOS LMFS）** 的分区 → 挂载为 `HD0`。
找不到（开发用的无分区表镜像）则保持旧行为（IDE3 夹具），不影响现有测试。

## 2. 目标磁盘布局（安装后）

```
LBA 0          MBR：引导代码(≤446 B) + 分区表(4×16 B) + 0xAA55
LBA 1..4       HD loader（loader.asm，非 CDBOOT 版本，build.sh 限制 ≤ 4 扇区）；LBA 5 保留
LBA 6..1029    kernel.bin（固定 LBA，1024 扇区保留；“固定 LBA 引导 ≠ LMFS 文件”）
LBA 1030       安装记录扇区（魔数 "LINST1"，版本、日期、内核大小、校验和）
LBA 1031..2047 保留
LBA 2048..END  分区 1：类型 0x4C，Active(0x80)，LMFS 1.0 卷（doc/lmfs-spec.md）
```
- 分区起点固定 2048（1 MiB 对齐），大小 = 磁盘总扇区 − 2048。LMFS 卷按分区大小格式化。
- 卷内目录骨架沿用 `doc/fs-layout.md`：`System/Sys`、`System/SysApp`、`Public/App`、`Public/Doc`，
  另加 `System/Fonts`、`System/Etc`、`Administrator/`、`User/User_1/`（空目录，等 9.0 用户模型接管）。
- 启动用资源：`System/Fonts/sys8x8.fnt`、`System/Etc/lumaos.cfg`（Live 下来自 `CD0:FONTS/…`、`CD0:ETC/…`，
  安装态内核从 `HD0` 读取同样的东西）。

## 3. 五个阶段

每一阶段都有明确的输入、输出和失败策略。**只有第 5 阶段会改变“能不能开机”的状态。**

| # | 阶段 | 输入 | 输出 | 失败回退 |
|---|---|---|---|---|
| 1 | 探测 Probe | IDE 0/1 通道、ATA IDENTIFY | 磁盘列表（序号、型号、容量、现有分区表摘要） | 无可用磁盘 → 向导停在“选择磁盘”页并给出提示，什么都没写 |
| 2 | 分区 Partition | 选定磁盘、总扇区数 | 分区计划（起点 2048、大小）；此时 **只写内存里的计划**，不落盘 | 容量 < 最小值（16 MiB）→ 拒绝 |
| 3 | 格式化 Format | 分区计划 | 分区区域内写入全新 LMFS（超级块、位图、inode 表、根目录） | 写失败 → 报错，可重试；旧 MBR 仍在，磁盘原有引导不变 |
| 4 | 复制 Copy | 源：`RAM0` 树 + `CD0` 资源 | 目标 LMFS 内逐文件写入，**每个文件写完立刻读回比较**；进度条按字节推进 | 任一文件校验失败 → 停止，报告文件名，可重试（重新格式化后重来） |
| 5 | 引导写入 Boot-write | 校验通过的目标卷、光盘上的 MBR/loader/kernel | 依次写 kernel（LBA 6..）→ loader（LBA 1..5）→ 安装记录（LBA 1030）→ **最后写 LBA 0（MBR+分区表，Active）** ，再整体读回比对 | MBR 之前任何一步失败 → 磁盘仍然是原样（不可能半引导）；MBR 写入后比对失败 → 报错并提示重试，光盘仍可引导修复 |

### 安全原则（对应 计划.md “安装的安全性设计”）
1. **先复制校验，后切换引导**：第 3、4 阶段只动分区区域（LBA ≥ 2048），不碰 LBA 0–2047。
2. **最后才写 MBR**：LBA 0 的写入是唯一的高风险原子操作，排在最后一步，时间窗口最短。
3. **失败可重试**：引导标志没切换前可无限重跑；整个安装不留下“半成品但能启动”的状态。
4. 安装完成页明确提示 “请取出安装光盘并重启”，点击 **完成** 触发重启（`reboot` 系统调用）。

## 4. GUI 向导（Windows 95 式流程 + Material 外观）

用户态 `setup.sw`，使用 `WIN_OPEN/WIN_DRAW/WIN_EVENT` 画一个**固定大小的窗口**。**流程**沿用 Win95 向导（左侧步骤栏，右侧页面，底部 上一步/下一步/取消）；**外观**是 Material：主题底色、圆角卡片与按钮、蓝色强调色实心主按钮、步骤用圆点/对勾。页面顺序：

1. **欢迎**：“欢迎使用 LumaOS 安装程序”，[下一步 >] [取消]
2. **许可协议**：滚动文本，必须勾选 “我接受” 才能继续
3. **选择磁盘**：列出探测到的硬盘（型号 / 容量 / 现有分区），警告“将清除该磁盘全部数据”
4. **确认**：显示将要执行的操作摘要，[安装]（此处之前可随时 [< 上一步]/[取消]，不写盘）
5. **安装中**：两条进度条（总体、当前阶段）+ 当前文件名 + 阶段清单（探测/分区/格式化/复制/引导）✓
6. **完成**：成功 → “请取出安装光盘并重启” [完成]；失败 → 红色错误文本、[重试] [退出]

键盘：Enter = 默认按钮（下一步）、Esc = 取消（弹出确认）、空格勾选、↑↓ 滚动协议。鼠标：按钮按下态；窗口 [x] 同样弹出“退出安装？”确认。
启动入口：只有从光盘启动（Live）时，Logo 菜单里才有 “Install LumaOS...”。

## 5. 特权磁盘系统调用（用户态为何能写盘）

Ring 3 程序不能直接 `out` IDE 端口，新增受限系统调用（号接在 `SYSINFO 34` 之后）：

| 号 | 名称 | 作用 |
|---|---|---|
| 35 | `DISK_INFO(idx, out)` | 返回第 idx 块磁盘：总扇区数、型号字符串、分区表摘要；idx 越界返回 -1 |
| 36 | `DISK_READ(idx, lba, count, buf)` | 读扇区（count ≤ 128），buf 须在用户空间 |
| 37 | `DISK_WRITE(idx, lba, count, buf)` | 写扇区；**仅当内核处于 Live 模式（`boot_is_cd()`）才允许**，否则返回 -1（EPERM） |
| 38 | `SETUP_OP(op, arg)` | 高层操作（Day 87 起）：`PLAN`（算分区计划）、`WRITE_MBR`（光盘 BOOT/MBR.BIN 引导代码 + 类型 0x4C Active 分区表，写后读回比对）；之后加 格式化 / 复制 / 写引导区 |

复制引擎（Day 89）：`COPY_BEGIN`（BFS 扫描 RAM0 树，列出条目）→ 反复 `COPY_STEP`（目录 mkdir；文件 create+write+读回逐字节比对；返回 1 还有 / 0 完成 / <0 出错）→ `PROGRESS`（done/total/bytes/当前文件名）。额外条目：`System/Fonts/sys8x8.fnt`、`System/Etc/lumaos.cfg`（来自光盘 CD0）和目录骨架 `Administrator`、`User/User_1`。目标卷由内核直接持有（lmfs_vfs 只有一个全局挂载实例），不走 VFS。

光盘根上的引导素材（Day 87 起）：`BOOT/MBR.BIN`（512 B）、`BOOT/LOADER.BIN`（HD loader）、`BOOT/KERNEL.BIN`。分区计划与 MBR 内容都由内核自己算，用户态只能说“做哪一步”。

约束：读写都做边界检查（`lba+count ≤ 总扇区`）；安装态（从硬盘启动）一律拒绝 `DISK_WRITE`；
被写入的磁盘不得是当前启动盘之外的“光盘”。特权判断在内核里，不信任用户态传来的任何标志。

## 6. 内核挂载安装态系统卷

- `bootinfo`：`media==HD` 时调用 `hd_root_mount()`：读 LBA 0，校验 0xAA55，遍历 4 个分区项，选类型 0x4C 且 Active 的，
  `lmfs_vfs_mount(&ide0, start_lba)` → `vfs_register_mount_named(…,"HD0")`。
- 字体/配置：沿用 live.c 的加载流程，路径改为 `HD0:System/Fonts/sys8x8.fnt`、`HD0:System/Etc/lumaos.cfg`。
- PATH 与图标沿用 `System/Sys`、`System/SysApp`、`Public/App`，只是根卷换成 `HD0`。

## 7. 测试计划（QEMU）

| 日 | 内容 | 验收 |
|---|---|---|
| 85 | 本文档 | 文档含 5 阶段/布局/syscall 表，`tests/day85i_test_installerspec.py` 校验 |
| 86 | 磁盘探测 + DISK_INFO/READ/WRITE 受限调用 | Setup 的“选择磁盘”页能列出 QEMU 的目标盘与容量；安装态写被拒 |
| 87 | MBR 分区表 + Active | `lmfscheck`/`fdisk -l` 看到类型 0x4C、起点 2048、Active |
| 88 | 格式化目标分区为 LMFS | `lmfscheck --offset 2048` 通过 |
| 89 | 复制引擎 + 进度 + 读回校验 | 目标卷与 RAM0 文件数/大小一致，`lmfscheck` 通过 |
| 90 ✅ | 引导写入（`SETUP_OP_BOOT`）+ 安装态启动（hdroot）+ 完成页 Finish 重启（`SETUP_OP_REBOOT` 8） | 只带硬盘（无光盘）启动 QEMU 到达 Shell；向导全程安装后无光盘进入 GUI 桌面（`tests/day90_test_bootwrite.py`、`day90b_test_setupboot.py`） |
| 91 ✅ | 首次启动配置 + 完整 GUI 流程 | 光盘安装 → 重启 → 无光盘进入 GUI 桌面，`HD0` 可读写；全流程无报错 |

## 8. 范围之外
**当前只支持 IDE（ATA）主通道主盘**（内核只有 ide.c 一个磁盘驱动）。虚拟机里把虚拟硬盘设成 IDE（VMware：硬盘类型选 IDE；VirtualBox：存储控制器选 PIIX4 IDE）。SATA(AHCI)/SCSI/NVMe 驱动不单独做 Day 91a：2026-12-06 决定与后期的 LMFS B 树等文件系统/存储扩展一起实现。

真实硬件的 SATA/NVMe、多分区/多系统引导、用户账户创建（等 Day 309～315）、网络安装。

## 9. Day 90 实现要点
- 默认 `PATH` 末尾加入 `HD0/System/Sys:HD0/System/SysApp:HD0/Public/App`（`ENV_VAL_MAX` 128→256）。
- 安装态启动 `hdroot_init()`：读 LBA 1030 安装记录 + MBR 分区，挂载为 `HD0`，跳过会写盘的夹具自测。
- 向导第 5 阶段调 `SETUP_OP_BOOT`；完成页 Finish 调 `SETUP_OP_REBOOT`。
- Day 90b 修复：①用户态 `getenv` 缓冲 128→256（PATH 变长后 Explorer 报 “textpad.sw not found in PATH”）；②已有用户程序（如 Explorer）在跑时，终端 `run` 不再嵌套 `elf_exec`（会把 CR3 换成内核页目录并清掉外层 fd/窗口 → VMware 三重错误），改为 `proc_spawn` 并行启动；测试 `tests/day90c_test_nested.py`。
- Day 91b：用户窗口最大化/还原/拖角后，内核按新客户区重建画布并发 `WE_RESIZE`（a=宽 b=高）；textview（Info/Help/Version）、Explorer、Textpad 已处理；Setup 窗口大小固定、不处理。测试 `tests/day91b_test_maximize.py`。

## 10. Day 92：中文字库资源
- `resources/fonts/asc24.bin`（Day 95 起为**比例字宽**：前 256 字节是各字符的字宽表，后接 256×72 B 的 λ×24 点阵；共 18688 B）与 `hzk24.bin`（94×94×72 B，GB2312 区位码索引，24×24）由 `tools/mkfont24.py` 用 Noto Sans CJK SC（SIL OFL 1.1）生成并提交进仓库；文件格式与经典 ASC24/HZK24 相同，可直接换成别的同格式字库。
- 光盘：`FONTS/ASC24.BIN`、`FONTS/HZK24.BIN`（原 `FONTS/SYS8X8.FNT` 保留，英文界面不变）。
- 安装到硬盘：`System/Fonts/asc24.bin`；`hzk24.bin` 超过 LMFS 1.0 的单文件上限（8 直接块 + 1 索引块 = 264 KB），拆成 4 段 `hzk24.bin.0..3`（各 159048 B = 2209 个字形，段号 = 字形序号 / 2209）。LMFS 扩展（B 树等）后可合并为一个文件。
- 繁体（正體中文）字形尚未生成，留到后面的语言包日。

## 11. Day 93：内核加载 24 点阵字库
- `kernel/lib/font24.c/h`：`font24_load_cd()`（光盘 `FONTS/ASC24.BIN` + `HZK24.BIN`，按 64 KB 块读入）、`font24_load_hd()`（`System/Fonts/asc24.bin` + `hzk24.bin.0..3`，按段拼接），加载后校验（`A`、`中` 有点阵，空格为空）并计算 FNV-1a 校验和；`font` 命令显示 `Font24` 与校验和。
- 字库放在固定内存区（arena）`0x00800000..0x008A8000`（672 KB，低于 16 MB，所有进程页目录里都恒等映射，GUI 在任何进程运行时都能读）；页框池 `PMM_BASE` 因此从 `0x800000` 移到 `0x8A8000`，页框总数 2048 → 1880（`day54/day76` 里的数字同步改了）。
- 最小内存：QEMU `-m 32` 已验证（光盘启动）。

## 12. Day 94：`font_get_glyph()`
- `font_get_glyph(cp, &g)`：Unicode 码点 → `glyph24_t{w,h,bytes_per_row,bits}`。ASCII 32..126 取 asc24（12×24）；GB2312 字符（7445 个：汉字、全角标点、符号）取 hzk24（24×24）；其他返回 -1（调用方以后画“缺字框”）。
- Unicode → GB2312 区位索引表由 `tools/mkgbtable.py` 生成 `kernel/lib/gb2312_table.c`（按 Unicode 排序，二分查找）。
- `font_utf8_next()`：UTF-8 解码（非法/截断序列 → U+FFFD）。
- 调试命令：`glyph A`、`glyph U+4E2D [0|1]`（0 = 上半、1 = 下半，控制台只有 25 行）、`glyph -t`（自检：UTF-8 解码 + 全部 7445 个表项都能取到字形；唯一的空白字形是 U+3000 全角空格）。

## 13. Day 95：屏幕显示任意字形
- **O(1) 查表**（替换 Day 94 的二分查找）：`tools/mkcharmap.py <charset>` 生成两级页表——`page[cp>>8]` 得到页号，`data[页号*256 + (cp&255)]` 得到字形序号+1（0 = 无字形），两次数组读取，与字符集大小无关（GB2312 7445 字 / 97 页 / 50 KB；Big5 13706 字 / 99 页，同样 50 KB）。**正體中文**以后只需 `mkcharmap.py big5` + 一个 `hzk24t.bin`，在 `font24.c` 里换 `g_cjk` 指向的 `charmap_t`，查找路径不变。
- **比例 ASCII**：`asc24.bin` 每个字符有自己的宽度（空格 6、i 7、A 14、m 21…，最大 24），`glyph24_t.w` 每字形不同；之前定宽 12 会把 m/W/O 截掉。
- 绘制：`font24_draw_text_with(px, x, y, utf8, color)`（按回调逐点画，屏幕用 `vga_put_pixel`，用户窗口用画布 put）；缺字画空心框；`'\n'` 行距 26。用户态 `win_text24(x, y, color, utf8)`（WD_TEXT24 = 7）；示例程序 `zhdemo.sw`。
- 测试 `tests/day95_test_draw.py`：页表与区位公式对 7445 个字全部一致；屏幕截图里每个字形与字库文件逐像素一致。
- 尚未做：窗口标题 / 菜单 / 终端等内置界面的汉字（Day 96 起）。

## 14. Day 96：Big5 正體中文 + 中英混排
- 字库 `hzk24t.bin`：13706 个正體字（Noto Sans CJK TC），**按 Unicode 码点排序，字形序号 = 名次**（紧凑，无空洞），986832 B。`mkcharmap.py big5` 生成 `charmap_big5.c`（99 页，同样两次数组读取）。
- `font24.c` 用 `charset_t` 表（`zh-CN`/`zh-TW`：charmap、光盘路径、硬盘路径、字数）；`font24_select(id)` 运行时换 CJK 字库，失败保留旧字库。校验和 = FNV-1a(asc24 + 当前 hzk)。
- 内存：字库 arena 扩到 1 MB（`0x800000..0x900000`），`PMM_BASE` = `0x900000`，页框 1880 → 1792。
- 安装器：`hzk24t.bin` 按 159048 B 切成 7 份（`.0`–`.6`，最后一份 32544 B）；`cdsplit` 泛化为按文件大小算份数。
- 命令：`lang`（显示当前语言）、`lang zh-TW` / `lang zh-CN`、`font` 显示字符集。
- 注意：「繁」在 GB2312 里也有；纯繁体测试字用「體」(U+9AD4)。
- 测试：`day96_test_lang.py`（charmap 与字库一致、光盘/已安装硬盘切换、位图与主机渲染一致）、`day96_test_gui.py`（zh-TW 下 zhdemo 逐像素一致）。

## 15. Day 97：GUI 标题/菜单中文 + 简繁互为后备
- **两套字库同时常驻**：arena 扩到 2 MB（`0x800000..0xA00000`：asc24 | hzk24 | hzk24t = 1641712 B），`PMM_BASE` = `0xA00000`，页框 1792 → 1536（day54/76/93 的数字同步）。zh-TW 字库缺失（旧安装）时只有 zh-CN，照常启动。`lang zh-TW` 现在只是改优先级并重算校验和，瞬时完成。
- **后备顺序**：`font_get_glyph(cp)` = ASCII 表 → 当前字符集的 charmap → 另一套的 charmap → 失败（画方框）。每一步都是 O(1) 两次数组读取，没有循环扫字库。例：zh-CN 下「體」取自 zh-TW 字库，zh-TW 下「亚」取自 zh-CN 字库；两边都没有的（如 U+9FA5）仍是方框。
- **缩放绘制**：窗口标题栏只有 16 px、菜单栏 20 px，放不下 24 点阵；`font24_draw_text_scaled_with(px,x,y,s,color,H)` 把 24×24 字形按面积覆盖率缩到 H px（输出像素 ← 对应源块，墨点 ≥ 40 % 即点亮，纯整数运算）。GUI 用 H = 14，字宽 = (w·14+12)/24（汉字 14 px）。
- **界面语言**（`kernel/lib/i18n.c`）：控件文字的 key 仍是英文（窗口标题还要当查找键，不能改），绘制时 `ui_tr()` 按当前字符集翻成简体/正體（精确匹配，或 `Terminal 2` 这样的「key + 空格 + 余下」）。`ui zh|en` 切换，默认英文；英文且纯 ASCII 时仍走原来的 8×8 字体，像素完全不变；含非 ASCII 的文字（如 zhdemo 的窗口标题）在英文界面下也自动用新字体。
- 接入点：菜单栏（App 名、Help）、下拉菜单项、Dock 悬停提示、桌面图标标签、窗口标题栏、最小化标签。宽度计算全部改为 `gui_text_w()`（不再是 `strlen*8`）。
- 测试：`day97_test_chrome.py`（GUI 截图与主机端缩放算法逐像素一致：菜单栏、Help 下拉；简体与正體）；`day96_test_lang.py` 更新为后备行为。
- 尚未做：Settings / Info 等窗口内容的中文（Day 102）、字形缓存（Day 98，现在每帧重新缩放）。

## 16. Day 98：字形缓存 + HiDPI 界面
- **字形缓存**（`font24.c`）：缩放后的位图只依赖「源字形 + 目标高度」，却在 Day 97 里每帧、每个字都重新做面积采样。现在 512 项直接映射表，键 = （24 点阵源位图的地址, H）。源地址同时决定了字形和它来自哪套字库，所以 `lang` 切换不需要清缓存（优先级变了，解析出的地址就变）。一次探测 = 一次乘法 + 移位 + 两次比较，冲突就重算，没有链表、没有分配。字库重新加载时清空。`font` 显示命中/未命中计数；`font -b` 基准：同一批标签 300 轮，冷（每轮清缓存）对热（缓存命中）——QEMU 里约 215 ms 对 45 ms。
- **HiDPI**（`ui hidpi on|off`，默认关）：用户反馈标题字太小。开启后菜单栏/标题栏 30 px、下拉项 28 px、悬停提示 32 px，文字用 24 点阵的**原尺寸**（缩放比例 24/24，位图一一对应，不模糊）；标题栏按钮随标题栏垂直居中，Logo 宽度、Help 位置、弹出菜单宽度都按实际文字宽度计算（`MB_LOGO_W` 不再是常数 78）。`TITLEBAR_H` / `MENUBAR_H` 变成表达式 `(g_hidpi ? 30 : 16)`，所有窗口布局、命中测试自动跟随；`gui_set_hidpi()` 重新排布所有窗口（用户窗口收到 `WE_RESIZE`）。关闭后与原来的 20 px 菜单栏逐像素一致（测试验证）。
- 注意：`ui zh` 时 Logo 的 "LumaOS" 也改用缩放字体，宽度随之变化（Day 97 的固定 84 px 起点不再成立）。
- 尚未做：HiDPI 只放大「窗口框架」（标题栏、菜单栏、菜单、Dock 提示）；Terminal / Settings / Info 内容的字体在 Day 99–103；开关还没放进 Settings，也没有写入配置文件（每次开机默认关）。
- 测试：`day98_test_cache.py`（`font -b` 冷/热 ≥ 3×；HiDPI 菜单栏、下拉菜单逐像素一致；关闭后菜单栏与原来逐像素相同）。

## 17. Day 98c：14 px 清晰 UI 字库
- 反馈：24 点阵缩到 14 px 太糊，HiDPI 的 24 px 又太大。缩小位图（面积采样+阈值）本质上会丢笔画；改为**直接用 FreeType 在 14 px 渲染并 hinting**（`ImageDraw.fontmode = "1"`，单色光栅器，笔画对齐像素网格），像 Windows XP 的 SimSun/Tahoma 点阵那样清晰。
- `tools/mkfont14.py` 生成：`asc14.bin`（256 个宽度字节 + 256×32 B，8448 B，比例 ASCII）、`hzk14.bin`（GB2312 94×94×32 B = 282752 B）、`hzk14t.bin`（13706 个 Big5 字 × 32 B = 438592 B）。字形放在 **16×16 格**（每行 2 字节，MSB 在左），汉字前进 15 px（14 px 字 + 1 px 间隔），行高足够放进 16 px 标题栏（墨迹在第 1–14 行）。
- 与 24 点阵共用同一套 charmap（字形序号相同），后备规则也相同：当前字符集 → 另一套 → 方框。
- 内存：arena 再扩到 3 MB（`0x800000..0xB00000`，全部常驻 = 24 点阵 1641712 B + 14 px 729792 B），`PMM_BASE` = `0xB00000`，页框 1536 → 1280。
- 安装器：`asc14.bin` 单文件；`hzk14.bin` 拆 3 份、`hzk14t.bin` 拆 4 份（每份 131072 B = 4096 字形，最后一份较短）；新增 `cdsplit32` 类型。14 px 字库缺失时 GUI 自动退回 Day 97 的缩放 24 点阵。
- GUI：`gui_text()` 恒用 14 px 字库（含纯英文，菜单栏的 "LumaOS" 也是，Logo 宽度随字宽）；文字顶端按 8×8 约定给出、16 行格子垂直居中。下拉菜单项 15 → 18 px，Dock 提示 16 → 20 px（16 行的格子需要余量）。`ui hidpi on`：菜单栏 26、标题栏 24、菜单项 24、提示 24，字不变。
- 测试 `day98c_test_ui14.py`：菜单栏/Help 下拉在英文、简体、正體、HiDPI 下与主机渲染逐像素一致；关闭 HiDPI 后菜单栏恢复；`font -b` 冷/热。Day 97 的缩放字体测试已移到 `tests/retired/`。
- **文字不得超出边框**：`gui_text()` 带裁剪——设置 `g_clip_w` 后，过长文字截成「能放下的最长 UTF-8 前缀 + `..`」（不会切半个汉字）。已用于窗口标题（让出三个按钮的宽度）与桌面图标标签。测试 `day98c_test_clip.py`（`zhdemo -long` 开超长标题窗口，英文/简体/正體均检查标题墨迹离按钮 ≥ 4 px）。
- **鼠标卡顿修复**：GUI 主循环只在 `present()` 里短暂开中断，PS/2 辅助口（IRQ12）会饿死，表现为 vmware 显示模式下点击丢失。新增 `mouse_poll_drain()`（关中断、最多 16 次轮询 0x64 的 AUX 位并调用 `mouse_irq_handler`），在 `gui_modal_pump()` 开头调用。day85 vmware 变体与 day91b 恢复通过。

## 18. Day 99：终端中文显示

- 终端行仍按 UTF-8 **字节**存储（每字节一个颜色，取首字节颜色）；`terminal_putchar` 不再把一个多字节字符拆到两条存储行（行尾不足 4 字节时先换行）。
- `ui zh` 且 14 px 字库已载入时，`terminal_render` 走 CJK 路径：单元格 8×16，ASCII 占 1 格（`kernel/lib/asc8x16.h`，由 `tools/mkmono16.py` 用 DejaVu Sans Mono 13 px 生成，内嵌在内核里，无需安装文件），其他字符占 2 格（`font14_cell_char`：14 px 汉字字形，简/繁优先与后备规则同 GUI，缺字画空心框）。
- 换行以“格”为单位：`z_rows/z_pos/z_draw` 三个辅助函数；一个字符放不下就整体移到下一行；输入行（提示符 + 键入内容）与光标（2×16 竖条）同样按格定位。滚动条/滚动偏移沿用行为单位，行高 16。
- 英文界面（`ui en`）保持原 8×9 终端，不改变既有测试的几何。
- `zhtext` 命令输出固定的中文示例行（键盘暂无输入法，测试用）。测试 `day99_test_term.py`：整行与主机渲染逐像素一致（zh-CN / zh-TW 优先）、行距 16、长行在格边界换行、`ui en` 恢复经典终端。

## 19. Day 100：终端滚动

- `scroll_offset` 以**显示行**为单位（从底部往上数），渲染时按当前窗口宽度精确夹紧到 `vrows - visible_rows`，因此换行行多、窗口缩放时都不会出现“空白窗口”或跳行。`terminal_scroll` 的上限放宽为 `total_lines*8`，真正的上限交给渲染端。
- PgUp/PgDn 一次翻 `vis_rows - 1` 行（`terminal_t.vis_rows` 由最近一次渲染写入，未渲染过时退回 5 行）；`terminal_newline` 在已回看（offset > 0）时把 offset +1，使新输出不会把正在看的内容顶走。
- 测试 `day100_test_scroll.py`（`ui zh`，16 px 行高）：PgUp 后内容整行（16 px 倍数）下移一页−1、回看到顶被夹紧、PgDn 回底与原画面逐像素一致。

## 20. Day 101：窗口按钮

- `WIN_BTN_W/H` 变为 `(g_hidpi ? 16 : 12)`；圆盘半径 = 宽/2−1，命中盒同步变大（`chrome_button_at`、最大化/最小化命中判断都用同一宏）。
- HiDPI 下的图案：关闭 = 6×6 叉（2 px 线），最大化 = 8×8 的 2 px 外框（还原时为两个叠放的方框），最小化 = 8×2 横条；经典模式像素不变。
- 测试 `day101_test_buttons.py`：经典圆盘 11 px，HiDPI 15 px、间隔一致、叉为白色，点击绿盘能最大化，`ui hidpi off` 恢复。

## 21. Day 102：Settings / Info 中文化

- 默认语言改为中文（`g_zh = 1`，字库载入后生效；`ui en` / Settings 里的 EN 切回英文）。
- Settings（`window2.c`）所有标签经 `gui_ui_text()`（= 带翻译的 14 点阵文字）绘制；`kernel/lib/i18n.c` 新增 13 条译文。“语言”行为三段 **EN | 简体中文 | 正體中文**（原生名称，不翻译）；点中文段先 `font24_select("zh-CN"|"zh-TW")` 再 `ui_set_lang(1)`，字库载入失败则保持原语言。
- `sysinfo.c`：version / info / help 文字由 `L(en, 简, 繁)` 按界面语言和字库字符集生成；`cmd_zh[]` 给每条 shell 命令的说明提供简/繁译文，找不到的回退英文。中文用 `\t` 分列（14 点阵字体的 ASCII 是比例宽度，不能用空格对齐）。
- `win_text14`（`WD_TEXT14 = 8`）：用户程序可以用与窗口/菜单同款的 14 点阵字体画 UTF-8 文字；`textview.h` 检测到非 ASCII 就用它（18 px 行距，`\t` 起 128 px 的第二列），纯英文仍用 8×8 字体，画面不变。内核 `printf` 会把 `\n` 变成 `\r\n`，文字视图把 `\r` 当行结束。`SYS_SYSINFO` 缓冲 4096 → 8192（中文约 3 字节/字）。
- 测试 `day102_test_i18n.py`：默认中文、Help/Version/Info 中文窗口（行数/行距）、英文模式保持 8×8、简繁体窗口不同、Settings 三段语言开关（EN / 正體中文 / 简体中文）。
- 顺带修了随时间过时的旧测试：页框池大小（2048 → 现为 1280，改为“全部空闲”）、day58b / day58c 的开环鼠标移动（改用读取内核鼠标坐标的闭环 `move_to`）、day50 的 help 检查（命令表比 25 行文本屏长）。
- Release：`tools/make_release.sh` 从构建产物打包 ISO + VMware 包 + `SHA256SUMS`；`release.yml` 在计划里最新 ✅ 的那一天还没有 Release 时，由 CI 从源码构建并发布（二进制不必手工提交）。

