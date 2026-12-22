#!/bin/sh
set -eu

root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
compiler=$1
dev=$2
generator=$3
gcc_source=$4
ncnn=$5
backend=$6
output=$7
stage=$output/stage
sdk=$stage/Developer
generated=$output/generated
flags="-fno-pic -fno-pie -Wa,-mrelax-relocations=no"

# Keep the qualified module-local DWARF unwinder. The GCC source files can
# come from the locked GNU archive independently of the image build tree.
unwind=$output/unwind
mkdir -p "$unwind"
(
    cd "$gcc_source"
    sha256sum -c <<'SUMS'
85d055d087c6024db2510d87e4ac886f9bfffd20d4f97c0236abf93f734afaad  libgcc/unwind-dw2.c
829d2ac063e9f10c8304f52452a1fa07fbb79ff8b2a2233c971213dfb12e2149  libgcc/gthr-single.h
eb2bd5ea38d591bf4c31bd34951ecc15732333ed30d5aa66c9dbc09145e97b5e  libgcc/config/no-unwind.h
7bcfcd98002c2032cc65bf9907e3d2e0c33c973da0aacbcf8a76150ceed3fb65  libgcc/unwind-dw2-fde.h
SUMS
)
: > "$unwind/tconfig.h"
: > "$unwind/libgcc_tm.h"
cp "$gcc_source/libgcc/config/no-unwind.h" "$unwind/md-unwind-support.h"
cp "$gcc_source/libgcc/gthr-single.h" "$unwind/gthr-default.h"
plugin=$("$compiler-gcc" -print-file-name=plugin)
"$compiler-gcc" -O2 -fexceptions -fasynchronous-unwind-tables $flags \
    -DIN_GCC -DIN_LIBGCC2 -D__GCC_FLOAT_NOT_NEEDED -DUSED_FOR_TARGET -fbuilding-libgcc \
    -I"$unwind" -I"$plugin/include" -I"$gcc_source/libgcc" -I"$gcc_source/include" \
    -c "$gcc_source/libgcc/unwind-dw2.c" -o "$output/unwind-dw2.o"

mkdir -p "$generated" "$sdk/include/proto" "$sdk/include/clib" \
    "$sdk/include/defines" "$sdk/include/inline" "$sdk/include/libraries" \
    "$stage/Libs" "$stage/C"
conf=$root/src/inference.conf
cp "$root/include/libraries/inference.h" "$sdk/include/libraries/"
"$generator" -c "$conf" -d "$generated" writefiles inference library
"$generator" -c "$conf" -d "$generated" writelibdefs inference library
"$generator" -c "$conf" -d "$sdk/include" writeincludes inference library

for part in start end; do
    "$compiler-gcc" -I"$sdk/include" -I"$dev/include" -I"$generated" \
        -include inference_libdefs.h -c "$generated/inference_$part.c" \
        -o "$output/$part.o"
done
set --
if [ "${INFERENCE_TEST_ALLOCATIONS:-0}" = 1 ]; then
    set -- -DINFERENCE_TEST_ALLOCATIONS
fi
if [ "${INFERENCE_TRACE_REQUESTS:-0}" = 1 ]; then
    set -- "$@" -DINFERENCE_TRACE_REQUESTS
fi
if [ -n "${INFERENCE_LLAMA_BUILD:-}" ]; then
    : "${INFERENCE_LLAMA_SOURCE:?Set INFERENCE_LLAMA_SOURCE to the pinned runtime source tree}"
    set -- "$@" -DINFERENCE_ENABLE_LLAMA
    if [ "${INFERENCE_LLAMA_SIMD:-off}" = avx2 ]; then
        set -- "$@" -DINFERENCE_LLAMA_AVX2
    fi
    "$compiler-g++" -std=gnu++17 -O2 $flags "$@" -I"$sdk/include" -I"$dev/include" \
        -I"$INFERENCE_LLAMA_SOURCE/include" -I"$INFERENCE_LLAMA_SOURCE/ggml/include" \
        -c "$root/src/language/llama.cpp" -o "$output/language.o"
fi
if [ -n "${INFERENCE_ORT_LINK:-}" ]; then
    set -- "$@" -DINFERENCE_ENABLE_ORT
    for part in backend ort_bound_run; do
        "$compiler-gcc" -std=gnu11 -O2 $flags -I"$sdk/include" -I"$INFERENCE_ORT_LINK" \
            -c "$root/src/ort/$part.c" -o "$output/ort-$part.o"
    done
fi
# flags contains only the three fixed compiler switches above.
"$compiler-g++" -std=c++11 -O2 $flags "$@" -I"$sdk/include" -I"$dev/include" \
    -I"$ncnn/src" -I"$backend/src" -c "$root/src/inference.cpp" -o "$output/inference.o"
"$compiler-g++" -std=c++11 -O2 $flags -I"$ncnn/src" -I"$backend/src" \
    -c "$root/src/ncnn/graph.cpp" -o "$output/ncnn-graph.o"
for part in lif artifact; do
    "$compiler-gcc" -std=c11 -O2 -ffp-contract=off $flags -I"$dev/include" \
        -c "$root/src/snn/$part.c" -o "$output/$part.o"
done
# The library's own C runtime context (ISSUE-0029): defines PosixCBase,
# StdCBase and StdCIOBase so that the linklibs' autoinit objects stay out.
"$compiler-gcc" -std=gnu11 -O2 $flags -I"$sdk/include" -I"$dev/include" \
    -c "$root/src/runtime/crt.c" -o "$output/runtime-crt.o"
for part in requests worker mailbox context; do
    "$compiler-gcc" -std=gnu11 -O2 $flags "$@" -I"$sdk/include" -I"$dev/include" \
        -c "$root/src/async/$part.c" -o "$output/$part.o"
done
set --
if [ -n "${INFERENCE_LLAMA_BUILD:-}" ]; then
    set -- "$output/language.o" "$INFERENCE_LLAMA_BUILD/src/libllama.a" \
        "$INFERENCE_LLAMA_BUILD/ggml/src/libggml.a" "$INFERENCE_LLAMA_BUILD/ggml/src/libggml-cpu.a" \
        "$INFERENCE_LLAMA_BUILD/ggml/src/libggml-base.a" -lpthread -Wl,--wrap=atexit
fi
if [ -n "${INFERENCE_ORT_LINK:-}" ]; then
    set -- "$@" "$output/ort-backend.o" "$output/ort-ort_bound_run.o" \
        "@$INFERENCE_ORT_LINK/link.rsp" -Wl,--no-gc-sections
fi
"$compiler-g++" -nostartfiles -L"$dev/lib" "$output/start.o" "$output/inference.o" \
    "$output/end.o" "$output/lif.o" "$output/artifact.o" "$output/unwind-dw2.o" \
    "$output/requests.o" "$output/worker.o" "$output/mailbox.o" "$output/context.o" "$output/runtime-crt.o" \
    "$output/ncnn-graph.o" "$backend/src/libncnn.a" "$@" "$dev/lib/libautoinit.a" \
    "-Wl,-Map,$output/inference.map" -o "$stage/Libs/inference.library"
set --
if [ "${INFERENCE_TEST_ALLOCATIONS:-0}" = 1 ]; then
    set -- -DINFERENCE_TEST_ALLOCATIONS
fi
"$compiler-gcc" --sysroot="$dev" -std=gnu11 -O2 "$@" -I"$sdk/include" -I"$dev/include" -L"$dev/lib" \
    "$root/examples/inferencetest.c" "-Wl,-Map,$output/inferencetest.map" -o "$stage/C/inferencetest"
"$compiler-gcc" --sysroot="$dev" -std=gnu11 -O2 -I"$sdk/include" -I"$dev/include" -L"$dev/lib" \
    "$root/examples/snntest.c" "-Wl,-Map,$output/snntest.map" -o "$stage/C/snntest"
