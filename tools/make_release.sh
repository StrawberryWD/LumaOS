#!/bin/bash
# tools/make_release.sh <day-tag>  e.g.  tools/make_release.sh day102 [outdir]
# Packages the artifacts of the last `./build.sh` (the GUI build: lumaos-5.0.iso + lumaos-5.0.img) into
#   <outdir>/lumaos-5.0.iso, <outdir>/LumaOS-5-vmware.zip (.vmx x2 + vmdk + iso + README), <outdir>/SHA256SUMS
# Needs: zip, qemu-img.  outdir defaults to releases/<day-tag>.
set -e
cd "$(dirname "$0")/.."
tag=${1:?usage: tools/make_release.sh dayNN [outdir]}
out=${2:-releases/$tag}
n=${tag#day}
for f in lumaos-5.0.iso lumaos-5.0.img; do [ -f "$f" ] || { echo "missing $f (run ./build.sh first)"; exit 1; }; done
out=$(realpath -m "$out")
rm -rf "$out"; mkdir -p "$out"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cp lumaos-5.0.iso "$out/lumaos-5.0.iso"
cp lumaos-5.0.iso "$tmp/"; cp resources/vmware/*.vmx "$tmp/"
qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse lumaos-5.0.img "$tmp/lumaos-5.0.vmdk"
# DAY109: a blank IDE disk on ide0:0 of the ISO machine, the target for the installer
qemu-img create -q -f vmdk -o subformat=monolithicSparse "$tmp/install-target.vmdk" 64M
cat > "$tmp/README.txt" <<EOF
LumaOS 5.0 (Day $n) - VMware Workstation files
1) 双击 LumaOS-iso.vmx  -> 从 ISO 启动（固件 = BIOS，光驱 + 一块 64 MB 空白 IDE 硬盘 install-target.vmdk，用来安装系统；装好后取消光驱的“启动时连接”即从硬盘启动）
2) 双击 LumaOS-hd.vmx   -> 从硬盘 vmdk 启动（固件 = BIOS，不依赖 El Torito，用来区分“ISO 引导问题”还是“其它问题”）
若自己新建虚拟机：固件必须选 BIOS（不能是 UEFI），客户机系统选“其他”，光驱设为启动时连接，并把启动顺序设为 CD-ROM 优先。
EOF
(cd "$tmp" && zip -q -X "$out/LumaOS-5-vmware.zip" LumaOS-hd.vmx LumaOS-iso.vmx README.txt lumaos-5.0.iso lumaos-5.0.vmdk install-target.vmdk)
(cd "$out" && sha256sum LumaOS-5-vmware.zip lumaos-5.0.iso > SHA256SUMS)
ls -l "$out"
