#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tests.sh - upstream's own tests that need neither a Mac nor the translator, against the Linux build (make -C ports
# first). For the lab, before a version: prints what fails, then one line. The Windows build's, under Wine:
#   B=ports/build-win CC=x86_64-w64-mingw32ucrt-gcc X="-Iports/compat/win -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1" \
#   LIBS="-lws2_32 -liphlpapi -static" RUN=wine ports/tests.sh
cd "$(dirname "$0")/.."; O=$(mktemp -d); PASS=0; FAIL=0
F="-std=gnu11 -O2 -w -DPT_INTERP_ONLY $X -include ports/compat/pp_compat.h -Iports/compat -iquote include -iquote epicycle -iquote src -iquote src/optics -iquote src/optics/foundation"
ar rcs "$O/lib.a" $(find ${B:-ports/build} -name '*.o' | grep -vE '/firmware.o|/main.o|/host_sdl.o|/win.o')
for T in "$@" devices block boot-mode cpu-pace memory g4-system cpu-7455 idle-sc-lookbehind cpu-750-vmx disppc dis68k vnmsubfp-zero \
	optical ohci-quiet i2c nvram-default nvram-flash media-readonly ata-empty ata-lba48 net-gem openpic-contract openpic-smp \
	event-poll input of-spd fpscr-fr r1-network r1-tcp r1-yuv optics-cp-thread optics-ring optics-fence \
	optics-draw-decode optics-draw-defer optics-r200 optics-r100 optics-internal-scale; do
	L=$O/lib.a; case $T in g4-system | cpu-7455 | idle-sc-lookbehind | cpu-750-vmx) L="epicycle/interp.c epicycle/mmu.c epicycle/altivec.c $W" ;; memory) L="epicycle/mmu.c $W" ;; esac
	if ${CC:-cc} $F "tests/$T.c" $L -o "$O/$T.exe" -pthread -lm $LIBS > "$O/$T.txt" 2>&1 &&
		(cd "$O" && PT_PIC_ACTIVITY=1 timeout 120 $RUN "./$T.exe") > "$O/$T.txt" 2>&1; then PASS=$((PASS + 1))
	else FAIL=$((FAIL + 1)); echo "FAIL $T: $(grep -m1 -E 'error:|undefined|Assert|FAIL' "$O/$T.txt" | cut -c1-150)"; fi
done
echo "$PASS pass, $FAIL fail"; [ $FAIL = 0 ]
