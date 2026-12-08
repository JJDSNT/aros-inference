#!/bin/sh
# Usage: sh tests/e4/build-module.sh SOURCE AROS_BUILD COMPILER HOSTED_ROOT E1_UNWIND_OBJECT STAGE
set -eu
source=$1
runtime=$2
prefix=$3
hosted=$4
unwind=$5
stage=$6
root=$(CDPATH= cd "$(dirname "$0")/../.." && pwd)
sdk=$stage/Developer/include
object=$stage/objects
dev=$hosted/AROS/Developer
generator=$hosted/tools/genmodule
mkdir -p "$sdk/proto" "$sdk/clib" "$sdk/defines" "$sdk/inline" "$object" \
    "$stage/Libs" "$stage/C" "$object/compiler-scratch"
TMPDIR=$(CDPATH= cd "$object/compiler-scratch" && pwd)
export TMPDIR
config=$root/tests/e4/module.conf
"$generator" -c "$config" -d "$object" writefiles e4probe library
"$generator" -c "$config" -d "$object" writelibdefs e4probe library
"$generator" -c "$config" -d "$sdk" writeincludes e4probe library
for part in start end; do
    "$prefix-gcc" -I"$sdk" -I"$dev/include" -I"$object" -include e4probe_libdefs.h \
        -c "$object/e4probe_$part.c" -o "$object/$part.o"
done
flags="-fno-pic -fno-pie -Wa,-mrelax-relocations=no"
link_control=
if [ "${E4_MODULE_EXIT_CONTROL:-0}" = 1 ]; then
    flags="$flags -DE4_MODULE_EXIT_CONTROL"
    link_control=-Wl,--wrap=atexit
fi
"$prefix-g++" -std=gnu++17 -O2 $flags -I"$dev/include" \
    -c "$root/tests/e4/module.cpp" -o "$object/module.o"
"$prefix-gcc" -std=gnu11 -O2 $flags -I"$dev/include" -I"$source/include" -I"$source/ggml/include" \
    -Dmain=e4_runtime_probe_main -c "$root/tests/e4/runtime-probe.c" -o "$object/probe.o"
"$prefix-g++" -nostartfiles -L"$dev/lib" "$object/start.o" "$object/module.o" "$object/probe.o" \
    "$object/end.o" "$unwind" "$runtime/src/libllama.a" "$runtime/ggml/src/libggml.a" \
    "$runtime/ggml/src/libggml-cpu.a" "$runtime/ggml/src/libggml-base.a" \
    "$dev/lib/libautoinit.a" -lpthread -lm $link_control "-Wl,-Map,$object/e4probe.map" -o "$stage/Libs/e4probe.library"
"$prefix-gcc" -std=gnu11 -O2 -I"$sdk" -I"$dev/include" -L"$dev/lib" \
    "$root/tests/e4/module-client.c" -o "$stage/C/e4module"
