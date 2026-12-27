#!/bin/bash
# bash ports/lab/banc-commun/banc.sh DOSSIER_SSS [TOURS]        (Linux amd64, g++, python3 ; rien n'est installe)
# Les memes boucles PowerPC dans SSS, dans PP (memoire de Tiger : tables de pages) et dans PP en memoire directe, celle de SSS :
# le moteur commun (exec_backend.h, pt_jit_flat). Puis la sonde 1.4 de SSS dans PP et dans le moteur commun, comparee au vrai G4
# (MDD, Mac OS 9.2.2). De Coordination (ORCHESTRE 005). Les depots ne sont que lus ; tout est fait dans $TRAVAIL (/tmp/banc).
# A chaque version. Au meme niveau : 90 % au moins du meilleur sur chaque ligne, et la sonde a 0 ecart.
set -e
ICI=$(cd "$(dirname "$0")" && pwd); S=$(cd "$1" && pwd); P=$(cd "$ICI/../../.." && pwd); N=${2:-6}; T=${TRAVAIL:-/tmp/banc}; mkdir -p "$T"
H=$S/tools/kprobe; K=$S/SheepShaver/src
if [ ! -x "$T/sss" ]; then		# SSS : ses propres objets, puis nos boucles
	JIT=1 bash "$H/build.sh" "$K" "$T/o" > "$T/sss.log"
	INCS=(-I"$ICI" -I"$H" -I"$S/tools/probe" -I"$H/stubs" -I"$H/config_jit" -I"$T/o" -I"$K/Unix" -I"$K/kpx_cpu/src" -I"$K/kpx_cpu/include"
	      -I"$K/Unix/dyngen_precompiled" -I"$K/CrossPlatform" -I"$K/include" -I"$K")
	g++ -O2 -std=gnu++14 -fno-strict-aliasing -w -DHAVE_CONFIG_H -DEMU_KHEPERIX "${INCS[@]}" -c "$ICI/sss.cpp" -o "$T/sss.o"
	O=(); for f in ppc-cpu ppc-decode ppc-execute ieeefp mathlib utils-cpuinfo jit-cache basic-dyngen ppc-dyngen ppc-jit ppc-translate; do O+=("$T/o/$f.o"); done
	g++ "${O[@]}" "$T/sss.o" -o "$T/sss" -lm -lpthread
fi
faire() {		# faire SORTIE SOURCE OPTIONS... : un programme avec le traducteur de PP
	(cd "$P" && gcc -std=gnu11 -O2 -w -DPP_G4 -include ports/compat/pp_compat.h -Iports/compat -iquote include -iquote epicycle -iquote src -iquote ports -I"$ICI" \
	 -I"$S/tools/probe" "${@:3}" "$ICI/$2" ports/translator.c ports/fma-bits.c ports/g4.c ports/nohv.c epicycle/interp.c epicycle/mmu.c epicycle/altivec.c -o "$T/$1" -pthread -lm)
}
C=("$S/tools/probe/probe_core.c" "$S/tools/probe/cases_data.c")
faire pp pp.c; faire commun pp.c -DCOMMUN; faire sonde_pp sonde_pp.c "${C[@]}"; faire sonde_commun sonde_pp.c -DCOMMUN "${C[@]}"
: > "$T/tours.txt"
for ((i = 0; i < N; i++)); do		# en alternance : le processeur change de vitesse, on garde la mediane
	for m in sss pp commun; do
		SSS_FMA=int PP_SOFT_FMA=1 "$T/$m" 2>/dev/null | sed "s/^/sans|$m|/" >> "$T/tours.txt"
		"$T/$m" 2>/dev/null | sed "s/^/avec|$m|/" >> "$T/tours.txt"
	done
done
python3 -I - "$T/tours.txt" <<'P'
import re,sys,statistics as st
d={}; noms=[]
for l in open(sys.argv[1]):
    f,m,r=l.rstrip('\n').split('|',2); x=re.match(r'(.{34})\s*([\d.]+)\s+(\w{8})\s*$',r)
    if not x: continue
    n=x.group(1).strip(); noms+=[n] if n not in noms else []; d.setdefault((f,n,m),[]).append(float(x.group(2)))
for f,t in (('sans','SANS FMA3 (Mac Pro 2013, mini 2012)'),('avec','AVEC FMA3 (MacBook Air 2015, mini 2018, 5950X)')):
    print('\n%s\nMillions d\'instructions par seconde %17s %6s %7s   commun/SSS commun/PP'%(t,'SSS','PP','commun'))
    for n in noms:
        a,b,c=(st.median(d[f,n,m]) for m in ('sss','pp','commun')); print('%-44s %7.0f %6.0f %7.0f %10.2f %9.2f'%(n,a,b,c,c/a,c/b))
P
echo; echo "LES ESSAIS DE SSS (son common_engine.c, notre moteur) : interruptions, code qui change, bit SO"
A=$K/engine
for t in irq smc; do		# de tools/kprobe, lus la-bas
	(cd "$P" && gcc -std=gnu11 -O2 -w -DPP_G4 -include ports/compat/pp_compat.h -Iports/compat -iquote include -iquote epicycle -iquote src -iquote ports -I"$A" \
	 "$A/common_engine.c" "$H/test_engine_$t.c" ports/translator.c ports/fma-bits.c ports/g4.c ports/nohv.c epicycle/interp.c epicycle/mmu.c epicycle/altivec.c \
	 -o "$T/essai_$t" -pthread -lm)
	"$T/essai_$t" 40000 | grep "engine and"
done
echo; echo "SONDE 1.4 CONTRE LE VRAI G4 (0 = les memes bits)"
"$T/o/probe_kpx" > "$T/sonde-sss.txt" 2>/dev/null; "$T/sonde_pp" > "$T/sonde-pp.txt"; "$T/sonde_commun" > "$T/sonde-commun.txt"
python3 -I "$S/tools/probe/compare.py" "$S/tools/probe/results/G4-7455-867MHz-MDD-MacOS-9.2.2-native-probe1.4.txt" \
	"$T/sonde-sss.txt" "$T/sonde-pp.txt" "$T/sonde-commun.txt" -o "$T/rapport.txt" > /dev/null
grep "^sonde-\|^cases\|^different" "$T/rapport.txt"; echo "Detail : $T/rapport.txt"
