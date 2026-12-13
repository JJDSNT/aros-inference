#!/bin/sh
# Internal build component. Invoke through the project Makefile.
set -eu
source=$1
output=$2
root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
mkdir -p "$output/compiler-scratch"
TMPDIR=$(CDPATH= cd "$output/compiler-scratch" && pwd)
export TMPDIR
export CCACHE_DISABLE=1
cc=${CC:-cc}
cxx=${CXX:-c++}
cross_flags=
case "${INFERENCE_LLAMA_SIMD:-off}" in
    off) simd=OFF; contract= ;;
    # No compiler FMA contraction, so host and AROS compilers round alike.
    avx2) simd=ON; contract=-ffp-contract=off ;;
    *) echo "INFERENCE_LLAMA_SIMD must be off or avx2" >&2; exit 1 ;;
esac
if [ "$#" -eq 3 ]; then
    cc=$3-gcc
    cxx=$3-g++
    cross_flags="-DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=x86_64"
fi
cmake -S "$source" -B "$output" $cross_flags \
    -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" \
    -DCMAKE_C_FLAGS="$contract" -DCMAKE_CXX_FLAGS="$contract" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
    -DLLAMA_BUILD_COMMON=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_TOOLS=OFF \
    -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_CURL=OFF \
    -DGGML_BACKEND_DL=OFF -DGGML_OPENMP=OFF -DGGML_NATIVE=OFF \
    -DGGML_CPU_ALL_VARIANTS=OFF -DGGML_LLAMAFILE=OFF \
    -DGGML_AVX=$simd -DGGML_AVX2=$simd -DGGML_AVX512=OFF \
    -DGGML_BMI2=OFF -DGGML_F16C=$simd -DGGML_FMA=$simd -DGGML_SSE42=$simd \
    -DGGML_BLAS=OFF -DGGML_VULKAN=OFF -DGGML_CUDA=OFF -DGGML_METAL=OFF
cmake --build "$output" --target llama --parallel "${BUILD_JOBS:-4}"
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -I"$source/include" -I"$source/ggml/include" \
    -c "$root/tests/e4/runtime-probe.c" -o "$output/runtime-probe.o"
libs="-lm"
if [ "$#" -eq 2 ]; then
    libs="-lm -ldl -pthread"
fi
"$cxx" "$output/runtime-probe.o" \
    "$output/src/libllama.a" "$output/ggml/src/libggml.a" \
    "$output/ggml/src/libggml-cpu.a" "$output/ggml/src/libggml-base.a" \
    $libs -o "$output/runtime-probe"
