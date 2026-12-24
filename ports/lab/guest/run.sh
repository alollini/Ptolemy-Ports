#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# run.sh SOCKET FILE.c: builds a bare PowerPC program (guest.h) and runs it in Tiger, through Ptolemy Tools' channel
# (~/.config/Ptolemy-Ports/tools.PID). The functions of Tiger it calls follow "SYMBOLS:" in its first comment.
# Needs gcc-powerpc-linux-gnu. T=seconds it may take.
D=$(cd "$(dirname "$0")" && pwd); O=$(mktemp -d); trap 'rm -rf $O' EXIT
cat > "$O/ld" <<'L'
ENTRY(_start)
SECTIONS { . = 0x60000000; .text : { *(.start) *(.text*) } .rodata : { *(.rodata*) } .data : { *(.data*) *(.sdata*) *(.got*)
  *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(16); BYTE(0) } /DISCARD/ : { *(.comment) *(.note*) *(.gnu*) *(.eh_frame*) } }
L
# Tiger's perl maps the program where it belongs, writes the addresses of the functions beside it, and calls it.
cat > "$O/pl" <<'P'
use DynaLoader; my ($file, @s) = @ARGV; my $f = "/System/Library/Frameworks"; $| = 1;
my @l = map { DynaLoader::dl_load_file($_) } ("/usr/lib/libSystem.B.dylib", "$f/ApplicationServices.framework/ApplicationServices", "$f/Carbon.framework/Carbon");
open F, $file or die; syscall(197, 0x60000000, 0x1000000, 7, 0x1012, -1, 0, 0); syscall(3, fileno(F), 0x60000000, 0xF00000) > 0 or die "read: $!";
my $t = ""; for my $s (@s) { my $a = 0; $a ||= DynaLoader::dl_find_symbol($_, $s) for @l; $a or die "no $s"; $t .= pack("N", $a) }
open G, "+>$file.s"; syswrite G, $t; sysseek G, 0, 0; syscall(3, fileno(G), 0x60F00000, length $t);
DynaLoader::dl_install_xsub("main::go", 0x60000000); main::go();
P
powerpc-linux-gnu-gcc -O2 -std=gnu11 -mcpu=7450 -maltivec -mabi=altivec -ffreestanding -fno-builtin -nostdlib -static -fno-pic \
	-fno-stack-protector -mno-sdata -Wall -Wno-unused-function -Wno-multistatement-macros -I"$D" -Wl,--no-warnings -Wl,--build-id=none -T "$O/ld" "$2" -o "$O/elf" || exit 1
powerpc-linux-gnu-objcopy -O binary "$O/elf" "$O/bin"
S=$(python3 -c "import re, sys; print(' '.join(re.search(r'SYMBOLS:(.*?)\*/', open(sys.argv[1]).read(), re.S)[1].replace('*', ' ').split()))" "$2")
B=$(python3 -c "import zlib, base64, sys; print(base64.b64encode(zlib.compress(open(sys.argv[1], 'rb').read(), 9)).decode())" "$O/bin")
python3 -I "$D/../../../tools/agentctl.py" --socket "$1" --timeout "${T:-120}" -- /usr/bin/python -c "import base64, os, sys, zlib
open('/tmp/pp.bin', 'w').write(zlib.decompress(base64.decodestring('$B'))); open('/tmp/pp.pl', 'w').write(base64.decodestring('$(base64 -w0 "$O/pl")'))
sys.stdout.flush(); os.execv('/usr/bin/perl', ['perl', '/tmp/pp.pl', '/tmp/pp.bin'] + '$S'.split())"
