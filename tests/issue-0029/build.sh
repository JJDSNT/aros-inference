#!/bin/sh
# Build the same AI-free fixture with borrowed and owner-held CRT bases.
set -eu
sdk=$1
generator=$2
output=$3
compiler=$sdk/bin/x86_64-aros-gcc
root=$(CDPATH= cd "$(dirname "$0")/../.." && pwd)
source=$root/tests/issue-0029
generated=$output/generated
include=$output/include
flags="-O2 -fno-pic -fno-pie -Wa,-mrelax-relocations=no"

mkdir -p "$generated" "$include/proto" "$include/clib" "$include/defines" "$include/inline" \
    "$output/legacy/Libs" "$output/owner/Libs" "$output/client/C"
"$generator" -c "$source/crtprobe.conf" -d "$generated" writefiles crtprobe library
"$generator" -c "$source/crtprobe.conf" -d "$generated" writelibdefs crtprobe library
"$generator" -c "$source/crtprobe.conf" -d "$include" writeincludes crtprobe library
for part in start end; do
    "$compiler" $flags -I"$include" -I"$generated" -include crtprobe_libdefs.h \
        -c "$generated/crtprobe_$part.c" -o "$output/$part.o"
done
"$compiler" $flags -Wall -Wextra -Werror -c "$source/library.c" -o "$output/library.o"
"$compiler" $flags -Wall -Wextra -Werror -c "$root/src/runtime/crt.c" -o "$output/owner.o"
for variant in legacy owner; do
    set --
    if [ "$variant" = owner ]; then
        set -- "$output/owner.o"
    fi
    "$compiler" -nostartfiles "$output/start.o" "$output/library.o" "$output/end.o" "$@" \
        "$sdk/guest/Developer/lib/libautoinit.a" -Wl,-Map,"$output/$variant.map" \
        -o "$output/$variant/Libs/crtprobe.library"
done
"$compiler" $flags -Wall -Wextra -Werror -I"$include" "$source/client.c" -o "$output/client/C/crtprobe"
