#!/bin/sh
# Usage: build.sh CONFIGURED_BUILD OUTPUT_DIRECTORY [CPU=68020-60]
set -eu
build=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cc=${CC:-m68k-amigaos-gcc}
as=${AS:-m68k-amigaos-as}
cpu=${3:-68020-60}
ascpu=${cpu%%-*}
case "$cpu" in
  68000|68010)
    "$as" -m"$ascpu" --register-prefix-optional --bitwise-or \
      --defsym CPU="$ascpu" -I"$root/Device" \
      "$root/Device/mixertables_68k.s" -o "$out/addroutines.o"
    set -- "$root/Device/addroutines_lofi.c" "$root/Device/addroutines_hifi.c"
    ;;
  *)
    "$as" -m"$ascpu" --register-prefix-optional --bitwise-or \
      --defsym CPU="$ascpu" -I"$root/Device" \
      "$root/Device/addroutines_68k.s" -o "$out/addroutines.o"
    set --
    ;;
esac
"$cc" -noixemul -m"$cpu" -O2 -fomit-frame-pointer -msoft-float \
  -ffunction-sections -fdata-sections -Wno-pointer-sign \
  -I"$build" -I"$build/Include/gcc" -I"$root" \
  -I"$root/external/OpenPCI" -I"$root/external/camd/include" \
  -Wl,--gc-sections "$root/Test/mixertest/mixertest.c" "$out/addroutines.o" "$@" \
  "$root/Device/sound.c" "$root/Device/debug.c" \
  -o "$out/mixertest"
"$as" -m68000 --register-prefix-optional \
  "$root/Test/mixertest/timerregs.s" -o "$out/timerregs.o"
for cpu in 68000 68010 68020-60 68040 68060; do
  "$cc" -noixemul -m"$cpu" -O2 -fomit-frame-pointer -msoft-float \
    -ffunction-sections -fdata-sections -Wno-pointer-sign \
    -I"$build" -I"$build/Include/gcc" -I"$root" \
    -I"$root/external/OpenPCI" -I"$root/external/camd/include" \
    -Wl,--gc-sections "$root/Test/mixertest/timertest.c" \
    "$root/Device/gateway.c" "$out/timerregs.o" \
    -o "$out/timertest-$cpu"
done
