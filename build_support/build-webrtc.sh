#!/bin/sh
# Build the experimental static APM client in a persistent work directory.
set -eu
if [ "$#" -ne 5 ]; then
    echo "usage: $0 <x86_64-aros-prefix> <Developer> <work-dir> <abseil.tar.gz> <webrtc.tar.xz>" >&2
    exit 2
fi

prefix=$(realpath "$1-gcc")
prefix=${prefix%-gcc}
sdk=$(realpath "$2")
mkdir -p "$3"
work=$(realpath "$3")
absl_archive=$(realpath "$4")
webrtc_archive=$(realpath "$5")
root=$(CDPATH="" cd -- "$(dirname "$0")/.." && pwd)
jobs=${VOICE_BUILD_JOBS:-4}

printf '%s  %s\n' \
    91ac87d30cc6d79f9ab974c51874a704de9c2647c40f6932597329a282217ba8 "$absl_archive" \
    2365e93e778d7b61b5d6e02d21c47d97222e9c7deff9e1d0838ad6ec2e86f1b9 "$webrtc_archive" |
    sha256sum -c -

prepare() {
    archive=$1
    source_dir=$2
    patch_file=$3
    if [ ! -f "$source_dir/.voice-patched" ]; then
        mkdir "$source_dir"
        tar -xf "$archive" -C "$source_dir" --strip-components=1
        patch --batch --fuzz=0 -d "$source_dir" -p1 < "$patch_file"
        touch "$source_dir/.voice-patched"
    fi
}
prepare "$absl_archive" "$work/absl" "$root/tests/voice/ports/abseil-aros.patch"
prepare "$webrtc_archive" "$work/webrtc" "$root/tests/voice/ports/webrtc-aros.patch"

cmake -S "$work/absl" -B "$work/absl-build" -G Ninja \
    -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
    -DCMAKE_CXX_COMPILER="$prefix-g++" \
    "-DCMAKE_CXX_FLAGS=--sysroot=$sdk -Wa,-mrelax-relocations=no" \
    -DCMAKE_CXX_STANDARD=17 -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$work/absl-install" -DABSL_ENABLE_INSTALL=ON \
    -DABSL_PROPAGATE_CXX_STD=ON -DTHREADS_PREFER_PTHREAD_FLAG=ON
cmake --build "$work/absl-build" -j "$jobs"
cmake --install "$work/absl-build"

cat > "$work/cross.ini" <<CONFIG
[binaries]
c = ['$prefix-gcc', '--sysroot=$sdk']
cpp = ['$prefix-g++', '--sysroot=$sdk']
ar = '$prefix-ar'
strip = '$prefix-strip'
pkg-config = 'pkg-config'

[host_machine]
system = 'aros'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'

[properties]
needs_exe_wrapper = true
pkg_config_libdir = '$work/absl-install/lib/pkgconfig'

[built-in options]
c_args = ['-Wa,-mrelax-relocations=no']
cpp_args = ['-Wa,-mrelax-relocations=no']
CONFIG
if [ ! -f "$work/aec3-build/build.ninja" ]; then
    meson setup "$work/aec3-build" "$work/webrtc" --cross-file "$work/cross.ini" \
        --buildtype=release --wrap-mode=nodownload -Ddefault_library=static -Db_staticpic=false
fi
ninja -C "$work/aec3-build" -j "$jobs"

"$prefix-gcc" --sysroot="$sdk" -std=gnu11 -O2 -Wall -Wextra -Werror \
    -Wa,-mrelax-relocations=no -I"$root/src/voice" -DVOICE_REPLAY_AEC3 \
    -c "$root/tests/voice/aec_native.c" -o "$work/aec-native.o"
"$prefix-g++" --sysroot="$sdk" -std=gnu++17 -O2 -Wall -Wextra -Werror \
    -Wa,-mrelax-relocations=no -I"$root/src/voice" -isystem "$work/webrtc/webrtc" \
    -isystem "$work/absl-install/include" -DWEBRTC_POSIX \
    -c "$root/tests/voice/aec3_engine.cpp" -o "$work/aec3-engine.o"
export PKG_CONFIG_LIBDIR="$work/absl-install/lib/pkgconfig"
unset PKG_CONFIG_PATH
# pkg-config emits separate linker arguments.
libs=$(pkg-config --static --libs absl_base absl_flags absl_strings absl_synchronization absl_bad_optional_access)
# shellcheck disable=SC2086
"$prefix-g++" --sysroot="$sdk" -o "$work/aec-aec3" "$work/aec-native.o" "$work/aec3-engine.o" \
    "$work/aec3-build/webrtc/modules/audio_processing/libwebrtc-audio-processing-1.a" $libs -lpthread -lm

for source in apps/dialogue-capture.c apps/voice-audio.c apps/voice-playback.c tests/voice/webrtc_vad_host.c \
        tests/voice/ahi_pcm_input.c src/voice/endpoint.c; do
    object=$work/$(basename "$source" .c).o
    "$prefix-gcc" --sysroot="$sdk" -std=gnu11 -O2 -Wall -Wextra -Werror \
        -Wa,-mrelax-relocations=no -I"$root/src/voice" -I"$root/tests/voice" -I"$root/apps" -I"$work/webrtc/webrtc" \
        -c "$root/$source" -o "$object"
done
# The VAD subset is available in the same static archive.
"$prefix-g++" --sysroot="$sdk" -o "$work/webrtc-vad" "$work/webrtc_vad_host.o" \
    "$work/ahi_pcm_input.o" "$work/endpoint.o" \
    "$work/aec3-build/webrtc/modules/audio_processing/libwebrtc-audio-processing-1.a" \
    $libs -lpthread -lm

# shellcheck disable=SC2086
"$prefix-g++" --sysroot="$sdk" -o "$work/dialogue-capture" "$work/dialogue-capture.o" \
    "$work/ahi_pcm_input.o" "$work/endpoint.o" \
    "$work/aec3-build/webrtc/modules/audio_processing/libwebrtc-audio-processing-1.a" \
    $libs -lpthread -lm

# The persistent audio process: capture, playback queue and endpointing.
# shellcheck disable=SC2086
"$prefix-g++" --sysroot="$sdk" -o "$work/voice-audio" "$work/voice-audio.o" "$work/voice-playback.o" \
    "$work/endpoint.o" \
    "$work/aec3-build/webrtc/modules/audio_processing/libwebrtc-audio-processing-1.a" \
    $libs -lpthread -lm
