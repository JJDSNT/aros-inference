#!/bin/sh
# Usage: sh tests/e4/sdk-probe.sh /path/to/x86_64-aros .e4-work/sdk
set -eu
prefix=$1
out=$2
mkdir -p "$out"
"$prefix-g++" -dumpfullversion
probe() {
    name=$1
    if "$prefix-g++" -std=c++17 -x c++ - -o "$out/$name" >"$out/$name.log" 2>&1; then
        printf '%s LINKED\n' "$name"
    else
        printf '%s FAILED\n' "$name"
        cat "$out/$name.log"
    fi
}
probe dlfcn <<'SRC'
#include <dlfcn.h>
int main() { return dlopen(nullptr, RTLD_NOW) == nullptr; }
SRC
probe filesystem <<'SRC'
#include <filesystem>
int main() { return !std::filesystem::exists("SYS:"); }
SRC
probe pthread <<'SRC'
#include <pthread.h>
static void *work(void *arg) { return arg; }
int main() {
    pthread_t child;
    return pthread_create(&child, nullptr, work, nullptr) || pthread_join(child, nullptr);
}
SRC
probe mapping <<'SRC'
#include <sys/mman.h>
int main() { return mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, -1, 0) == MAP_FAILED; }
SRC
probe file_io <<'SRC'
#include <cstdio>
#include <sys/types.h>
static_assert(sizeof(off_t) >= 8, "64-bit file offsets");
int main() {
    auto *file = std::fopen("SYS:fixture.gguf", "rb");
    if (!file) return 1;
    int status = fseeko(file, 0, SEEK_END);
    off_t length = ftello(file);
    return std::fclose(file) || status || length < 0;
}
SRC
probe aligned_time <<'SRC'
#include <cstdlib>
#include <time.h>
int main() {
    void *p = nullptr;
    struct timespec now{};
    int status = posix_memalign(&p, 64, 4096) || clock_gettime(CLOCK_MONOTONIC, &now);
    std::free(p);
    return status;
}
SRC
