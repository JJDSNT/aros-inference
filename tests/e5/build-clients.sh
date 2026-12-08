#!/bin/sh
# Stage the test clients; production modules and model artifacts are separate.
set -eu
[ "$#" = 6 ] || {
    echo "Usage: $0 AROS_CC AROS_DEVELOPER AGENTS_SOURCE AGENTS_D4_BUILD MCP_SOURCE OUT" >&2
    exit 2
}
cc=$1
sdk=$2
agents=$3
agent_build=$4
mcp=$5
out=$6
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
mkdir -p "$out"
"$cc" --sysroot="$sdk" -std=gnu11 -O2 -Wall -Wextra -Werror \
    -Wno-pointer-sign -Wno-unused-function \
    -I"$agent_build/include" -I"$agent_build/inference-sdk" \
    -I"$agents/src" -I"$agents/tests" -I"$mcp/src/lib" \
    -o "$out/e5overlap" "$here/overlap.c"
"$cc" --sysroot="$sdk" -std=gnu11 -O2 -Wall -Wextra -Werror \
    -I"$agent_build/inference-sdk" -o "$out/e5nolang" "$here/no-language.c"
