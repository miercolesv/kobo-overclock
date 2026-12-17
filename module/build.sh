#!/bin/bash
# Build clara_oc.ko (speed test) and clara_opp.ko (everyday) from Kobo's published
# kernel source, then check every imported symbol against firmware 4.46.23852.
# Needs: Linux, curl, zstd, make, bc, python3 and an ARM cross compiler
# (Debian/Ubuntu: gcc-arm-linux-gnueabihf). Run from the repository root.
set -euo pipefail
export ARCH=arm CROSS_COMPILE=${CROSS_COMPILE:-arm-linux-gnueabihf-}
SRC=https://raw.githubusercontent.com/kobolabs/Kobo-Reader/f5d86fdab03d7206773933fe985a6b1d63616b52/hw/mt8113-libraC_vision7
mkdir -p build
fetch() {
    if [ ! -f "build/$1" ]; then
        curl -fLsS --retry 2 --proto =https "$SRC/$1" -o "build/$1.part"
        mv "build/$1.part" "build/$1"
    fi
    echo "$2  build/$1" | sha256sum -c --quiet
}
fetch kernel.tar.zst.part-aa e17e8787e61d082f49eb098036cb39f1766815c5674c9df5da350666e07c99c4
fetch kernel.tar.zst.part-ab c00ea64689b57dfa5175f2162b9dc2a1d8084b99a870c65f8fff5dc49596b01d
K="$PWD/build/linux/v4.9"
if [ ! -f "$K/kernel/module.c" ]; then
    cat build/kernel.tar.zst.part-{aa,ab} | zstd -dc | tar xf - -C build
fi
cp module/kernel.config "$K/.config"
rm -f "$K/Module.symvers"
# Objects whose exports the modules import. Their symbol CRCs come from this tree.
objects=(kernel/{module,panic,params,kallsyms,printk/printk,locking/rwsem}.o
 arch/arm/kernel/{armksyms,unwind,process}.o lib/{string,dump_stack}.o
 drivers/base/{cpu,power/opp/core}.o drivers/cpufreq/cpufreq.o drivers/clk/clk.o
 drivers/thermal/thermal_core.o kernel/workqueue.o kernel/time/{timer,time}.o)
flags="-Wno-attribute-alias -Wno-error=int-to-pointer-cast -Wno-error=attributes -march=armv7-a"
build=(make -C "$K" -j"$(nproc)" HOSTCFLAGS=-fcommon "KCFLAGS=$flags")
"${build[@]}" modules_prepare
"${build[@]}" "${objects[@]}"
(cd "$K"; "${CROSS_COMPILE}nm" "${objects[@]}") > build/exports.nm
python3 module/versions.py symvers > "$K/Module.symvers"
"${build[@]}" M="$PWD/module" modules
for m in clara_oc clara_opp; do
    "${CROSS_COMPILE}objcopy" --dump-section __versions=build/$m-versions.bin module/$m.ko
    "${CROSS_COMPILE}nm" -u module/$m.ko > build/$m-imports.nm
    "${CROSS_COMPILE}objcopy" --dump-section .modinfo=build/$m-modinfo.bin module/$m.ko
    python3 module/versions.py check $m
    "${CROSS_COMPILE}strip" --strip-debug -o build/$m.ko module/$m.ko
done
sha256sum build/clara_oc.ko build/clara_opp.ko
