set -ex
root=$PWD
evidence=$root/AI_context/research/evidence/e1-probe
dev=/home/jaime/aros-build-mcpmaster-m68k/bin/amiga-m68k/AROS/Developer
sdk=/home/jaime/aros-toolchain-b35/crosstools/m68k-aros
gen=/home/jaime/aros-build-mcpmaster-m68k/bin/linux-x86_64/tools/genmodule
cd /tmp/m68k-ncnn-module
mkdir -p proto inline defines clib
for action in writefiles writelibdefs writeincludes; do
    "$gen" -c "$evidence/e1probe.conf" "$action" e1probe library
done
for part in start end; do
    "${sdk}-gcc" -O2 -m68020 -I"$dev/include" -I. -include e1probe_libdefs.h -c "e1probe_$part.c" -o "$part.o"
done
"${sdk}-g++" -std=c++11 -O2 -m68020 -I"$dev/include" -DPROBE_NCNN -c "$evidence/module.cpp" -o module.o
"${sdk}-g++" -std=c++11 -O2 -m68020 -D__BIG_ENDIAN__=1 -I/tmp/aros-inference-ncnn-generic-src/src -I/tmp/m68k-ncnn-reduced/src -c "$evidence/probe.cpp" -o probe.o
"${sdk}-g++" -nostartfiles -m68020 -L"$dev/lib" start.o module.o probe.o end.o /tmp/m68k-ncnn-reduced/src/libncnn.a "$dev/lib/libautoinit.a" -o e1probe.library
"${sdk}-gcc" -O2 -m68020 -I"$dev/include" -I. -L"$dev/lib" "$evidence/client.c" -o e1client
file e1probe.library e1client
