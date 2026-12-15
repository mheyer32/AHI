#!/bin/sh
# Host test of the ahi.device unit code: run.sh [Device directory]
# Needs gcc -m32 and the NDK headers (NDK=directory, default: Bebbo's GCC).

set -e

here=$(cd "$(dirname "$0")" && pwd)
dev=$(cd "${1:-$here/../Device}" && pwd)
ndk=${NDK:-/opt/amiga/m68k-amigaos/ndk-include}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# fake.h replaces these
mkdir "$tmp/proto" "$tmp/clib" "$tmp/devices"
for h in config.h clib/alib_protos.h devices/timer.h proto/exec.h proto/dos.h \
         proto/iffparse.h proto/intuition.h proto/timer.h proto/ahi.h proto/ahi_sub.h
do
  : > "$tmp/$h"
done

# The unused functions call things that fake.h doesn't have; the linker drops them.
gcc -m32 -std=gnu89 -g -O1 -w -fno-strict-aliasing -DWORDS_BIGENDIAN \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -ffunction-sections -Wl,--gc-sections \
    -I"$tmp" -I"$dev" -I"$here/../Include/C" -idirafter "$ndk" -include "$here/fake.h" \
    "$here/test_devcommands.c" "$dev/devcommands.c" "$dev/misc.c" "$dev/devsupp.c" \
    -o "$tmp/test"

"$tmp/test"
