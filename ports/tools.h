/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: Ptolemy Tools in the guest, asked from the window (tools.c). */
#pragma once
void pp_tools_start(const char *channel); /* the engine's --agent-socket */
void pp_tools_mount(void);                /* the shared folders have changed: on the desktop, now and at each login */
int pp_tools_send(const char *file);      /* a copy of this file goes to the desktop; 0: it cannot in this version */
union SDL_Event;
struct SDL_Window;
int pp_clipboard(const union SDL_Event *, struct SDL_Window *); /* sees every event of the window; 1: it was its own */
/* host_sdl.c: from any thread, a text for the window's title (NULL: its own), or in a box */
void pp_tell(const char *text, int box);
