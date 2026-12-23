# SPDX-License-Identifier: GPL-2.0-or-later
# Ptolemy-Ports: one make file for Linux, Windows (MSYS2 UCRT64, or MinGW from Linux with CC=x86_64-w64-mingw32-gcc)
# and Intel Macs:   make -C ports -j4          -> ports/build/ptolemy-ports
# Nothing of upstream is changed for it: what macOS has and the others lack comes from ports/compat.
CC      ?= cc
WINDRES ?= windres
B       ?= build
SDL_CFLAGS ?= $(shell sdl2-config --cflags)
SDL_LIBS   ?= $(shell sdl2-config --libs)
TARGET  := $(shell $(CC) -dumpmachine)
T       := ..

# The machine: everything in src/ that is plain C (not the Mac's own files, nor the G5 to come).
SRC := $(filter-out %_macos.c %/g5_bridge.c,$(wildcard $(T)/src/*.c)) \
       $(filter-out %/cpu_guard.c %/cpu_access.c,$(wildcard $(T)/src/optics/*.c)) $(T)/src/optics/cpu_access.c $(T)/src/optics/cpu_guard.c \
       $(wildcard $(T)/src/optics/foundation/*.c) \
       $(addprefix $(T)/epicycle/,interp.c altivec.c mmu.c exec_interp_stub.c) \
       main.c host.c host_sdl.c

# The interpreter alone. The translator (epicycle/jit_x86_64.c) joins in a later version: drop PT_INTERP_ONLY.
DEF := -DPT_NO_MAIN -DPT_INTERP_ONLY
INC := $(addprefix -iquote $(T)/,include epicycle src src/optics src/optics/foundation)
OPT := -O2 -fno-strict-aliasing
LIB := -lm -pthread
ifneq (,$(findstring w64,$(TARGET)))
  EXE := .exe
  INC := -include compat/pp_compat.h -Icompat/win -Icompat $(INC)
  DEF += -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1
  SRC += compat/win/pp_win.c win.rc
  LIB += -lws2_32 -liphlpapi
else ifneq (,$(findstring linux,$(TARGET)))
  INC := -include compat/pp_compat.h -Icompat $(INC)
else
  DEF += -D_DARWIN_C_SOURCE
endif

OBJ := $(addprefix $(B)/,$(addsuffix .o,$(basename $(subst $(T)/,,$(SRC)))))
all: $(B)/ptolemy-ports$(EXE)
$(B)/ptolemy-ports$(EXE): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(LIB)
$(B)/%.o: $(T)/%.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 $(OPT) $(CFLAGS) $(DEF) $(INC) $(if $(findstring firmware.c,$<),-Dmain=pt_engine_main) -MMD -c $< -o $@
$(B)/compat/win/pp_win.o: INC :=
$(B)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -Wall -Wextra $(OPT) $(CFLAGS) $(DEF) $(INC) $(SDL_CFLAGS) -MMD -c $< -o $@
$(B)/win.o: win.rc version.h icon/ptolemy-ports.ico
	$(WINDRES) $< -O coff -o $@
clean:
	rm -rf $(B)
-include $(OBJ:.o=.d)
.PHONY: all clean
