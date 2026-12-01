# LumaOS 5.0 demo script (power-on → GUI → Terminal)

Run it yourself: `qemu-system-i386 -m 256 -cdrom lumaos-5.0.iso -boot d` (or attach the ISO to a VirtualBox/VMware VM, BIOS firmware, IDE CD).
`tests/day82_test_demo.py` performs exactly these steps automatically (QEMU, std and vmware video) and regenerates the screenshots below.

| # | Do | You should see |
|---|----|----------------|
| 1 | Power on | BIOS → El Torito loader → kernel; the desktop appears with the dock on the left and **no window open** (`doc/demo/01-desktop.png`) |
| 2 | Dock → **Terminal** icon, type `ls RAM0/Public/Doc`, `hello`, `create RAM0/demo.txt`, `ls RAM0` | `welcome.txt`; `Hello from hello.sw`; `demo.txt` appears next to `Public/` and `System/` — the system volume is a writable RAM disk (`doc/demo/02-terminal.png`) |
| 3 | Dock → **Files** | Explorer window (a user-mode `.sw` program) lists the volumes; double-click a folder/file (`doc/demo/03-files.png`) |
| 4 | Dock → **Text** and type some text | Textpad opens as a second window beside Explorer; the title shows `*` = unsaved; `Ctrl+S` saves (`doc/demo/04-text.png`) |
| 5 | Dock → **Info** | A third window with system information (version, memory, drivers, volumes) (`doc/demo/05-info.png`) |
| 6 | `Esc` closes Info; click `[x]` on Textpad (`n` = discard) and Files | All user windows close and their memory is returned; the Terminal still works and `demo.txt` is still there |

Things worth showing on the side: `help` (GUI help window), `version`, Settings (dock position left/bottom/right/hidden, resolution, theme, window opacity),
dragging/maximizing/minimizing windows, `Ctrl+C` in the focused window to kill its program.

## What happens under the hood (one line per step)

1. BIOS reads the El Torito boot image → `boot/loader.asm` reads `BOOT/KERNEL.BIN` from the CD into 0x10000 → protected mode → `kmain`.
2. The kernel mounts `CD0` (ISO9660), copies `BOOT/LMFS.IMG` into RAM and mounts it as `RAM0` (LMFS); fonts and `ETC/LUMAOS.CFG` come from the CD.
3. The Terminal is a kernel window; `hello` is found through `PATH` (`…/Public/App/hello.sw`), loaded as an ELF into its own address space and entered at Ring 3; `write`/`exit` return through `int 0x80`.
4. Explorer/Textpad/Info are ordinary `.sw` programs that open windows through the `WIN_*` syscalls; the kernel draws them and queues input events for the focused one.
