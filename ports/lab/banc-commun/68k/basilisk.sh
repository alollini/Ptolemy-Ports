#!/bin/bash
# bash basilisk.sh DOSSIER_SSS        (Linux amd64 ; autoconf, automake, libsdl2-dev, libmpfr-dev)
# Le meme code 68k (CRC-32 de Gaia, extrait de Gaia_r28.bin) dans le processeur de Basilisk II : interpreteur de Windows,
# compilateur de Linux et Mac Intel, interpreteur d'Apple Silicon. A comparer aux lignes "68k (emulateur) : CRC-32" des
# journaux de Gaia (Bancs/ du depot Gaia) : vrai G4 1,5 GHz 9,2 Mo/s, SSS M4 22,8, SSS Mac Pro 2013 5,2 (16 dec. 2026).
set -e
ICI=$(cd "$(dirname "$0")" && pwd); S=$(cd "$1" && pwd); T=$ICI/travail; mkdir -p "$T"
faire() {		# faire NOM OPTION_JIT COEUR DEFINITIONS BIBLIOTHEQUES
	[ -x "$T/$1" ] && return; rm -rf "$T/arbre-$1"; mkdir "$T/arbre-$1"; git -C "$S" archive HEAD | tar x -C "$T/arbre-$1"
	cd "$T/arbre-$1/BasiliskII/src/Unix"
	# le coeur d'Apple Silicon (uae_cpu_2021) se choisit d'apres le processeur : on le demande ici sur Intel
	[ "$3" = uae_cpu ] || sed -i 's/if \[\[ "$target_cpu" = "arm" -o "$target_cpu" = "aarch64" \]\]; then/if true; then/' configure.ac
	{ NO_CONFIGURE=1 ./autogen.sh; ./configure --enable-sdl-video --enable-sdl-audio --disable-vosf --without-gtk --with-mon=no "$2" --enable-addressing=direct
	  [ "$3" = uae_cpu ] || sed -i 's/-DX86_64_ASSEMBLY -DOPTIMIZED_FLAGS//' Makefile; make -j"$(nproc)"; } > "$T/$1.log" 2>&1
	sed "s#uae_cpu/#$3/#" "$ICI/b2crc.cpp" > "$T/$1.cpp"; X=(); [ "$3" = uae_cpu ] || X=(cpufunctbl.cpp)
	g++ -O2 -w -fno-merge-constants -fno-gcse-sm -fwrapv -I/usr/include/SDL2 -D_REENTRANT -I../include -I. -I../CrossPlatform -I.. -I"../$3" -I../slirp -DHAVE_CONFIG_H \
	 -DOS_linux -DDIRECT_ADDRESSING -DUNALIGNED_PROFITABLE -DCRC68K="\"$ICI/crc68k.bin\"" $4 "$T/$1.cpp" "${X[@]}" -o "$T/$1" -no-pie -Wl,-z,muldefs \
	 -Wl,--unresolved-symbols=ignore-all $(ls obj/*.o | grep -v "build68k.o\|gencomp.o\|gencpu.o") -lm -lrt -ldl -lSDL2 $5
}
faire intel --enable-jit-compiler uae_cpu "-DAVEC_JIT -DX86_64_ASSEMBLY -DOPTIMIZED_FLAGS -DUSE_JIT -DUSE_JIT_FPU -DFPU_IEEE" ""
faire arm --disable-jit-compiler uae_cpu_2021 "-DCOEUR_2021 -DFPU_MPFR" "-lmpfr -lgmp"
for i in 1 2 3; do
	echo "interpreteur de Windows            $("$T/intel" | tail -1)"; echo "compilateur, Linux et Mac Intel    $("$T/intel" jit | tail -1)"
	echo "interpreteur d'Apple Silicon       $("$T/arm" | tail -1)"
done | sort
