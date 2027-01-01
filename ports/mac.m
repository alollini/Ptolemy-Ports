/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: what macOS alone needs. The menu, the edges of the full screen and the reasons are ShapeShiftShaver's
 * (utils_macosx.mm, r78 and r79). Main thread. */
#import <Cocoa/Cocoa.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <dlfcn.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#include <unistd.h>

static NSWindow *window_of(SDL_Window *w) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    return w && SDL_GetWindowWMInfo(w, &info) ? info.info.cocoa.window : nil;
}

/* This Intel program on an Apple silicon Mac. Rosetta runs AVX and FMA3 since macOS 15 but says so only to a program that
 * is started with this in its environment; without them each multiply-add went to the interpreter, 180 times slower. */
int pp_rosetta(void) {
    int yes = 0;
    size_t n = sizeof yes;
    return !sysctlbyname("sysctl.proc_translated", &yes, &n, NULL, 0) && yes;
}
void pp_mac_start(char **argv) {
    char self[PATH_MAX];
    uint32_t n = sizeof self;
    if (pp_rosetta() && !getenv("ROSETTA_ADVERTISE_AVX") && !_NSGetExecutablePath(self, &n)) {
        setenv("ROSETTA_ADVERTISE_AVX", "1", 1);
        execv(self, argv);
    }
}

/* SDL's menus. "Settings..." opens ours: SDL leaves it grey. No shortcuts: Command-Q, H, W, M and the comma are Tiger's. */
static void (*settings_asked)(void);
@interface PPSettings : NSObject
- (void)openSettings:(id)sender;
@end
@implementation PPSettings
- (void)openSettings:(id)sender {
    (void)sender;
    settings_asked();
}
@end
void pp_mac_menu(void (*asked)(void)) {
    NSArray *menus = [[NSApp mainMenu] itemArray];
    settings_asked = asked;
    for (NSMenuItem *menu in menus)
        for (NSMenuItem *item in [[menu submenu] itemArray]) {
            [item setKeyEquivalent:@""];
            [item setKeyEquivalentModifierMask:0];
            if (menu == [menus objectAtIndex:0] &&
                ([[item title] hasPrefix:@"Preferences"] || [[item title] hasPrefix:@"Settings"])) {
                [item setTitle:@"Settings\u2026"];
                [item setTarget:[[PPSettings alloc] init]]; /* for as long as the program runs */
                [item setAction:@selector(openSettings:)];
            }
        }
}

/* A window resized by hand keeps the shape of the guest's screen. 0, 0: any shape, before full screen. */
void pp_keep_shape(SDL_Window *window, int w, int h) {
    NSWindow *n = window_of(window);
    if (!w)
        [n setContentResizeIncrements:NSMakeSize(1, 1)]; /* it takes the place of the shape */
    else if (!([n styleMask] & NSWindowStyleMaskFullScreen))
        [n setContentAspectRatio:NSMakeSize(w, h)];
}

/* Full screen: with the pointer pushed against the top, Mac OS's menus did not open. macOS counts parts of a point, the very
 * edge is where a window is resized, and SDL (2.24 and later) leaves its full screen window "resizable": macOS keeps the
 * presses there for itself. So it is not, once macOS has finished moving it, and is again before full screen is left.
 * setStyleMask upsets the chain in which SDL hears the mouse: put back, as SDL does. */
void pp_mac_edges(SDL_Window *window, int resizable) {
    NSWindow *w = window_of(window);
    if (!([w styleMask] & NSWindowStyleMaskFullScreen) || !([w styleMask] & NSWindowStyleMaskResizable) == !resizable)
        return;
    NSView *v = [w contentView];
    NSResponder *first = [w firstResponder], *next = [v nextResponder];
    BOOL sdl = (id)next == (id)[w delegate];
    if (sdl)
        [v setNextResponder:nil];
    [w setStyleMask:[w styleMask] ^ NSWindowStyleMaskResizable];
    if (sdl && [v nextResponder] != next)
        [v setNextResponder:next];
    if ([w firstResponder] != first)
        [w makeFirstResponder:first];
}

/* macOS's own shortcuts (Command-Tab, Command-Space...) rest while the Mac's window is in front, as for a screen-sharing program:
 * ShapeShiftShaver's keyboard_care (r94). SDL's own build leaves the call out: found by name, nothing if it is gone. */
void pp_mac_shortcuts(int rest) {
    static int resting;
    static int (*get)(void), (*set)(int, int);
    if (!rest == !resting)
        return;
    resting = rest;
    get = (int (*)(void))dlsym(RTLD_DEFAULT, "_CGSDefaultConnection");
    set = (int (*)(int, int))dlsym(RTLD_DEFAULT, "CGSSetGlobalHotKeyOperatingMode");
    if (get && set)
        set(get(), rest ? 1 : 0);
}
