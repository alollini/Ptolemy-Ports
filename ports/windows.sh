#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# windows.sh SDL - the Windows program, made on Linux with Debian's MinGW (UCRT); SDL: the x86_64-w64-mingw32 folder of
# SDL2-devel-...-mingw.tar.gz. One file: SDL 2 and the compiler's libraries are inside.
M=${MINGW:-x86_64-w64-mingw32ucrt}
exec make -C "$(dirname "$0")" -j4 B=build-win CC=$M-gcc CXX=$M-g++ WINDRES=$M-windres SDL_CFLAGS="-I$1/include/SDL2" \
	SDL_LIBS="-L$1/lib -lSDL2 -lm -lwinmm -luser32 -lgdi32 -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid -ladvapi32 -mwindows -static"
