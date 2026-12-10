#!/bin/sh
set -eu

if [ "$#" -ne 4 ]; then
    echo "usage: $0 <ncnn-20250503.tar.gz> <x86_64-aros compiler prefix> <hosted build root> <output directory>" >&2
    exit 2
fi

root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
archive=$(realpath "$1")
compiler=$(realpath -m "$2")
hosted=$(realpath "$3")
mkdir -p "$4"
output=$(realpath "$4")
stage=$output/stage
suffix=
if [ "${INFERENCE_TEST_ALLOCATIONS:-0}" = 1 ]; then
    suffix=-test
    stage=$output/stage-test
fi
sdk=$stage/Developer
generated=$output/generated
ncnn=$output/ncnn-20250503
generator=${AROS_GENMODULE:-"$hosted/tools/genmodule"}
dev=${AROS_DEVELOPER:-"$hosted/AROS/Developer"}
gcc_source=${GCC_SOURCE:-"$hosted/Ports/host/gcc/gcc-10.5.0"}
if [ "$("$compiler-gcc" -dumpmachine)" != x86_64-aros ] ||
   [ "$("$compiler-gcc" -dumpfullversion)" != 10.5.0 ]; then
    echo "E1 requires x86_64-aros GCC 10.5.0" >&2
    exit 2
fi
expected=3afea4cf092ce97d06305b72c6affbcfb3530f536ae8e81a4f22007d82b729e9
printf '%s  %s\n' "$expected" "$archive" | sha256sum -c -
tar -xzf "$archive" -C "$output"

set -- -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
    "-DCMAKE_C_COMPILER=$compiler-gcc" "-DCMAKE_CXX_COMPILER=$compiler-g++" \
    -DCMAKE_BUILD_TYPE=Release
for feature in OPENMP THREADS VULKAN RUNTIME_CPU AVX AVX2 AVX512 FMA BUILD_TOOLS \
    BUILD_EXAMPLES BUILD_BENCHMARK BUILD_TESTS PIXEL INT8 BF16; do
    set -- "$@" "-DNCNN_$feature=OFF"
done
layers=$(sed -n 's/^ncnn_add_layer(\([A-Za-z0-9_]*\).*/\1/p' "$ncnn/src/CMakeLists.txt" |
    tr '[:upper:]' '[:lower:]')
for layer in $layers; do
    case "$layer" in
        input|convolution|convolutiondepthwise|relu|pooling|padding|flatten|innerproduct|softmax) enabled=ON ;;
        *) enabled=OFF ;;
    esac
    set -- "$@" "-DWITH_LAYER_$layer=$enabled"
done
flags="-fno-pic -fno-pie -Wa,-mrelax-relocations=no"
cmake -S "$ncnn" -B "$output/backend" "$@" -DNCNN_DISABLE_PIC=ON \
    "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags"
cmake --build "$output/backend" --parallel "${BUILD_JOBS:-6}"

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
if [ -n "$suffix" ]; then
    set -- -DINFERENCE_TEST_ALLOCATIONS
fi
if [ "${INFERENCE_TRACE_REQUESTS:-0}" = 1 ]; then
    set -- "$@" -DINFERENCE_TRACE_REQUESTS
fi
if [ -n "${INFERENCE_LLAMA_BUILD:-}" ]; then
    : "${INFERENCE_LLAMA_SOURCE:?Set INFERENCE_LLAMA_SOURCE to the pinned runtime source tree}"
    set -- "$@" -DINFERENCE_ENABLE_LLAMA
    "$compiler-g++" -std=gnu++17 -O2 $flags "$@" -I"$sdk/include" -I"$dev/include" \
        -I"$INFERENCE_LLAMA_SOURCE/include" -I"$INFERENCE_LLAMA_SOURCE/ggml/include" \
        -c "$root/src/language/llama.cpp" -o "$output/language.o"
fi
# flags contains only the three fixed compiler switches above.
"$compiler-g++" -std=c++11 -O2 $flags "$@" -I"$sdk/include" -I"$dev/include" \
    -I"$ncnn/src" -I"$output/backend/src" -c "$root/src/inference.cpp" -o "$output/inference$suffix.o"
"$compiler-g++" -std=c++11 -O2 $flags -I"$ncnn/src" -I"$output/backend/src" \
    -c "$root/src/ncnn/graph.cpp" -o "$output/ncnn-graph.o"
for part in lif artifact; do
    "$compiler-gcc" -std=c11 -O2 -ffp-contract=off $flags -I"$dev/include" \
        -c "$root/src/snn/$part.c" -o "$output/$part.o"
done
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
"$compiler-g++" -nostartfiles -L"$dev/lib" "$output/start.o" "$output/inference$suffix.o" \
    "$output/end.o" "$output/lif.o" "$output/artifact.o" "$output/unwind-dw2.o" \
    "$output/requests.o" "$output/worker.o" "$output/mailbox.o" "$output/context.o" \
    "$output/ncnn-graph.o" "$output/backend/src/libncnn.a" "$@" "$dev/lib/libautoinit.a" \
    "-Wl,-Map,$output/inference$suffix.map" -o "$stage/Libs/inference.library"
set --
if [ -n "$suffix" ]; then
    set -- -DINFERENCE_TEST_ALLOCATIONS
fi
"$compiler-gcc" --sysroot="$dev" -std=gnu11 -O2 "$@" -I"$sdk/include" -I"$dev/include" -L"$dev/lib" \
    "$root/examples/inferencetest.c" "-Wl,-Map,$output/inferencetest$suffix.map" -o "$stage/C/inferencetest"
"$compiler-gcc" --sysroot="$dev" -std=gnu11 -O2 -I"$sdk/include" -I"$dev/include" -L"$dev/lib" \
    "$root/examples/snntest.c" "-Wl,-Map,$output/snntest$suffix.map" -o "$stage/C/snntest"
