#!/bin/sh
# Tests of ahi.device, AddAudioModes and AHI-Handler without an Amiga:
# run.sh [Device directory]   The other two must be next to it.
# Needs gcc -m32, the NDK headers (NDK=directory, default: Bebbo's GCC) and, in
# the path, m68k-amigaos-gcc and vamos (amitools).

set -e

here=$(cd "$(dirname "$0")" && pwd)
dev=$(cd "${1:-$here/../Device}" && pwd)
ndk=${NDK:-/opt/amiga/m68k-amigaos/ndk-include}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# fake.h replaces these
mkdir "$tmp/proto" "$tmp/clib" "$tmp/devices"
for h in config.h clib/alib_protos.h devices/timer.h proto/exec.h proto/dos.h \
         proto/gadtools.h proto/graphics.h proto/iffparse.h proto/intuition.h \
         proto/locale.h proto/timer.h proto/utility.h proto/ahi.h proto/ahi_sub.h
do
  : > "$tmp/$h"
done
echo '#define VERS "test"' > "$tmp/version.h"

# debug.c without output, and the mixer's table of add routines without the rest
# of header.c
sed -n 's/^\(Debug_[A-Za-z]*\)(.*/void \1() {}/p' "$dev/debug.h" > "$tmp/debug.c"
{ echo '#include "addroutines.h"'; grep '^ADDFUNC\*' "$dev/header.c"; } > "$tmp/table.c"

# The unused functions call things that fake.h doesn't have; the linker drops them,
# but not one that has a jump table.
host()
{
  gcc -m32 -std=gnu89 -g -O1 -w -fno-strict-aliasing -DWORDS_BIGENDIAN \
      -fsanitize=address,undefined -fno-sanitize=alignment -fno-sanitize-recover=undefined \
      -ffunction-sections -fno-jump-tables -Wl,--gc-sections \
      -I"$tmp" -I"$dev" -I"$dev/../AddAudioModes" -I"$dev/../AHI-Handler" -I"$here/../Include/C" \
      -idirafter "$ndk" -include "$here/fake.h" \
      "$here/fake.c" "$tmp/debug.c" "$@" -o "$tmp/test"
  "$tmp/test" || rc=1
}

rc=0
host "$here/test_devcommands.c" "$dev/devcommands.c" "$dev/misc.c" "$dev/devsupp.c" \
     "$dev/sound.c" "$dev/mixer.c" "$tmp/table.c" "$dev"/addroutines_*.c
host "$here/test_modes.c" "$dev/database.c"
host "$here/test_audio.c" "$dev/audioctrl.c" "$dev/effectinit.c" "$dev/sound.c" "$dev/mixer.c" \
     "$dev/dspecho.c" "$dev/dspechofuncs.c" "$dev/misc.c" "$dev/modeinfo.c" "$dev/localize.c" \
     "$tmp/table.c" "$dev"/addroutines_*.c
host "$here/test_requester.c" "$dev/localize.c"
host "$here/test_handler.c"

# addroutines_68k.s has its own code for the 68060; the 68020 runs both
mkdir "$tmp/m68k"
: > "$tmp/m68k/config.h"
for cpu in 68020 68060
do
  echo "addroutines_68k.s for the $cpu:"
  m68k-amigaos-as -m$cpu --register-prefix-optional --bitwise-or --defsym CPU=$cpu \
      "$dev/addroutines_68k.s" -o "$tmp/add.o"
  m68k-amigaos-gcc -noixemul -m68020 -std=gnu89 -O1 -Wall \
      -I"$tmp/m68k" -I"$dev" -I"$here/../Include/C" \
      "$here/test_addroutines.c" "$tmp/add.o" -o "$tmp/testadd"
  # By default, all running vamos share one RAM: and the second one fails
  vamos --vols-base-dir "$tmp/vols" -C 68020 "$tmp/testadd" || rc=1
done

exit $rc
