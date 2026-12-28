/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the settings, a file of "name value" lines (main.c), and their window (settings.cpp). */
#pragma once
#include <SDL_rect.h>
#if defined(__aarch64__) && !defined(PP_M4) /* epicycle/nohv.c has one G4, whatever the setting says */
#define PP_ONE_G4 1
#else
#define PP_ONE_G4 0
#endif
#ifdef __cplusplus
extern "C" {
#endif
const char *pp_setting(const char *name, const char *otherwise); /* its value; eight can be in use */
void pp_set(const char *name, const char *value);
const char *pp_settings_file(void);
const char *pp_settings_folder(void); /* "/" at its end */
const char *pp_modkeys(void); /* host_sdl.c: what "modkeys" is on this keyboard when nothing is chosen */
/* The window before the start (0: Quit) or during a session (1: something was saved). notice: what to look at first. */
int pp_settings_window(const char *notice, int during);
int pp_settings_needed(void); /* it comes by itself before the start: the first launch, its box, no disk */
SDL_Rect pp_largest_screen(void); /* this computer's; width: a multiple of eight */
int pp_qemu_disk(const char *path); /* main.c: a qcow2, which only QEMU's tool turns into a disk image */
#ifdef __cplusplus
}
#endif
