# SPDX-License-Identifier: GPL-2.0-or-later
# Ptolemy-Ports: one make file for Linux, Windows (MSYS2 UCRT64, or MinGW from Linux with CC=x86_64-w64-mingw32-gcc)
# and Intel Macs:   make -C ports -j4          -> ports/build/ptolemy-ports
# Nothing of upstream is changed for it: what macOS has and the others lack comes from ports/compat.
CC      ?= cc
CXX     ?= c++
WINDRES ?= windres
B       ?= build
SDL_CFLAGS ?= $(shell sdl2-config --cflags)
SDL_LIBS   ?= $(shell sdl2-config --libs)
TARGET  := $(shell $(CC) -dumpmachine)
T       := ..

# The machine: everything in src/ that is plain C (not the Mac's own files, nor the G5 to come).
SRC := $(filter-out %_macos.c %/g5_bridge.c %/firmware.c %/net_user.c %/block.c,$(wildcard $(T)/src/*.c)) \
       $(filter-out %/cpu_guard.c %/cpu_access.c,$(wildcard $(T)/src/optics/*.c)) $(T)/src/optics/cpu_access.c $(T)/src/optics/cpu_guard.c \
       $(wildcard $(T)/src/optics/foundation/*.c) \
       $(addprefix $(T)/epicycle/,interp.c altivec.c mmu.c) \
       main.c kind.c disks.c machine.c cores.c threads.c block.c history.c net.c nfs.c tools.c host.c web.c battery.c host_sdl.c settings.cpp companion.cpp alone.cpp computer.cpp usbdisk.cpp sss/imgui_unity.cpp \
       gl/context.cpp gl/renderer.cpp gl/shader.cpp

ifneq (,$(findstring aarch64,$(TARGET))) # the translator: dadanobel's for ARM, with coreycusick's table of pages in place of a virtual machine
  SRC += arm.c $(addprefix $(T)/epicycle/,softmmu.c nohv.c)
  DEF := -DPT_NO_MAIN
else # PsychoSync's for x86-64, with a real G4's estimates
  SRC += translator.c fma-bits.c g4.c nohv.c
  DEF := -DPT_NO_MAIN -DPP_G4
endif

INC := -iquote . $(addprefix -iquote $(T)/,include epicycle src src/optics src/optics/foundation)
OPT := -O2 -fno-strict-aliasing
LIB := -lm -pthread
ifneq (,$(findstring w64,$(TARGET)))
  EXE := .exe
  INC := -include compat/pp_compat.h -Icompat/win -Icompat $(INC)
  DEF += -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1
  SRC += compat/win/pp_win.c compat/win/events.c win.rc hote_web/hw_windows.c sss/keyboard_windows.cpp
  LIB += -lws2_32 -liphlpapi -lwinhttp
else ifneq (,$(findstring linux,$(TARGET)))
  INC := -include compat/pp_compat.h -Icompat $(INC)
  SRC += hote_web/hw_curl.c
else
  DEF += -D_DARWIN_C_SOURCE
  SRC += mac.m hote_web/hw_mac.m
  LIB += -framework Cocoa
endif

OBJ := $(addprefix $(B)/,$(addsuffix .o,$(basename $(subst $(T)/,,$(SRC))))) $(B)/gl/frontend.o
all: $(B)/ptolemy-ports$(EXE)
$(B)/ptolemy-ports$(EXE): $(OBJ)
	$(CXX) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(LIB)
$(B)/%.o: $(T)/%.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 $(OPT) $(CFLAGS) $(DEF) $(INC) -MMD -c $< -o $@
$(B)/compat/win/pp_win.o $(B)/compat/win/events.o $(B)/hote_web/hw_windows.o $(B)/hote_web/hw_curl.o: INC :=
$(B)/sss/keyboard_windows.o: CFLAGS += -Icompat/win -DUSE_SDL_VIDEO
$(B)/main.o: DEF += -DPP_BUILD='"$(or $(shell git rev-parse --short=7 HEAD 2>/dev/null),$(shell echo $(GITHUB_SHA) | cut -c1-7),unknown)"'
ifneq (,$(findstring w64,$(TARGET))) # Windows' own events
$(B)/src/platform.o: DEF += $(foreach f,init destroy generation signal poll wait,-Dpt_event_$(f)=up_event_$(f))
endif
$(B)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -Wall -Wextra $(OPT) $(CFLAGS) $(DEF) $(INC) $(SDL_CFLAGS) -MMD -c $< -o $@
$(B)/%.o: %.m
	@mkdir -p $(@D)
	$(CC) -Wall -Wextra $(OPT) $(CFLAGS) $(SDL_CFLAGS) -MMD -c $< -o $@
$(B)/%.o: %.cpp # the settings window, as it comes from ShapeShiftShaver
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -w $(OPT) $(CFLAGS) $(SDL_CFLAGS) -MMD -c $< -o $@
# The card in OpenGL: upstream's front end for Metal, whole, and the structures of its renderer, made C++ at each build
GL := $(CXX) -std=c++20 -Wall -Wextra $(OPT) $(CFLAGS) $(SDL_CFLAGS) $(addprefix -iquote ,gl $(B)/gl $(T)/src/optics) -MMD
$(B)/gl/structs.h: $(T)/src/optics/renderer.h gl/objc.py
	@mkdir -p $(@D)
	python3 gl/objc.py $< > $@.new && mv $@.new $@
$(B)/gl/frontend.cpp: $(T)/src/optics/frontend_metal.mm gl/objc.py
	@mkdir -p $(@D)
	python3 gl/objc.py $< > $@.new && mv $@.new $@
$(B)/gl/frontend.o: $(B)/gl/frontend.cpp $(B)/gl/structs.h
	$(GL) -w -c $< -o $@
# named one by one: a Mac's make (3.81) would take the first %.cpp rule above
$(patsubst %.cpp,$(B)/%.o,$(filter gl/%,$(SRC))): $(B)/gl/%.o: gl/%.cpp $(B)/gl/structs.h
	$(GL) -c $< -o $@
$(B)/win.o: win.rc version.h icon/ptolemy-ports.ico
	$(WINDRES) $< -O coff -o $@
clean:
	rm -rf $(B)
-include $(OBJ:.o=.d)
.PHONY: all clean
