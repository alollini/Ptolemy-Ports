#!/bin/bash
# SPDX-License-Identifier: MIT
# make.sh BEARSSL CACERT.pem OUT - on Debian: the program "secure-mail" for Tiger (PowerPC, G3 and up), and OUT.host, the same for this
# computer, for the tests. BEARSSL: bearssl-0.6, unpacked (Debian's source package); CACERT: Mozilla's list (ca-certificates).
# The one used: bearssl_0.6+dfsg.1.orig.tar.xz, SHA-256 102a625bd8f6155260867a50c508df8d8c3f796985dd744df1a68e5cd1a79004.
# Needs gcc-powerpc-linux-gnu: the C library is not used, nor any file of Apple's.
set -euo pipefail
B=$(cd "$1" && pwd) CA=$(realpath "$2") OUT=$(realpath -m "$3"); cd "$(dirname "$0")"; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
NO="-DBR_USE_URANDOM=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0 -DBR_RDRAND=0 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_POWER8=0"
SRC=$(find "$B/src" -name '*.c')
gcc -O1 -w -I"$B/inc" -I"$B/src" "$B"/tools/*.c $SRC -o "$W/brssl"
{ echo '#include "bearssl.h"'; "$W/brssl" ta -q "$CA" | sed -e 's/^static const br_x509_trust_anchor TAs/const br_x509_trust_anchor TAs/' \
	-e 's/^#define TAs_NUM *\([0-9]*\)/const size_t TAs_NUM = \1;/'; } > "$W/ta.c"
gcc -O2 -Wall -Wextra -Wno-unused-function -I"$B/inc" -c secure-mail.c -o "$W/host.o"
gcc -O1 -w $NO -I"$B/inc" -I"$B/src" "$W/host.o" "$W/ta.c" $SRC -o "$OUT.host"
P="powerpc-linux-gnu-gcc -DTIGER -mcpu=750 -mno-altivec -msdata=none -fno-pic -no-pie -static -nostdlib -ffreestanding -fno-stack-protector
	-fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -U_FORTIFY_SOURCE -ffunction-sections -fdata-sections -G0"
cat > "$W/start.s" <<'END'
	.globl _start
_start:	mr 26,1		# the kernel leaves there: argc, argv
	lwz 3,0(26)
	addi 4,26,4
	rlwinm 1,1,0,0,27
	li 0,0
	stwu 0,-64(1)
	bl main
	li 0,1		# exit
	sc
END
cat > "$W/map" <<'END'
ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
	. = 0x2000;
	.text : { *(.text .text.*) *(.rodata .rodata.*) } :text
	. = ALIGN(0x1000) + 0x1000;
	.data : { *(.data .data.* .got .got2) LONG(0) } :data
	.bss : { *(.bss .bss.* COMMON) } :data
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) }
}
END
$P -O2 -Wall -Wextra -Wno-unused-function -I"$B/inc" -c secure-mail.c -o "$W/tiger.o"
for f in $SRC "$W/ta.c"; do echo "$f"; done | xargs -P 4 -I{} sh -c "$(echo $P) -Os -w $NO -DBR_64=0 -I'$B/inc' -I'$B/src' -c {} -o '$W/'\$(basename {} .c).b.o"
$P -Wl,--gc-sections,-T,"$W/map",-z,max-page-size=4096 -Wl,--build-id=none,-z,noexecstack "$W/start.s" "$W/tiger.o" "$W"/*.b.o -lgcc -o "$W/elf"
python3 macho.py "$W/elf" "$OUT"; chmod 755 "$OUT" "$OUT.host"; ls -l "$OUT"
