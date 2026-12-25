/* SPDX-License-Identifier: GPL-2.0-or-later */
/* room.h - the size of the Mac's screen that the setting "screen" means on this computer, today. SDL2 and nothing else, for
 * ShapeShiftShaver too:
 *   win/0/0            the room available: the screen without the taskbar or the Dock, less the window's own frame
 *   dga/0/0            full screen, the whole of it
 *   win/W/H, dga/W/H   this size; as 0/0 if no screen here is so large
 * Where there are more than 1600 lines, 0/0 is the exact half, a point of the Mac on four of the screen: at full size the texts
 * of the time could not be read. Widths go by eight, as the Mac's cards count them. */
#pragma once
#include <SDL.h>
#include <stdio.h>
#include <string.h>

/* What the inside of this window may take of its screen. Its frame: X11 knows it once the window is seen. */
static inline SDL_Rect pp_room(SDL_Window *window) {
    SDL_Rect r = {0, 0, 1024, 768};
    int top = 0, left = 0, bottom = 0, right = 0, d = window ? SDL_GetWindowDisplayIndex(window) : 0;
    SDL_GetDisplayUsableBounds(d < 0 ? 0 : d, &r);
    if (window && SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right))
        top = 30;
    r.x += left, r.y += top, r.w -= left + right, r.h -= top + bottom;
    return r;
}
static inline int pp_points(int lines) { return lines > 1600 ? 2 : 1; } /* of the screen, for one of the Mac's */
/* The size, and 1 for full screen. */
static inline int pp_screen_size(const char *setting, SDL_Window *window, int *w, int *h) {
    int full = !strncmp(setting, "dga", 3), d = window ? SDL_GetWindowDisplayIndex(window) : 0, fits = 0;
    SDL_Rect r = {0, 0, 1024, 768};
    *w = *h = 0;
    if (sscanf(setting, "%*[^/]/%d/%d", w, h) == 2 && *w > 0 && *h > 0)
        for (int i = SDL_GetNumVideoDisplays(); i-- && !fits;)
            fits = !SDL_GetDisplayBounds(i, &r) && *w <= r.w && *h <= r.h;
    if (fits)
        return full;
    if (full)
        SDL_GetDisplayBounds(d < 0 ? 0 : d, &r);
    else
        r = pp_room(window);
    int points = pp_points(r.h);
    *w = SDL_clamp(r.w / points, 640, 4096) & ~7;
    *h = SDL_clamp(r.h / points, 480, 4096) & (full ? ~0 : ~7); /* a window of the same size when its frame changes by a line */
    return full;
}
