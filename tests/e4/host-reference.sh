#!/bin/sh
# Linux reference for the E4 probe that uses the AROS libm.
# The AROS image takes expf, sinf and cosf from its stdc math sources
# (FreeBSD msun). glibc rounds some results differently, which changes
# ROPE and attention outputs. Linking the same sources here makes the host
# trace comparable bit for bit with hosted AROS, for scalar and SIMD builds.
#
# Usage: tests/e4/host-reference.sh LLAMA_SOURCE AROS_TARBALL OUTPUT
# LLAMA_SOURCE is the patched tree prepared by the project build, and
# AROS_TARBALL the pinned aros archive from ports/sources.tsv.
# INFERENCE_LLAMA_SIMD selects off (default) or avx2, as for the AROS build.
set -eu
source=$1
tarball=$2
output=$3
root=$(CDPATH= cd "$(dirname "$0")/../.." && pwd)
cc=${CC:-cc}
cxx=${CXX:-c++}
mkdir -p "$output"
output=$(CDPATH= cd "$output" && pwd)

math="$output/aros-math"
rm -rf "$math"
mkdir -p "$math"
tar -xzf "$tarball" -C "$math" --strip-components=5 --wildcards '*/compiler/crt/stdc/math/*'
objects=
for name in e_expf s_sinf s_cosf k_sinf k_cosf e_rem_pio2f k_rem_pio2; do
    # -Dlint drops rcsid strings that clash when sources include each other.
    "$cc" -O2 -fno-builtin -Dlint -I"$root/tests/e4/aros-libm" -I"$math" \
        -include "$root/tests/e4/aros-libm/prelude.h" -c "$math/$name.c" -o "$math/$name.o"
    objects="$objects $math/$name.o"
done
"$cc" -O2 -fno-builtin -c "$root/tests/e4/aros-libm/sincosf.c" -o "$math/sincosf.o"

CC=$cc CXX=$cxx sh "$root/build_support/build-llama.sh" "$source" "$output/llama"
"$cxx" "$output/llama/runtime-probe.o" $objects "$math/sincosf.o" \
    "$output/llama/src/libllama.a" "$output/llama/ggml/src/libggml.a" \
    "$output/llama/ggml/src/libggml-cpu.a" "$output/llama/ggml/src/libggml-base.a" \
    -Wl,--wrap=sincosf -lm -ldl -pthread -o "$output/runtime-probe-aros-libm"
echo "Host reference: $output/runtime-probe-aros-libm"
