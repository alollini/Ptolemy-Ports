/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the machine's window, mouse, keyboard and sound on SDL 2, the same file for Linux, Windows and Intel
 * Macs. Takes the place of upstream's stand_window_macos.m, guest_window_macos.m, input_macos.m and audio_macos.c.
 *
 * Two threads: main() runs SDL here; the machine (firmware.c) runs on its own thread. They share the input queue, the
 * published frames (pt_radeon_frame_acquire) and the guest's cursor and gamma (PtHwCursor). */
#include "audio.h"
#include "gl/context.h"
#include "machine.h"
#include "room.h"
#include "settings.h"
#include "tools.h"
#include "usbdisk.h"
#include "stand_window.h"
#include "version.h"
#include <SDL.h>
#ifndef __APPLE__
#include <SDL_syswm.h>
#endif
#ifdef __linux__
#include <X11/Xutil.h>
#include <dlfcn.h>
#endif
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int pp_dropped(const char *path, int (*insert)(const char *, int)); /* main.c: a disk dropped on the window; 1 = start again */

static PtStandWindow *cfg;
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int by_card; /* or no renderer: OpenGL, where the card draws too (gl/context.h) */
static unsigned tex_w, tex_h;
static SDL_mutex *frames; /* held while a frame is in use: detach() waits for it before the machine's memory goes */
static PtRadeonFrame held; /* the frame on the screen */
static int detached, exit_code = 1;
static Uint32 ended; /* our event: the machine has stopped */
static SDL_Rect shown; /* where the guest's picture is, in the window's points */
static unsigned buttons;
static double mouse_u, mouse_v; /* the mouse over the guest's picture, 0 to 1, as last sent, and when */
static Uint32 mouse_at;
/* --fusion (main.c): this computer is never seen. Our window is its whole screen, with or without a window manager; the Mac's screen
 * has its size; every key and corner is the Mac's, Ctrl-Return and Ctrl-comma too, but Ctrl-Alt-comma for the settings. */
static int fusion;
static int seen_pointer; /* the guest has shown a pointer: a system runs */
static int edges_cut = 1; /* see learn_edges(); 1 as in 10.4.11, the likeliest guest */
static void send_mouse(int x, int y, int wheel, int pan);
static void sound_as_needed(void);

/* ---- a window resized by hand keeps the shape of the guest's screen; 0, 0: any shape, in full screen ------------- */

void pp_keep_shape(SDL_Window *window, int w, int h); /* macOS: mac.m */
#ifdef __APPLE__
void pp_mac_menu(void (*settings)(void)); /* the others: mac.m too */
void pp_mac_edges(SDL_Window *window, int resizable);
void pp_mac_shortcuts(int rest);
#elif defined _WIN32
SDL_Window *sdl_window; /* the name by which ShapeShiftShaver's keyboard_windows.cpp, taken whole, knows our window */
void WindowsKeyboardInit(void);
static WNDPROC sdl_proc;
static int shape_w, shape_h;
static LRESULT CALLBACK resizing(HWND window, UINT message, WPARAM edge, LPARAM place) {
    if (message != WM_SIZING || !shape_w)
        return CallWindowProcW(sdl_proc, window, message, edge, place);
    RECT *r = (RECT *)place, all, in;
    GetWindowRect(window, &all);
    GetClientRect(window, &in);
    int frame_w = all.right - all.left - in.right, frame_h = all.bottom - all.top - in.bottom;
    int w = r->right - r->left - frame_w, h = r->bottom - r->top - frame_h, corner = edge > 3 && edge != WMSZ_BOTTOM;
    if (edge == WMSZ_LEFT || edge == WMSZ_RIGHT || (corner && (int64_t)w * shape_h > (int64_t)h * shape_w))
        h = (int)((int64_t)w * shape_h / shape_w);
    else
        w = (int)((int64_t)h * shape_w / shape_h);
    if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT)
        r->left = r->right - w - frame_w;
    else
        r->right = r->left + w + frame_w;
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
        r->top = r->bottom - h - frame_h;
    else
        r->bottom = r->top + h + frame_h;
    return TRUE;
}
void pp_keep_shape(SDL_Window *window, int w, int h) {
    SDL_SysWMinfo i;
    SDL_VERSION(&i.version);
    if (!sdl_proc && SDL_GetWindowWMInfo(window, &i))
        sdl_proc = (WNDPROC)SetWindowLongPtrW(i.info.win.window, GWLP_WNDPROC, (LONG_PTR)resizing);
    shape_w = w, shape_h = h;
}
#else /* X11: the window manager does it, once told. Wayland has no word for it: black bands there. */
void pp_keep_shape(SDL_Window *window, int w, int h) {
    static Status (*get)(Display *, Window, XSizeHints *, long *);
    static void (*set)(Display *, Window, XSizeHints *);
    SDL_SysWMinfo i;
    XSizeHints hints;
    long given;
    SDL_VERSION(&i.version);
    if (!SDL_GetWindowWMInfo(window, &i) || i.subsystem != SDL_SYSWM_X11)
        return;
    void *x11 = get ? NULL : SDL_LoadObject("libX11.so.6"); /* SDL has it already */
    if (x11)
        *(void **)&get = SDL_LoadFunction(x11, "XGetWMNormalHints"), *(void **)&set = SDL_LoadFunction(x11, "XSetWMNormalHints");
    if (!get || !set || !get(i.info.x11.display, i.info.x11.window, &hints, &given))
        return;
    hints.flags = w ? hints.flags | PAspect : hints.flags & ~PAspect;
    hints.min_aspect.x = hints.max_aspect.x = w, hints.min_aspect.y = hints.max_aspect.y = h;
    set(i.info.x11.display, i.info.x11.window, &hints);
}
#endif

/* ---- the picture ---------------------------------------------------------------------------------------------- */

/* One guest row to 0x00RRGGBB words: 8 bits through the colour table, 16 and 32 bits in either byte order. */
static void row(const PtRadeonFrame *f, const uint32_t pal[256], const uint8_t *s, uint32_t *d) {
    unsigned n = f->width;
    if (f->bpp == 32 && f->big_endian)
        for (unsigned x = 0; x < n; x++) {
            uint32_t v;
            memcpy(&v, s + 4 * x, 4);
            d[x] = __builtin_bswap32(v);
        }
    else if (f->bpp == 32)
        memcpy(d, s, 4 * (size_t)n);
    else if (f->bpp == 16 || f->bpp == 15)
        for (unsigned x = 0; x < n; x++) {
            unsigned v = f->big_endian ? s[2 * x] << 8 | s[2 * x + 1] : s[2 * x + 1] << 8 | s[2 * x];
            unsigned r = v >> (f->bpp == 15 ? 10 : 11) & 31, m = f->bpp == 15 ? 31 : 63;
            d[x] = (r * 255 / 31) << 16 | ((v >> 5 & m) * 255 / m) << 8 | (v & 31) * 255 / 31;
        }
    else
        for (unsigned x = 0; x < n; x++)
            d[x] = pal[s[x]];
}
/* The guest's hardware cursor over a finished row; 0x00ffffff turns the pixel below into its opposite. */
static void cursor_row(const PtHwCursor *c, int cx, int cy, unsigned y, uint32_t *d, unsigned w) {
    int l = (int)y - cy;
    if (l < 0 || l >= (int)c->h)
        return;
    for (int i = 0; i < (int)c->w; i++) {
        int x = cx + i;
        if (x < 0 || x >= (int)w)
            continue;
        uint32_t p = c->image[(unsigned)l * c->w + (unsigned)i], a = p >> 24, b = d[x], o = 0;
        if (p == 0x00ffffffu)
            o = ~b;
        else
            for (int k = 0; k < 24; k += 8)
                o |= (((p >> k & 255) * a + (b >> k & 255) * (255 - a) + 127) / 255) << k;
        d[x] = o & 0xffffffu;
    }
}
/* Mac OS X lays a tablet on its screen in one of two ways: edge to edge (10.4.0), or without the outer 7.5 % of the
 * tablet on every side (10.4.11; measured by upstream, input_macos.m). The guest's own pointer tells which, once the
 * mouse rests where the two differ enough. x, y: the corner of that pointer's picture, on a w by h screen. */
static void learn_edges(int x, int y, int w, int h) {
    double at[2][2], off[2], raw[2] = {mouse_u, mouse_v};
    Uint32 since = SDL_GetTicks() - mouse_at;
    if (!mouse_at || buttons || since < 60)
        return;
    for (int cut = 0; cut < 2; cut++)
        for (int j = 0; j < 2; j++) {
            double r = edges_cut ? 0.075 + 0.85 * raw[j] : raw[j], v = cut ? (r - 0.075) / 0.85 : r;
            at[cut][j] = SDL_clamp(v, 0, 1) * ((j ? h : w) - 1);
        }
    for (int cut = 0; cut < 2; cut++)
        off[cut] = SDL_fabs(at[cut][0] - x) + SDL_fabs(at[cut][1] - y);
    double apart = SDL_fabs(at[0][0] - at[1][0]) + SDL_fabs(at[0][1] - at[1][1]);
    int cut = off[1] < off[0];
    if (since > 3000 || off[cut] * 3 < apart) /* it stands where one of the two puts it, or never will */
        mouse_at = 0;
    if (off[cut] * 3 < apart && cut != edges_cut) {
        int mx, my;
        edges_cut = cut;
        SDL_GetMouseState(&mx, &my);
        send_mouse(mx, my, 0, 0);
    }
}
/* The window takes this size, or what its screen has room for. */
static void fit_window(int w, int h) {
    SDL_Rect r = pp_room(win);
    int x, y;
    double s = SDL_min(1, SDL_min((double)r.w / w, (double)r.h / h));
    w = (int)(w * s), h = (int)(h * s);
    SDL_GetWindowPosition(win, &x, &y);
    SDL_SetWindowSize(win, w, h);
    if (x < r.x || y < r.y || x + w > r.x + r.w || y + h > r.y + r.h)
        SDL_SetWindowPosition(win, r.x + (r.w - w) / 2, r.y + (r.h - h) / 2);
}
/* The same for a size of the Mac's screen. */
static void fit_screen(int w, int h) {
    SDL_Rect r = pp_room(win);
    int points = pp_points(r.h);
    if (w * points > r.w || h * points > r.h)
        points = 1;
    fit_window(w * points, h * points);
}
/* The size of the Mac's screen: what the setting "screen" means here today (room.h), and whether it starts in full screen.
 * Mac OS X keeps what is chosen in its own Displays preferences for the monitor that it knows, by a number (machine.c). The
 * number changes only with this size, or when one is chosen in our settings (settings.cpp): what was chosen in it is then
 * forgotten. */
static int choose_size(int *w, int *h) {
    const char *given = getenv("PT_EDID_MODE"), *setting = pp_setting("screen", "win/1024/768");
    if (given && sscanf(given, "%dx%d", w, h) == 2) /* by the lab */
        return 0;
    char v[48];
    if (fusion) { /* the settings came from another computer, perhaps: they are not read, nor written. A monitor for each size */
        SDL_Rect r = pp_largest_screen();
        *w = r.w, *h = r.h;
        snprintf(v, sizeof v, "%d/%d/%d", 1 << 24 | r.w << 12 | r.h, r.w, r.h), setenv("PP_MONITOR", v, 1);
        snprintf(v, sizeof v, "%dx%d", r.w, r.h), setenv("PT_EDID_MODE", v, 1);
        fprintf(stderr, "window: fusion: the Mac's screen is this computer's, %s\n", v);
        return 1;
    }
    int full = pp_screen_size(setting, win, w, h), n = 0, was_w = 0, was_h = 0;
#ifdef __linux__
    snprintf(v, sizeof v, "/%d/%d", *w, *h);
    if (!full && !strstr(setting, v)) { /* the room available: the window's frame is known once it is there. It is, a little early */
        fit_window(*w - 12, *h - 36);
        SDL_ShowWindow(win);
        for (int top = 0, turn = 0; !top && turn < 25; turn++)
            SDL_Delay(turn ? 20 : 0), SDL_PumpEvents(), SDL_GetWindowBordersSize(win, &top, NULL, NULL, NULL);
        pp_screen_size(setting, win, w, h);
    }
#endif
    sscanf(pp_setting("monitor", "0"), "%d/%d/%d", &n, &was_w, &was_h);
    if (was_w && (was_w != *w || was_h != *h))
        n++, pp_set("macsize", "");
    snprintf(v, sizeof v, "%d/%d/%d", n, *w, *h);
    if (strcmp(v, pp_setting("monitor", "0")))
        pp_set("monitor", v);
    setenv("PP_MONITOR", v, 0);
    snprintf(v, sizeof v, "%dx%d", *w, *h);
    setenv("PT_EDID_MODE", v, 1);
    fprintf(stderr, "window: the Mac's screen: %s, for \"%s\"\n", v, setting);
    return full;
}
/* What was chosen in Mac OS X itself, for our settings window to tell: the last size that has stayed 20 seconds, not that of the
 * screen of the end, nor a game's. After a session that ends well, or to start again (machine.c). */
static unsigned stays_w, stays_h;
static Uint32 size_since;
void pp_keep_size(void) {
    char v[32], *given = getenv("PT_EDID_MODE");
    snprintf(v, sizeof v, "%ux%u", stays_w, stays_h);
    if (stays_w && given && !fusion)
        pp_set("macsize", strcmp(v, given) ? v : "");
}
/* Draws the newest frame, only the rows that changed: what is on the screen is kept (seen) to compare the next one with.
 * again: the window itself needs its picture again. At rest: one comparison of the pixels each time. */
static int drawing; /* a window that present() itself resizes says so at once, on macOS and Windows: uncovered() */
static Uint32 changed; /* when something last did */
static unsigned drawn, most, moving, moved_sum; /* pictures this second, the most in one; the seconds with ten or more, theirs */
#ifdef PP_PROF
static unsigned mouse_sent, shown_sum;
#endif
static void present(int again) {
    static uint32_t seen_cursor, seen_gamma, cursor_h;
    static uint64_t seen_pos;
    static uint8_t *seen; /* the picture's rows, without room between them */
    static size_t seen_room;
    static Uint32 second;
    PtRadeonFrame f = {0};
    drawing = 1;
    if (by_card)
        pp_gl_mine();
    SDL_LockMutex(frames);
    PtRadeon *card = detached ? NULL : *cfg->radeon;
    if (card && pp_picture(card, &f) && (f.pixels || f.metal_texture)) {
        PtHwCursor *c = cfg->hw_cursor;
        uint64_t pos = atomic_load(&c->pos);
        int cx = (int16_t)(pos & 0xffff), cy = (int16_t)(pos >> 16 & 0xffff), visible = pos >> 32 & 1;
        int y0 = 0, y1 = (int)f.height;
        size_t bytes = (size_t)f.width * ((f.bpp + 7) / 8);
        pthread_mutex_lock(&c->lock);
        int moved = pos != seen_pos || c->gen != seen_cursor, curves = c->gamma_gen != seen_gamma;
        int same = held.ticket.seq == f.ticket.seq && held.ticket.epoch == f.ticket.epoch;
        if (seen_room < bytes * f.height) {
            free(seen);
            seen = calloc(seen_room = bytes * f.height, 1);
            if (!seen)
                exit(1);
        }
        if (tex_w == f.width && tex_h == f.height && held.pixels && f.pixels && held.bpp == f.bpp &&
            held.big_endian == f.big_endian && (by_card || !curves) && !memcmp(held.palette, f.palette, sizeof f.palette)) {
#define SAME(y) !memcmp(seen + (size_t)(y) * bytes, f.pixels + (size_t)(y) * f.line, bytes)
            while (y0 < y1 && SAME(y0))
                y0++;
            while (y0 < y1 && SAME(y1 - 1))
                y1--;
            if (moved && !by_card) { /* the rows it leaves and those it comes to */
                int old = (int16_t)(seen_pos >> 16 & 0xffff);
                int top = SDL_max(SDL_min(old, cy), 0);
                int end = SDL_min(SDL_max(old + (int)cursor_h, cy + (int)c->h), (int)f.height);
                if (top < end)
                    y0 = y0 < y1 ? SDL_min(y0, top) : top, y1 = SDL_max(y1, end);
            }
        } else if (tex_w != f.width || tex_h != f.height) {
            if (!fusion && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN))
                pp_keep_shape(win, (int)f.width, (int)f.height);
            if (!fusion && tex_w && !(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)))
                fit_screen((int)f.width, (int)f.height);
            if (tex)
                SDL_DestroyTexture(tex);
            if (!by_card)
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, (int)f.width, (int)f.height);
            tex_w = f.width, tex_h = f.height, size_since = SDL_GetTicks();
        }
#ifdef PP_PROF /* the lab counts the places where the window's red button has been */
        static Uint32 moves, since;
        static long was;
        long red = -1;
        for (long i = (long)f.width * 24; red < 0 && f.bpp == 32 && f.pixels && i < (long)f.width * f.height; i++) {
            const uint8_t *q = f.pixels + i / f.width * f.line + i % f.width * 4;
            unsigned r = q[f.big_endian ? 1 : 2], g = q[f.big_endian ? 2 : 1], b = q[f.big_endian ? 3 : 0];
            if (r > 180 && g < 90 && b < 90)
                red = i;
        }
        moves += red != was || (f.metal_texture && !same), was = red;
        if (SDL_GetTicks() - since >= 1000) {
            fprintf(stderr, "moves: %u in %u ms; mouse sent %u times, %u pictures shown, the Mac's pointer %s\n", moves,
                    SDL_GetTicks() - since, mouse_sent, shown_sum, visible ? "seen" : "hidden");
            moves = mouse_sent = shown_sum = 0, since = SDL_GetTicks();
        }
#endif
        if (visible && pos == seen_pos)
            learn_edges(cx, cy, (int)f.width, (int)f.height);
        seen_pos = pos, seen_cursor = c->gen, seen_gamma = c->gamma_gen, cursor_h = c->h;
        for (int y = y0; y < y1 && f.pixels; y++) /* first: the guest may be drawing there now, and what is shown is what is kept */
            memcpy(seen + (size_t)y * bytes, f.pixels + (size_t)y * f.line, bytes);
        SDL_Rect band = {0, y0, (int)f.width, y1 - y0};
        uint32_t pal[256];
        for (unsigned i = 0; i < 256; i++)
            pal[i] = (uint32_t)f.palette[i][0] << 16 | (uint32_t)f.palette[i][1] << 8 | f.palette[i][2];
        void *out;
        int pitch;
        if (by_card) { /* the pointer and the curves are the card's work; so is the picture, when it has drawn it */
            if (f.pixels && y0 < y1) {
                static uint32_t *rgb;
                static size_t room;
                if (room < (size_t)f.width * f.height && (rgb = realloc(rgb, (room = (size_t)f.width * f.height) * 4)) == NULL)
                    exit(1);
                for (int y = y0; y < y1; y++)
                    row(&f, pal, seen + (size_t)y * bytes, rgb + (size_t)(y - y0) * f.width);
                pp_gl_rows(rgb, (int)f.width, (int)f.height, y0, y1 - y0);
            }
            if (moved)
                pp_gl_pointer(c->image, c->w, c->h);
            if (curves)
                pp_gl_curves(c->gamma_on ? c->gamma : NULL);
            again |= moved || curves || (f.pixels ? y0 < y1 : !same);
        } else if (tex && y0 < y1 && !SDL_LockTexture(tex, &band, &out, &pitch)) {
            for (int y = y0; y < y1; y++) {
                uint32_t *d = (uint32_t *)((uint8_t *)out + (size_t)(y - y0) * (size_t)pitch);
                row(&f, pal, seen + (size_t)y * bytes, d);
                if (visible)
                    cursor_row(c, cx, cy, (unsigned)y, d, f.width);
                if (c->gamma_on)
                    for (unsigned x = 0; x < f.width; x++)
                        d[x] = (c->gamma[d[x] >> 16 & 255] & 0xff0000) | (c->gamma[d[x] >> 8 & 255] & 0xff00) |
                               (c->gamma[d[x] & 255] & 255);
            }
            SDL_UnlockTexture(tex);
            again = 1;
        }
        pthread_mutex_unlock(&c->lock);
        seen_pointer |= visible;
        /* One pointer: once the guest has shown one, never this computer's again. A program that hides the guest's draws its own (the
         * brushes of Photoshop), or wants none (a text being typed, a full screen). */
        SDL_ShowCursor(seen_pointer || fusion ? SDL_DISABLE : SDL_ENABLE);
        PtRadeonFrame old = held;
        held = f, f = old;
    }
    if (card && f.width)
        pt_radeon_frame_release(card, &f);
    if (SDL_GetTicks() - second >= 1000) {
        most = SDL_max(most, drawn);
        if (drawn >= 10)
            moving++, moved_sum += drawn;
        drawn = 0, second = SDL_GetTicks();
    }
    if (again && tex_w && (tex || (by_card && held.width))) {
        int rw, rh, ww, wh;
        drawn++, changed = SDL_GetTicks();
#ifdef PP_PROF
        shown_sum++;
#endif
        if (by_card)
            SDL_GL_GetDrawableSize(win, &rw, &rh);
        else
            SDL_GetRendererOutputSize(ren, &rw, &rh);
        SDL_GetWindowSize(win, &ww, &wh);
        double s = SDL_min((double)rw / tex_w, (double)rh / tex_h);
        if (s > 1 && s - (int)s < 0.02 * s && SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))
            s = (int)s; /* just above a whole scale: the whole one, every pixel the same size */
        SDL_Rect r = {0, 0, (int)(tex_w * s + 0.5), (int)(tex_h * s + 0.5)};
        r.x = (rw - r.w) / 2, r.y = (rh - r.h) / 2;
        if (by_card) {
            uint64_t pos = seen_pos;
            pp_gl_show(&r, s != (int)s, (int)tex_w, (int)tex_h, pos >> 32 & 1, (int16_t)(pos & 0xffff), (int16_t)(pos >> 16 & 0xffff), held.metal_texture);
        } else {
            SDL_SetTextureScaleMode(tex, s == (int)s ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, &r);
            SDL_RenderPresent(ren);
        }
        double k = rw ? (double)ww / rw : 1; /* a Retina screen has more pixels than points; the mouse counts points */
        r = (SDL_Rect){(int)(r.x * k), (int)(r.y * k), (int)(r.w * k), (int)(r.h * k)};
        if (!SDL_RectEquals(&r, &shown)) { /* the mouse is over another place of the guest's screen now */
            shown = r;
            SDL_GetMouseState(&ww, &wh);
            if (SDL_GetMouseFocus() == win)
                send_mouse(ww, wh, 0, 0);
        }
    }
    SDL_UnlockMutex(frames); /* not before: the picture shown is the card's own */
    drawing = 0;
}

/* ---- mouse and keyboard ---------------------------------------------------------------------------------------- */

static void send(PtInputEvent e) { pt_input_send(cfg->input, &e); }
/* The guest has an absolute tablet: positions go from 0 to 32767 over its screen, whatever the window's size. */
static int kept; /* the mouse is a game's: it has the steps, not the places (mouse_care) */
static void send_mouse(int x, int y, int wheel, int pan) {
    if (kept) {
        send((PtInputEvent){.type = PT_INPUT_RELATIVE, .buttons = buttons, .wheel = wheel, .pan = pan});
        return;
    }
    if (shown.w < 2 || shown.h < 2)
        return;
    double u = (double)(x - shown.x) / (shown.w - 1), v = (double)(y - shown.y) / (shown.h - 1);
    mouse_u = u = SDL_clamp(u, 0, 1), mouse_v = v = SDL_clamp(v, 0, 1), mouse_at = SDL_GetTicks() | 1;
#ifdef PP_PROF
    mouse_sent++;
#endif
    if (edges_cut)
        u = 0.075 + 0.85 * u, v = 0.075 + 0.85 * v;
    send((PtInputEvent){.type = PT_INPUT_ABSOLUTE, .buttons = buttons, .x = (int32_t)(u * 32767),
                        .y = (int32_t)(v * 32767), .wheel = wheel, .pan = pan});
}
/* What this keyboard's Ctrl, Alt and Windows (Command) keys are for the Mac, a letter each: c Control, o Option, m Command
 * (ShapeShiftShaver's setting "modkeys"). Unset: what is printed on an Apple keyboard, and on another one the places a Mac
 * gives them, Command on Alt and Option on the Windows key. */
static char modkeys[4] = "cmo";
#ifdef __linux__
static int hid_apple(const char *swap) { /* Linux itself can exchange an Apple keyboard's keys */
    char path[80];
    snprintf(path, sizeof path, "/sys/module/hid_apple/parameters/%s", swap);
    FILE *f = fopen(path, "r");
    int c = f ? fgetc(f) : '0';
    if (f)
        fclose(f);
    return c != '0' && c != 'N';
}
#endif
/* What the setting means when it says nothing; the settings window shows it. */
const char *pp_modkeys(void) {
    static char keys[4];
    strcpy(keys, "cmo");
#ifdef __APPLE__
    strcpy(keys, "com");
#elif defined __linux__
    char line[256] = "";
    FILE *f = fopen("/sys/class/dmi/id/sys_vendor", "r"); /* a computer made by Apple: a Mac keyboard, whoever made it */
    if (f) {
        if (fgets(line, sizeof line, f) && strstr(line, "Apple"))
            strcpy(keys, "com");
        fclose(f);
    }
    f = fopen("/proc/bus/input/devices", "r");
    for (int apple = 0; f && fgets(line, sizeof line, f);)
        if (*line == 'I') /* the maker: Apple on a cable, Apple on Bluetooth */
            apple = strstr(line, "Vendor=05ac") || strstr(line, "Vendor=004c");
        else if (*line == 'H' && apple && strstr(line, "sysrq")) /* it has a left Alt key: a keyboard */
            strcpy(keys, hid_apple("swap_ctrl_cmd") ? "moc" : hid_apple("swap_opt_cmd") ? "cmo" : "com");
    if (f)
        fclose(f);
#endif
    return keys;
}
static int mackeys;
static void find_modkeys(void) {
    mackeys = !strcmp(pp_setting("mackeys", "true"), "true");
    const char *wish = getenv("PP_MODKEYS");
    strcpy(modkeys, wish && strlen(wish) == 3 && strspn(wish, "com") == 3 ? wish : pp_modkeys());
}
/* SDL's scancodes are the USB keyboard's own numbers: nothing else to translate. */
static unsigned usage(SDL_Scancode s) {
    if (s >= SDL_SCANCODE_LCTRL && s <= SDL_SCANCODE_RGUI && (s & 3) != 1) { /* in fours: Ctrl, Shift, Alt, Windows */
        char c = modkeys[s & 3 ? (s & 3) - 1 : 0];
        return (s & ~3u) + (c == 'c' ? 0 : c == 'o' ? 2 : 3);
    }
    /* The guest has an American keyboard (hid.c), for which two keys of the European ones are exchanged: the one left
     * of the 1 and the one right of the left Shift ("@" and "<" in French). */
    if ((s == SDL_SCANCODE_GRAVE || s == SDL_SCANCODE_NONUSBACKSLASH) &&
        SDL_GetKeyFromScancode(SDL_SCANCODE_GRAVE) != SDLK_BACKQUOTE)
        return SDL_SCANCODE_GRAVE + SDL_SCANCODE_NONUSBACKSLASH - (unsigned)s;
    return s <= SDL_SCANCODE_RGUI ? (unsigned)s : 0;
}
static unsigned held_mods; /* the Mac's Ctrl, Shift, Option, Command keys that are down, left then right: 8 bits */
static unsigned let_go;    /* those that were down with Command when it was let go, and when */
static Uint32 let_go_at;
static void command_goes(void) {
    if (held_mods & 0x88)
        let_go = held_mods, let_go_at = SDL_GetTicks() | 1;
}
static void key(SDL_Scancode s, int down, const char *how) {
    static unsigned told;
    unsigned u = usage(s), bit = u >= SDL_SCANCODE_LCTRL && u <= SDL_SCANCODE_RGUI ? 1u << (u - SDL_SCANCODE_LCTRL) : 0;
    if (!down && bit & 0x88)
        command_goes();
    held_mods = down ? held_mods | bit : held_mods & ~bit;
    if (bit && down && !(told & 1u << (s - SDL_SCANCODE_LCTRL))) { /* once for each: when a key does not do what it should */
        told |= 1u << (s - SDL_SCANCODE_LCTRL);
        fprintf(stderr, "keyboard: %s%s is the Mac's %s\n", SDL_GetScancodeName(s), how,
                (const char *[]){"Control", "Shift", "Option", "Command"}[u & 3]);
    }
    if (u)
        send((PtInputEvent){.type = PT_INPUT_KEY, .usage = u, .pressed = down});
}
#ifdef __linux__
/* A desktop can keep the Windows (Command) key for its menu: its press never comes, or the window loses the keyboard for a
 * moment, and the Mac takes Command-J for a J. But every key and click of X11 tells which of these keys are down. */
static void x11_mods(const SDL_SysWMmsg *m) {
    static const struct {
        unsigned mask;
        SDL_Scancode s;
    } all[] = {{ControlMask, SDL_SCANCODE_LCTRL}, {Mod1Mask, SDL_SCANCODE_LALT}, {Mod4Mask, SDL_SCANCODE_LGUI}};
    const XEvent *x = &m->msg.x11.event;
    unsigned state;
    if (m->subsystem != SDL_SYSWM_X11 || SDL_GetKeyboardFocus() != win)
        return;
    if (x->type == KeyPress)
        state = x->xkey.state;
    else if (x->type == ButtonPress)
        state = x->xbutton.state;
    else if (x->type == MotionNotify)
        state = x->xmotion.state;
    else
        return;
    if (!(held_mods & 0xDD)) { /* none that we know of, but for Shift */
        for (int i = 0; i < 3; i++)
            if (state & all[i].mask)
                key(all[i].s, 1, " (kept by the desktop)");
    } else if (!(state & (ControlMask | Mod1Mask | Mod3Mask | Mod4Mask | Mod5Mask))) /* Mod5: the right Alt */
        for (int i = 0; i < 8; i++)
            if (held_mods & 0xDD & 1u << i) {
                command_goes();
                held_mods &= ~(1u << i);
                send((PtInputEvent){.type = PT_INPUT_KEY, .usage = SDL_SCANCODE_LCTRL + i});
            }
}
#endif
/* The whole keyboard is the Mac's while our window is in front: the desktop's own shortcuts rest, Command-W, Command-Q and Command-Tab
 * go to Mac OS X (ORCHESTRE 012, 7; ShapeShiftShaver's keyboard_care, r94, and its setting "mackeys"). Given back when another window
 * comes in front, and for our settings. X11: a grab, which passes before the desktop's own; a desktop that holds the keyboard itself
 * while it changes windows (Alt+Tab) makes it fail, and SDL does not say so: again, three times. macOS: mac.m. Windows:
 * sss/keyboard_windows.cpp, from the program's start. */
static Uint32 in_front; /* since when; 0: another window is */
static void keyboard_care(int ours) {
    int on = ours && mackeys;
#ifdef __APPLE__
    pp_mac_shortcuts(on && SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS);
#elif defined __linux__
    static const Uint32 again_ms[] = {200, 800, 2500};
    static Uint32 since;
    static int tries = 3;
    if (in_front != since)
        since = in_front, tries = 0;
    if (on && since && tries < 3 && SDL_GetTicks() - since > again_ms[tries]) {
        tries++;
        SDL_SetWindowKeyboardGrab(win, SDL_FALSE);
    }
    SDL_SetWindowKeyboardGrab(win, on ? SDL_TRUE : SDL_FALSE);
#else
    (void)on;
#endif
}
#ifdef __linux__
#include "sss/x_key_down.h"
#endif
/* The belt, where that fails: a desktop that closes the window in front by Command-W or Command-Q (Trinity with a Mac's keys) says only
 * "close", with Command held or just let go. It was for the Mac: it gets its W or Q, and the Mac is never turned off so. 1: that was it. */
static int closed_by_command(void) {
    unsigned mods = held_mods & 0x88 ? held_mods : let_go_at && SDL_GetTicks() - let_go_at < 300 ? let_go : 0, missing;
    SDL_Keycode sym = 0;
#ifdef __linux__
    sym = x_key_down('q') ? SDLK_q : x_key_down('w') ? SDLK_w : 0;
#endif
    if (!mods && !sym)
        return 0;
    if (!sym && modkeys[1] == 'm') /* Alt is Command here: Alt+F4, and the Mac has had its F4 */
        return 1;
    if (!sym)
        sym = SDLK_w;
    if (!(mods & 0x88)) { /* the desktop's Command key is another here (Option): Command alone */
        send((PtInputEvent){.type = PT_INPUT_RELEASE});
        held_mods = 0, mods = 8;
    }
    missing = mods & ~held_mods;
    unsigned k = SDL_GetScancodeFromKey(sym); /* the key that bears the letter, wherever this keyboard has it */
    for (unsigned i = 0; i < 8; i++)
        if (missing & 1u << i)
            send((PtInputEvent){.type = PT_INPUT_KEY, .usage = SDL_SCANCODE_LCTRL + i, .pressed = 1});
    send((PtInputEvent){.type = PT_INPUT_KEY, .usage = k, .pressed = 1});
    send((PtInputEvent){.type = PT_INPUT_KEY, .usage = k});
    for (unsigned i = 0; i < 8; i++)
        if (missing & 1u << i)
            send((PtInputEvent){.type = PT_INPUT_KEY, .usage = SDL_SCANCODE_LCTRL + i});
    fprintf(stderr, "keyboard: the desktop asked to close the window, Command held: Command-%c for the Mac\n", sym == SDLK_q ? 'Q' : 'W');
    return 1;
}

/* A mouse for games. They hide the Mac's pointer, hold it in one place and read the mouse's steps; the tablet of send_mouse() has none
 * to give (Halo: its pointer stayed in the corner). Then this computer's pointer is held too, and its steps go to the Mac's other mouse.
 * By itself in a game's own screen: the Mac took another size and hid its pointer within 15 s, for a second. A hidden pointer alone is
 * no game: Photoshop's brushes and a text being typed hide it too, and the Mac's card says the same of all. A game in a window:
 * Ctrl+Alt+G, which also takes the mouse back. It ends when the Mac shows its pointer again, or another window comes in front. */
static int asked_for, not_now; /* by that key: kept though the pointer is seen; not kept until it is seen again */
static void keep_mouse(int on, const char *why) {
    if (on == kept || (on && (buttons || SDL_SetRelativeMouseMode(SDL_TRUE))))
        return;
    kept = on;
    if (!on)
        SDL_SetRelativeMouseMode(SDL_FALSE), asked_for = 0;
    send((PtInputEvent){.type = PT_INPUT_RELATIVE});
    fprintf(stderr, "mouse: %s (%s)\n", on ? "its steps, for a game" : "its places again", why);
}
static void mouse_care(void) {
    static unsigned w, h, usual_w, usual_h; /* usual: the size in which the pointer was last seen for 5 s: no game's */
    static Uint32 sized, hidden, seen;
    static int game;
    if (w != tex_w || h != tex_h) {
        w = tex_w, h = tex_h, game = 0, seen = 0;
        sized = usual_w && (w != usual_w || h != usual_h) ? SDL_GetTicks() | 1 : 0;
    }
    if (!seen_pointer || atomic_load(&cfg->hw_cursor->pos) >> 32 & 1) {
        hidden = not_now = 0;
        if (!seen)
            seen = SDL_GetTicks() | 1;
        else if (seen_pointer && !game && SDL_GetTicks() - seen > 5000) /* a game's pause, or Dashboard over it, makes its size no usual one */
            usual_w = w, usual_h = h, sized = 0;
        if (!asked_for)
            keep_mouse(0, "the Mac shows its pointer");
        return;
    }
    seen = 0;
    if (!hidden)
        hidden = SDL_GetTicks() | 1;
    if (sized && SDL_GetTicks() - hidden > 1000) {
        game |= SDL_GetTicks() - sized < 15000;
        if (game && !not_now && SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)
            keep_mouse(1, "a game's screen");
    }
}
void pp_session_settings(int (*insert)(const char *, int)); /* main.c */
/* Another loop has the events, and our picture is to be drawn from here: the settings window's, when it is moved over ours;
 * on macOS and Windows also the system's own, for as long as the window is resized by hand. */
static int elsewhere =
#ifdef __linux__
        0;
#else
        1;
#endif
static int uncovered(void *unused, SDL_Event *e) {
    if (elsewhere && !drawing && e->type == SDL_WINDOWEVENT && e->window.windowID == SDL_GetWindowID(win) &&
        (e->window.event == SDL_WINDOWEVENT_EXPOSED || e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED))
        present(1);
    return unused != NULL;
}
static void full_screen(int full) {
#ifdef __APPLE__
    if (!full)
        pp_mac_edges(win, 1);
#endif
    if (fusion)
        return;
    if (full)
        pp_keep_shape(win, 0, 0);
    SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!full)
        pp_keep_shape(win, (int)tex_w, (int)tex_h);
}
static void settings(int *again) {
    int full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN, was = elsewhere;
    buttons = held_mods = 0;
    send((PtInputEvent){.type = PT_INPUT_RELEASE});
    keep_mouse(0, "our settings");
    keyboard_care(0);
    if (full)
        full_screen(0);
    SDL_ShowCursor(SDL_ENABLE);
    elsewhere = 1;
    pp_session_settings(cfg->media);
    SDL_FlushEvents(SDL_KEYDOWN, SDL_KEYUP); /* the same keys twice: not again */
    elsewhere = was;
    if (full)
        full_screen(1);
    find_modkeys();
    *again = 1;
}
static Uint32 window_changed; /* when */
static int before_w, before_h;  /* the window's size, before it went to the taskbar */
static void event(const SDL_Event *e, int *again) {
    int x, y;
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_COMMA && e->key.keysym.mod & KMOD_CTRL && (!fusion || e->key.keysym.mod & KMOD_ALT)) { /* as ShapeShiftShaver */
        settings(again);
        return;
    }
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_g && e->key.keysym.mod & KMOD_CTRL && e->key.keysym.mod & KMOD_ALT && !(e->key.keysym.mod & KMOD_SHIFT)) { /* as ShapeShiftShaver */
        if (!e->key.repeat) {
            int on = !kept;
            keep_mouse(on, "Ctrl+Alt+G");
            asked_for = on && atomic_load(&cfg->hw_cursor->pos) >> 32 & 1; /* asked while the pointer was seen: to the key alone */
            not_now = !on;
        }
        return;
    }
    switch (e->type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        if (e->key.keysym.scancode == SDL_SCANCODE_RETURN && e->key.keysym.mod & KMOD_CTRL && !fusion) { /* as ShapeShiftShaver */
            if (e->type == SDL_KEYDOWN && !e->key.repeat)
                full_screen(!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
        } else if (!e->key.repeat) /* the guest repeats keys itself */
            key(e->key.keysym.scancode, e->type == SDL_KEYDOWN, "");
        break;
    }
#ifdef __linux__
    case SDL_SYSWMEVENT:
        x11_mods(e->syswm.msg);
        break;
#endif
    case SDL_MOUSEMOTION:
        if (kept)
            send((PtInputEvent){.type = PT_INPUT_RELATIVE, .buttons = buttons, .x = e->motion.xrel, .y = e->motion.yrel});
        else
            send_mouse(e->motion.x, e->motion.y, 0, 0);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP: {
        unsigned b = e->button.button == SDL_BUTTON_LEFT ? 1 : e->button.button == SDL_BUTTON_RIGHT ? 2 : kept ? 8 : 4; /* a game's middle button is its own: as the third, Tiger
                                                                                                                                  * opens Dashboard; as the fourth, nothing of Tiger's wants it */
        buttons = e->type == SDL_MOUSEBUTTONDOWN ? buttons | b : buttons & ~(b & 12 ? 12 : b);
        SDL_CaptureMouse(buttons ? SDL_TRUE : SDL_FALSE); /* a drag goes on outside the window */
        if (fusion && buttons && !(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS))
            SDL_SetWindowInputFocus(win); /* another program's window had the keyboard: no window manager gives it back */
        send_mouse(e->button.x, e->button.y, 0, 0);
        break;
    }
    case SDL_MOUSEWHEEL:
        SDL_GetMouseState(&x, &y);
        send_mouse(x, y, e->wheel.y, e->wheel.x);
        break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            in_front = SDL_GetTicks() | 1;
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) { /* no key stays down in the guest */
            in_front = 0;
            command_goes();
            keep_mouse(0, "another window is in front");
            buttons = held_mods = 0;
            send((PtInputEvent){.type = PT_INPUT_RELEASE});
        } else if (e->window.event == SDL_WINDOWEVENT_MINIMIZED)
            SDL_GetWindowSize(win, &before_w, &before_h);
        else if (e->window.event == SDL_WINDOWEVENT_RESTORED && before_w && !(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
            SDL_GetWindowSize(win, &x, &y); /* Windows cuts one that is higher than the screen: black bands (issue 4) */
            if (x != before_w || y != before_h)
                fit_window(before_w, before_h);
            before_w = 0;
        } else /* shown, uncovered, resized, moved to another screen... rare enough: always draw */
            *again = 1, window_changed = SDL_GetTicks() | 1;
        break;
    }
}

/* ---- the window's life ------------------------------------------------------------------------------------------ */

static char own_title[128];
/* The window's title: what is told, or the program's name; and when the Mac's screen is larger than the room here, how much smaller
 * it is shown (1360 x 768 in a window was taken for 1280 x 720: issue 8). */
static void set_title(const char *told) {
    static char now[256];
    static char *said;
    char t[256];
    int w = 0, h = 0;
    if (told != own_title)
        SDL_free(said), said = told ? SDL_strdup(told) : NULL;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    unsigned share = tex_w ? ((unsigned)w * 100 + tex_w / 2) / tex_w : 100;
    if (said || share >= 99 || SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)
        snprintf(t, sizeof t, "%s", said ? said : own_title);
    else
        snprintf(t, sizeof t, "%s (%u x %u, shown at %u %%)", own_title, (unsigned)tex_w, (unsigned)tex_h, share);
    if (strcmp(t, now))
        SDL_SetWindowTitle(win, strcpy(now, t));
}
static void box(const char *text, int question) {
    const char *command = strstr(text, "\n$ ");
    char *shown = SDL_strdup(text), *line = shown, *space = NULL; /* some systems' boxes do not fold long lines */
    for (char *p = shown; *p; p++) {
        if (*p == '\n')
            line = p + 1, space = NULL;
        else if (*p == ' ')
            space = p;
        if (p - line < 90)
            continue;
        if (!strncmp(line, "$ ", 2)) { /* the button copies all of it */
            memcpy(p - 3, "...", 3);
            memmove(p, p + strcspn(p, "\n"), strlen(p + strcspn(p, "\n")) + 1);
            line = p--, space = NULL;
        } else if (space)
            *space = '\n', line = space + 1, space = NULL;
    }
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Copy the command"},
                                                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "OK"}};
    static const SDL_MessageBoxButtonData choice[] = {{0, 2, "Never ask"}, {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Not now"},
                                                      {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Give it to the Mac"}};
    const SDL_MessageBoxData b = {SDL_MESSAGEBOX_INFORMATION, win, own_title, shown, question ? 3 : command ? 2 : 1,
                                  question ? choice : command ? buttons : buttons + 1, NULL};
    int answer = 0, e = SDL_ShowMessageBox(&b, &answer);
    if (question)
        pp_usb_answer(e ? 0 : answer);
    else if (!e && answer == 1 && command) {
        char *all = SDL_strdup(command + 3);
        all[strcspn(all, "\n")] = 0;
        SDL_SetClipboardText(all);
        SDL_free(all);
    }
    SDL_free(shown);
}
int pp_tell(const char *text, int box) {
    SDL_Event e = {.type = ended + 1};
    if (!ended) /* no window yet */
        return 0;
    e.user.code = box;
    e.user.data1 = text ? SDL_strdup(text) : NULL;
    return SDL_PushEvent(&e) == 1;
}

#ifdef __APPLE__
static void menu_settings(void) { /* not from here, inside the menu: from our own loop */
    SDL_Event e = {.type = ended + 2};
    SDL_PushEvent(&e);
}
#endif

static _Atomic int look; /* the window waits for the next picture */
void pp_look(void) {
    if (atomic_exchange(&look, 0))
        SDL_PushEvent(&(SDL_Event){.type = ended + 3});
}
static int machine_thread(void *arg) {
    (void)arg;
    exit_code = cfg->machine();
    SDL_Event e = {.type = ended};
    SDL_PushEvent(&e);
    return 0;
}
void pt_stand_window_ready(void) {}
/* Machine's thread, before its devices go: no frame is in use any more, and none will be asked for. */
void pt_stand_window_detach(void) {
    if (!frames)
        return; /* no window (--shots alone) */
    SDL_LockMutex(frames);
    if (held.width)
        pt_radeon_frame_release(*cfg->radeon, &held);
    held = (PtRadeonFrame){0};
    detached = 1;
    SDL_UnlockMutex(frames);
}
int pt_stand_window_main(PtStandWindow *w) {
    cfg = w;
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_ALLOW_ALT_TAB_WHILE_GRABBED, "0");
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    fusion = getenv("PP_FUSION") != NULL;
    if (fusion)
        SDL_SetHint(SDL_HINT_X11_FORCE_OVERRIDE_REDIRECT, "1"); /* no window manager is asked, nor needed */
    find_modkeys();
#ifdef __linux__
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
#elif defined _WIN32
    WindowsKeyboardInit();
    SDL_SetHint(SDL_HINT_WINDOWS_NO_CLOSE_ON_ALT_F4, "1"); /* Command-F4 is the Mac's */
#endif
    if (SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "window: %s\n", SDL_GetError());
        return 1;
    }
    /* The guest's display driver offers the usual resolutions up to this one (guest/ndrv/display.c): the largest screen's. */
    char mode[32];
    SDL_Rect best = pp_largest_screen();
    snprintf(mode, sizeof mode, "%dx%d", best.w, best.h);
    setenv("PT_HOST_SCREEN", mode, 0);
    int width = 1024, height = 768;
    const char *name = getenv("PT_MACHINE_NAME");
    snprintf(own_title, sizeof own_title, "%s", name && *name ? name : "Ptolemy-Ports " PP_VERSION);
    const char *card = getenv("PP_CARD");
    const Uint32 flags = (fusion ? SDL_WINDOW_BORDERLESS : SDL_WINDOW_RESIZABLE) | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN;
    if (card ? !strcmp(card, "radeon") : !strcmp(pp_setting("gfxaccel", "false"), "true"))
        win = pp_gl_open(own_title, width, height, flags);
    pp_card_draws = by_card = win != NULL;
    if (!win) {
        win = SDL_CreateWindow(own_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
        ren = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
    }
#ifdef _WIN32
    sdl_window = win;
#endif
    frames = SDL_CreateMutex();
    ended = SDL_RegisterEvents(4);
    if (!(ren || by_card) || !frames) {
        fprintf(stderr, "window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RendererInfo info = {.name = "the card's OpenGL"};
    if (ren)
        SDL_GetRendererInfo(ren, &info);
    fprintf(stderr, "window: SDL %s, %s, drawn by %s; modkeys %s\n", SDL_GetRevision(), SDL_GetCurrentVideoDriver(),
            info.name, modkeys);
    int full = choose_size(&width, &height);
    if (fusion) {
        SDL_Rect r = {0, 0, width, height};
        SDL_GetDisplayBounds(0, &r);
        SDL_SetWindowPosition(win, r.x, r.y), SDL_SetWindowSize(win, r.w, r.h);
    } else
        fit_screen(width, height); /* before it is seen: with its title in reach, whole beside the taskbar (issue 3) */
    SDL_ShowWindow(win);
    if (fusion)
        SDL_SetWindowInputFocus(win);
    if (full)
        full_screen(1);
    SDL_AddEventWatch(uncovered, NULL);
#ifdef __APPLE__
    pp_mac_menu(menu_settings);
#endif
    SDL_StartTextInput(); /* undone at once: with it on, some systems open an on-screen keyboard or eat dead keys */
    SDL_StopTextInput();
    SDL_Thread *t = SDL_CreateThread(machine_thread, "machine", NULL);
    if (!t)
        return 1;
    for (int run = 1, again = 1; run;) {
        SDL_Event e;
        /* While something moves, a look at each vertical blank of the Mac's card (pp_look), and at each move of the mouse: a clock of our own
         * was a little slower than the Mac's, and missed pictures. When nothing does, fewer looks. */
        int soon = SDL_GetTicks() - changed < 1000;
        atomic_store(&look, soon);
        int got = SDL_WaitEventTimeout(&e, soon ? 34 : 50);
        for (; got; got = SDL_PollEvent(&e)) {
            if (e.type == ended + 3)
                continue;
            changed = SDL_GetTicks();
            if (pp_clipboard(&e, win))
                continue;
            if (e.type == ended)
                run = 0;
            else if (e.type == ended + 1) { /* pp_tell */
                if (e.user.code)
                    box(e.user.data1, e.user.code == 2);
                else
                    set_title(e.user.data1);
                SDL_free(e.user.data1);
            }
            else if (e.type == ended + 2)
                settings(&again);
            else if (e.type == SDL_DROPFILE) {
                if (pp_dropped(e.drop.file, w->media))
                    atomic_store(w->stop, 1);
                SDL_free(e.drop.file);
            } else if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE && e.window.windowID == SDL_GetWindowID(win))) {
                /* While a system runs, the close box is the Mac's power key: the system itself then offers Shut Down.
                 * Again within 20 s, or before any system runs, it is the plug: the machine closes its disk and ends,
                 * and `ended` comes.
                 * The box is the window's own event: SDL makes a "quit" of it only for the last window, and the graphics
                 * card's hidden one is another (issue 12: the box did nothing when the card drew). Where SDL still adds
                 * its "quit" to the same click, that one is not a second click. */
                static Uint32 asked, box;
                if (e.type == SDL_QUIT && box && SDL_GetTicks() - box < 1000)
                    continue;
                if (e.type != SDL_QUIT)
                    box = SDL_GetTicks() | 1;
                if (seen_pointer && closed_by_command())
                    continue;
                if (seen_pointer && (!asked || SDL_GetTicks() - asked > 20000)) {
                    asked = SDL_GetTicks() | 1;
                    held_mods = 0;
                    send((PtInputEvent){.type = PT_INPUT_RELEASE}); /* Command, Control and this key together restart a Mac at once */
                    send((PtInputEvent){.type = PT_INPUT_KEY, .usage = SDL_SCANCODE_POWER, .pressed = 1});
                    send((PtInputEvent){.type = PT_INPUT_KEY, .usage = SDL_SCANCODE_POWER});
                } else
                    atomic_store(w->stop, 1);
            }
            else
                event(&e, &again);
        }
        if (run)
            keyboard_care(1), mouse_care(), present(again), set_title(own_title), sound_as_needed();
        if (SDL_GetTicks() - size_since > 20000)
            stays_w = tex_w, stays_h = tex_h;
        again = 0;
#ifdef __APPLE__
        if (window_changed && SDL_GetTicks() - window_changed > 2000) { /* it has come to rest, in full screen or not */
            pp_keep_shape(win, (int)tex_w, (int)tex_h);
            pp_mac_edges(win, 0);
            window_changed = 0;
        }
#endif
    }
    SDL_WaitThread(t, NULL);
    if (!exit_code)
        pp_keep_size();
    fprintf(stderr, "window: at most %u pictures in a second; %.0f on average while something moved (%u s)\n", most, moving ? (double)moved_sum / moving : 0, moving);
    if (by_card)
        pp_gl_close();
    else
        SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return exit_code;
}

/* ---- sound: this computer's is open only while the Mac plays something, and ten seconds more. An open one wakes this program and
 * the computer's own sound a hundred times a second, and keeps its circuits awake, for silence. ------------------------------ */

static _Atomic float gain = 1;
struct PtAudioHost {
    SDL_AudioDeviceID id;
    PtPcm *pcm;
    float played[2], next[2]; /* the last sample of the Mac's that was reached, and the one after it */
    uint32_t at, step;        /* where between the two, and how far to go each time, in 65536ths: 65536, the Mac's own samples */
    int go, level;            /* faster or slower, 0 as a rule; how many wait, on average, in sixteenths */
    unsigned opening;         /* how long this computer took, ms */
};
static PtAudioHost *sound; /* under this lock, but for render() */
static pthread_mutex_t sound_lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic int sound_asked;
static _Atomic uint64_t sound_gap; /* the longest time that the Mac's sound went without service */
/* The Mac's samples as they are. When too many wait (the opening took its time) or too few (two clocks are never the same), silence
 * is left out and the rest goes a little faster or slower, between the samples: a jump, or one sample less, is heard as a click. */
static void render(void *opaque, Uint8 *out, int bytes) {
    PtAudioHost *h = opaque;
    PtPcm *p = h->pcm;
    float *s = (float *)out, g = atomic_load_explicit(&gain, memory_order_relaxed), in[2 * 1100];
    const int primed = atomic_load(&p->primed);
    unsigned n = (unsigned)bytes / 8, part, waiting = pt_pcm_queued(p), kept = atomic_load(&p->latency);
    const unsigned most = primed ? kept : kept + 2 * n; /* two parts at once are asked for at the start */
    h->level = primed ? h->level + ((int)waiting * 16 - h->level) / 16 : 16 * (int)(waiting > kept ? waiting : kept);
    if (waiting > most) {
        uint32_t at = atomic_load(&p->read);
        for (float *q = p->samples[at % PT_PCM_CAPACITY]; waiting > most && !q[0] && !q[1]; q = p->samples[at % PT_PCM_CAPACITY])
            at++, waiting--, h->level = 16 * (int)waiting;
        atomic_store(&p->read, at);
    }
    const int over = h->level / 16 - (int)kept; /* as a rule from -n to 0 */
    if (over > 1323 || over < -1323 - (int)n) /* 30 ms */
        h->go = over > 4410 ? 655 : over > 0 ? 131 : -131; /* 1 %, 0.2 % */
    else if (h->go > 0 ? over <= 0 : over >= -(int)n)
        h->go = 0;
    if (h->go)
        h->step = 65536 + h->go;
    for (; n; n -= part) {
        const int by = (int)h->step - 65536, rest = h->at & 65535;
        part = n < 1000 ? n : 1000;
        if (by && !h->go) { /* back on the Mac's own samples, when it passes by one */
            const unsigned k = by > 0 ? (65535 - rest) / by + 1 : rest / -by;
            if (rest < abs(by))
                h->at -= rest, h->step = 65536;
            else if (k < part)
                part = k;
        }
        pt_pcm_render(p, in, (unsigned)((h->at + (uint64_t)(part - 1) * h->step) >> 16));
        const float *f = in;
        for (unsigned i = 0; i < part; i++, s += 2, h->at += h->step) {
            for (; h->at >> 16; h->at -= 65536, f += 2)
                memcpy(h->played, h->next, sizeof h->next), memcpy(h->next, f, sizeof h->next);
            const float x = (float)h->at / 65536;
            s[0] = g * (h->played[0] + (h->next[0] - h->played[0]) * x);
            s[1] = g * (h->played[1] + (h->next[1] - h->played[1]) * x);
        }
    }
}
void pt_audio_set_gain(float g) { atomic_store_explicit(&gain, g < 0 ? 0 : g > 1 ? 1 : g, memory_order_relaxed); }
static void sound_as_needed(void) { /* each turn of the window's loop */
    static Uint32 last;
    static int failed;
    pthread_mutex_lock(&sound_lock);
    PtAudioHost *h = sound;
    if (h && (!atomic_load(&h->pcm->stopped) || pt_pcm_queued(h->pcm))) {
        last = SDL_GetTicks();
        if (!h->id && !failed) {
            SDL_AudioSpec want = {.freq = PT_PCM_RATE, .format = AUDIO_F32SYS, .channels = 2, .samples = 512, .callback = render, .userdata = h};
            h->at = h->step = 65536, h->go = 0;
            h->id = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
            h->opening = SDL_GetTicks() - last;
            if ((failed = !h->id))
                fprintf(stderr, "sound: none (%s)\n", SDL_GetError());
            else
                SDL_PauseAudioDevice(h->id, 0);
        }
    } else if (h && h->id && SDL_GetTicks() - last > 10000)
        SDL_CloseAudioDevice(h->id), h->id = 0;
    atomic_store(&sound_asked, h && h->id);
    pthread_mutex_unlock(&sound_lock);
}
void pp_sound_wanted(uint64_t gap) { /* machine.h: from the machine's thread, as long as it plays */
    atomic_store_explicit(&sound_gap, gap, memory_order_relaxed);
    if (frames && !atomic_exchange(&sound_asked, 1))
        SDL_PushEvent(&(SDL_Event){.type = ended + 3});
}
PtAudioHost *pt_audio_open(PtPcm *pcm, int32_t *status) {
    PtAudioHost *h = calloc(1, sizeof *h);
    if (!h || SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "sound: none (%s)\n", SDL_GetError());
        free(h);
        if (status)
            *status = -ENODEV;
        return NULL;
    }
    h->pcm = pcm;
    pthread_mutex_lock(&sound_lock);
    sound = h;
    pthread_mutex_unlock(&sound_lock);
    if (status)
        *status = 0;
    return h;
}
int32_t pt_audio_close(PtAudioHost *h) {
    if (h) {
        pthread_mutex_lock(&sound_lock);
        sound = NULL;
        pthread_mutex_unlock(&sound_lock);
        if (h->id)
            SDL_CloseAudioDevice(h->id);
        fprintf(stderr, "sound: %.1f s played (%s, opened in %u ms); ran dry %llu times, %.0f ms missing; %llu frames lost; the Mac's own: %.1f ms at most without service\n",
                (double)atomic_load(&h->pcm->frames) / PT_PCM_RATE, SDL_GetCurrentAudioDriver(), h->opening, (unsigned long long)atomic_load(&h->pcm->underruns),
                (double)atomic_load(&h->pcm->missing_frames) * 1000 / PT_PCM_RATE, (unsigned long long)atomic_load(&h->pcm->dropped), (double)atomic_load(&sound_gap) / 1e6);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        free(h);
    }
    return 0;
}
