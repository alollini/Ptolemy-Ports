/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: Ptolemy Tools in the guest, asked from the window (tools.c). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void pp_tools_start(const char *channel, const char *disc); /* the engine's --agent-socket; the Tools' own disc, for a Mac without them */
void pp_tools_mount(void);                /* the shared folders have changed: on the desktop, now and at each login */
int pp_tools_send(const char *file);      /* a copy of this file goes to the desktop; 0: it cannot in this version */
union SDL_Event;
struct SDL_Window;
int pp_clipboard(const union SDL_Event *, struct SDL_Window *); /* sees every event of the window; 1: it was its own */
/* host_sdl.c: from any thread, a text for the window's title (NULL: its own), or in a box, where a line "$ ..." is a command that a
 * button copies; box 2: the question about a USB disk (usbdisk.h). 0: there is no window yet */
int pp_tell(const char *text, int box);
#ifdef __cplusplus
}
#endif
