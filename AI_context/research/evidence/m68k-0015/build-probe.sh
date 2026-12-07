set -ex
src=$PWD/AI_context/research/evidence/m68k-0015
target=/home/jaime/aros-build-mcpmaster-m68k/bin/amiga-m68k/AROS
dev=$target/Developer
cc=/home/jaime/aros-toolchain-b35/crosstools/m68k-aros-gcc
gen=/home/jaime/aros-build-mcpmaster-m68k/bin/linux-x86_64/tools/genmodule
mkdir -p /tmp/m68k-e1-probe
cd /tmp/m68k-e1-probe
mkdir -p proto inline defines clib
for action in writefiles writelibdefs writeincludes; do
    "$gen" -c "$src/m68kprobe.conf" "$action" m68kprobe library
done
for part in start end; do
    "$cc" -O2 -I"$dev/include" -I. -include m68kprobe_libdefs.h -c "m68kprobe_$part.c" -o "$part.o"
done
"$cc" -O2 -I"$dev/include" -c "$src/decode.c" -o decode.o
"$cc" -nostartfiles -L"$dev/lib" start.o decode.o end.o "$dev/lib/libautoinit.a" -o m68kprobe.library
"$cc" -O2 -I"$dev/include" -I. -L"$dev/lib" "$src/client.c" -o m68kprobe
file m68kprobe.library m68kprobe
