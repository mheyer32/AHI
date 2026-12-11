# Build with the m68k-amigaos GNU toolchain on PATH.
# Copy benchmix to a disposable Amiga system; run benchmix >measure.log.
# It writes SYS:benchmix7.pcm and SYS:benchmix8.pcm after stopping audio.
# Requires registered Paula modes 0x20007/8, AHI v4+, PAL and timer.device.
# The code uses 68000 instructions; timing here was qualified on a 68020.
CROSS ?= m68k-amigaos-

benchmix: benchmix.o
	$(CROSS)ld -e start -o $@ $<

benchmix.o: benchmix.s
	$(CROSS)as -m68000 --register-prefix-optional -o $@ $<

.PHONY: clean
clean:
	rm -f benchmix benchmix.o
