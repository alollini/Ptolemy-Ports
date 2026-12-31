#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tests.sh - upstream's and PsychoSync's own tests that need no Mac, against the Linux build (make -C ports first), and ours:
# fma-test, special-test, flat-test, nfs-test, kind-test, lock-test, web-test, and lswi-test, trap-test, single-test in lab. With a display, upstream's tests of its Metal renderer on ours.
# x86_64-jit-diff compares the translator with the interpreter, instruction by instruction. For the lab, before a
# version: prints what fails, then one line. The Windows build's, under Wine:
#   B=ports/build-win CC=x86_64-w64-mingw32ucrt-gcc X="-Iports/compat/win -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1" \
#   LIBS="-lws2_32 -liphlpapi -static" RUN=wine ports/tests.sh
cd "$(dirname "$0")/.."; O=$(mktemp -d); PASS=0; FAIL=0
F="-std=gnu11 -O2 -w $X -DPP_G4 -include ports/compat/pp_compat.h -Iports/compat -iquote ports -iquote include -iquote epicycle -iquote src -iquote src/optics -iquote src/optics/foundation"
# Twice if need be: r1-tcp's losses can fall in step with what is sent again (one run in 80 never ends), others measure time.
run() { (cd "$O" && PT_PIC_ACTIVITY=1 timeout 90 $RUN "./$T.exe") > "$O/$T.txt" 2>&1; }
ar qcs "$O/lib.a" $(find ${B:-ports/build} -name '*.o' | grep -vE '/machine.o|/main.o|/host_sdl.o|/win.o')
for T in "$@" fma-test special-test flat-test lswi-test trap-test single-test preg5-test vec-test nfs-test kind-test lock-test web-test $([ -n "$RUN" ] || echo nfs-mac-test) x86_64-jit-diff devices block boot-mode cpu-pace memory g4-system cpu-7455 idle-sc-lookbehind cpu-750-vmx disppc dis68k vnmsubfp-zero \
	optical ohci-quiet i2c nvram-default nvram-flash media-readonly ata-empty ata-lba48 net-gem openpic-contract openpic-smp \
	event-poll input of-spd fpscr-fr r1-network r1-tcp r1-yuv optics-cp-thread optics-ring optics-fence \
	optics-draw-decode optics-draw-defer optics-r200 optics-r100 optics-internal-scale; do
	S=tests/$T.c; [ -f $S ] || S=ports/$T.c; [ -f $S ] || S=ports/lab/$T.c; [ $T != nfs-mac-test ] || S="-DIN_FILES=1 ports/nfs-test.c"
	I="ports/g4.c epicycle/interp.c epicycle/mmu.c epicycle/altivec.c $W" V=${W:+ports/fma-bits.c} # that Windows' own fma() asks
	L=$O/lib.a; case $T in fma-test) L="ports/fma-bits.c $W" ;; special-test | g4-system) L="-UPP_G4 $I $V" ;; x86_64-jit-diff | flat-test | lswi-test | trap-test | single-test | preg5-test | vec-test) L="ports/translator.c ports/fma-bits.c ports/nohv.c $I" ;; cpu-7455 | idle-sc-lookbehind | cpu-750-vmx) L="$I $V" ;; memory) L="epicycle/mmu.c $W $V" ;; esac
	if ${CC:-cc} $F $S $L -o "$O/$T.exe" -pthread -lm $LIBS > "$O/$T.txt" 2>&1 && { run || run; }; then PASS=$((PASS + 1))
	else FAIL=$((FAIL + 1)); echo "FAIL $T: $(grep -m1 -E 'error:|undefined|Assert|FAIL' "$O/$T.txt" | cut -c1-150)"; fi
done
bad() { FAIL=$((FAIL + 1)); echo "FAIL $T: $1"; }
# the same on processors without FMA3 (Alex's Xeon), and without AVX
for T in single-test vec-test; do for N in 1 2; do (cd "$O" && PP_SOFT_FMA=$N $RUN ./$T.exe > "$T.txt" 2>&1) || bad "PP_SOFT_FMA=$N: $(tail -1 "$O/$T.txt")"; done; done
if [ -n "$DISPLAY" ] && [ -z "$RUN" ]; then
	G="$(sdl2-config --cflags) -std=c++20 -O1 -w -iquote ports/gl -iquote ${B:-ports/build}/gl -iquote src/optics"; L="$O/lib.a $(sdl2-config --libs) -lm -pthread"
	T=gl; ${CXX:-c++} $G -c ports/gl/test.cpp -o "$O/test.o" && ${CXX:-c++} $G ports/gl-test.cpp "$O/test.o" -o "$O/gl-test.exe" $L || bad "does not compile"
	for T in optics-depth-metal optics-raw-vertices-metal optics-vte-metal optics-colour-formats optics-dxt optics-lines-blend optics-mip-levels optics-r200-thumbnail; do
		if ${CC:-cc} $F -iquote tests -c tests/$T.c -o "$O/$T.o" && ${CXX:-c++} "$O/$T.o" "$O/test.o" -o "$O/$T.exe" $L && run; then PASS=$((PASS + 1)); else bad "$(tail -1 "$O/$T.txt" | cut -c1-150)"; fi
	done
	# programs at random against upstream's interpreter: a few in a thousand differ, by the sign of a zero
	T=gl-test; N=$(cd "$O" && ./gl-test.exe 200 7 2>&1 | sed -n 's/.*programs, \([0-9]*\) otherwise.*programs, \([0-9]*\) otherwise/\1 \2/p')
	set -- $N; if [ "${1:-99}" -le 4 ] && [ "${2:-99}" = 0 ]; then PASS=$((PASS + 1)); else bad "$N programs otherwise"; fi
fi
T=renderer.mm; SUM=$(sed -n '/^static NSString \*\(vertex\|fragment\)Source(/,/^}/p' src/optics/$T | cksum | cut -d' ' -f1)
[ "$SUM" = 374617734 ] || bad "its vertexSource() or fragmentSource() has changed ($SUM): see ports/gl/shader.cpp, then this line"
echo "$PASS pass, $FAIL fail"; [ $FAIL = 0 ]
