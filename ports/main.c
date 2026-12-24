/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the program's start. Reads the settings, a text file of "name value" lines with ShapeShiftShaver's
 * names, and starts upstream's engine (firmware.c, whose main() the build renames) with the options they stand for.
 * Started with options of its own ("--rom ..."), it hands them to the engine as they are: tests, and a restart. */
#include "block.h"
#include "nfs.h"
#include "version.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int pt_engine_main(int argc, char **argv);

static const char FIRST[] =
        "# Ptolemy-Ports settings, one \"name value\" a line (the names of ShapeShiftShaver).\n"
        "# disk: a disk made by Ptolemy (the .sparsebundle folder) or a raw disk image; work on a copy.\n"
        "# cdrom: a CD or DVD image, .iso or .cdr; bootcd true starts from it.\n"
        "# cpu: 750 (G3), 7400, 7447a or 7455 (G4). screen: win/width/height.\n"
        "# modkeys: Ctrl, Alt and Windows (Command) keys give c Control, o Option, m Command: com, cmo...\n"
        "disk\n"
        "cdrom\n"
        "bootcd false\n"
        "ramsize 1610612736\n"
        "cpu 7447a\n"
        "jit true\n"
        "screen win/1024/768\n"
        "modkeys\n"
        "ether slirp\n"
        "nosound false\n";

static char folder[PATH_MAX], settings[PATH_MAX + 16];

/* Our own folder and file: never Ptolemy's nor ShapeShiftShaver's. Windows: beside the program, as ShapeShiftShaver. */
static void find_settings(const char *base) {
#ifdef _WIN32
    snprintf(folder, sizeof folder, "%s", base);
    snprintf(settings, sizeof settings, "%sPtolemy-Ports_prefs", base);
#else
    (void)base;
    const char *home = getenv("HOME");
#ifdef __APPLE__
    snprintf(folder, sizeof folder, "%s/Library/Application Support/Ptolemy-Ports/", home ? home : ".");
#else
    snprintf(folder, sizeof folder, "%s/.config", home ? home : ".");
    mkdir(folder, 0700);
    snprintf(folder, sizeof folder, "%s/.config/Ptolemy-Ports/", home ? home : ".");
#endif
    mkdir(folder, 0700);
    chmod(folder, 0700); /* the Tools' channel is in it: the engine refuses a folder that others can open */
    snprintf(settings, sizeof settings, "%sprefs", folder);
#endif
}
/* The value of a setting, or what it is without one. The last line of a name wins. */
static const char *setting(const char *name, const char *otherwise) {
    static char value[8][PATH_MAX];
    static unsigned next;
    char line[PATH_MAX], *out = value[next++ % 8];
    size_t n = strlen(name);
    snprintf(out, PATH_MAX, "%s", otherwise);
    FILE *f = fopen(settings, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, name, n) && line[n] == ' ' && line[n + 1])
            snprintf(out, PATH_MAX, "%s", line + n + 1);
    }
    if (f)
        fclose(f);
    return out;
}
static int yes(const char *name) { return !strcmp(setting(name, "false"), "true"); }
/* Writes one setting; the other lines, the user's own notes included, stay as they are. */
static void set(const char *name, const char *value) {
    char line[PATH_MAX], *old = NULL;
    size_t bytes = 0, n = strlen(name);
    FILE *f = fopen(settings, "r");
    while (f && fgets(line, sizeof line, f)) {
        size_t k = strlen(line);
        if (!strncmp(line, name, n) && strchr(" \r\n", line[n]))
            continue;
        char *more = realloc(old, bytes + k + 1);
        if (!more)
            break;
        memcpy((old = more) + bytes, line, k + 1);
        bytes += k;
    }
    if (f)
        fclose(f);
    if ((f = fopen(settings, "w"))) {
        fprintf(f, "%s%s %s\n", old ? old : "", name, value);
        fclose(f);
    }
    free(old);
}
static void say(const char *text) {
    fprintf(stderr, "%s\n", text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Ptolemy-Ports", text, NULL);
}
/* The path of a disk in the settings; without it, and said so, when it is not there (another drive unplugged). */
static char *present(const char *name) {
    char text[PATH_MAX + 64], *path = strdup(setting(name, ""));
    struct stat st;
    if (path && *path && stat(path, &st)) {
        snprintf(text, sizeof text, "Not found, starting without it:\n%s", path);
        say(text);
        *path = 0;
    }
    return path;
}
static int again; /* a first disk was dropped on the window: start with it */
/* PT_MEDIA_DISK, PT_MEDIA_OPTICAL (which is 0), or PT_MEDIA_ATTACH after telling the user why not. */
static int kind_of(const char *path) {
    struct stat st;
    int kind = !stat(path, &st) && S_ISDIR(st.st_mode) ? PT_MEDIA_DISK : pt_block_media(path);
    if (kind == PT_MEDIA_DISK || kind == PT_MEDIA_OPTICAL)
        return kind;
    say("This is not a disk that this version reads. It reads a .sparsebundle folder made by Ptolemy, a raw disk "
        "image, and a CD or DVD image (.iso, .cdr). Compressed images (.dmg) must be converted first.");
    return PT_MEDIA_ATTACH;
}
/* A disk or a CD image dropped on the window. A machine without any starts again with it; a running one gets the CD in
 * its drive at once, and a disk at the next start. */
int pp_dropped(const char *path, int (*insert)(const char *, int)) {
    int kind = kind_of(path), empty = !*setting("disk", "") && !*setting("cdrom", "");
    if (kind == PT_MEDIA_ATTACH)
        return 0;
    if (kind == PT_MEDIA_OPTICAL && !empty) {
        int e = insert(path, 0);
        if (e) {
            char text[160];
            snprintf(text, sizeof text, "The CD was not put in the drive: %s.",
                     e == EPERM ? "the Mac is using the one that is there, eject it first" : strerror(e));
            say(text);
        }
    } else
        set(kind == PT_MEDIA_DISK ? "disk" : "cdrom", path);
    if (kind == PT_MEDIA_DISK && !empty)
        say("This disk will be used at the next start.");
    return again = empty;
}

int main(int argc, char **argv) {
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN); /* a network connection closed by the other side is an error code, not the end */
#endif
    SDL_SetMainReady();
    char *base = SDL_GetBasePath();
    if (!base)
        return 1;
    find_settings(base);
    if (argc > 1 && argv[1][0] == '-')
        return pt_engine_main(argc, argv);
    struct stat st;
    if (stat(settings, &st)) {
        FILE *f = fopen(settings, "w");
        if (f) {
            fputs(FIRST, f);
            fclose(f);
        }
    }
    int kind = argc > 1 ? kind_of(argv[1]) : PT_MEDIA_ATTACH; /* a disk dropped on the program's icon */
    if (kind != PT_MEDIA_ATTACH)
        set(kind == PT_MEDIA_DISK ? "disk" : "cdrom", argv[1]);
    static char rom[PATH_MAX], nvram[PATH_MAX + 16], tools[PATH_MAX + 32], log[PATH_MAX + 16], ram[16], mode[32];
    snprintf(log, sizeof log, "%slog.txt", folder);
    if (!isatty(2) && !freopen(log, "w", stderr))
        return 1;
    setvbuf(stderr, NULL, _IOLBF, 4096);
    snprintf(rom, sizeof rom, "%sopenbios-ppc", base);
    snprintf(nvram, sizeof nvram, "%snvram.bin", folder);
    snprintf(tools, sizeof tools, "%stools.%d", folder, (int)getpid());
    unsigned long long bytes = strtoull(setting("ramsize", "1610612736"), NULL, 10);
    unsigned mb = (unsigned)(bytes <= 8192 ? bytes : bytes >> 20); /* bytes, as ShapeShiftShaver; a small number: MB */
    mb = mb < 512 ? 512 : mb > 2048 ? 2048 : mb & ~63u;
    snprintf(ram, sizeof ram, "%u", mb);
    unsigned w = 1024, h = 768;
    sscanf(setting("screen", "win/1024/768"), "%*[^/]/%u/%u", &w, &h);
    snprintf(mode, sizeof mode, "%ux%u", w, h);
    setenv("PT_EDID_MODE", mode, 0);
    setenv("PP_MODKEYS", setting("modkeys", ""), 0); /* host_sdl.c */

    const char *shared = setting("extfs", "");
    int e = *shared ? pp_nfs_open(shared) : 0;
    if (e)
        fprintf(stderr, "Unix folder: %s: %s\n", shared, strerror(e));
    char *disk = present("disk"), *cd = present("cdrom"), *cpu = strdup(setting("cpu", "7447a"));
    static char *a[40];
    int n = 0;
    a[n++] = argv[0];
#define ADD(x) a[n++] = (char *)(x)
    ADD("--rom"), ADD(rom), ADD("--radeon-fast"), ADD("--window"), ADD("--seconds"), ADD("0");
    ADD("--cpu"), ADD(cpu), ADD("--ram-mb"), ADD(ram), ADD("--nvram"), ADD(nvram);
#ifndef _WIN32 /* Ptolemy Tools' channel: upstream wants a path from the root, "/..."; Windows to do */
    if (strlen(tools) < 100) /* a socket's name is short: 104 bytes at most on macOS */
        ADD("--agent-socket"), ADD(tools);
#endif
    ADD("--of"), ADD("auto-boot?=true");
    if (!strcmp(setting("jit", "true"), "false"))
        ADD("--interpreter"); /* one instruction after the other: slow, to compare when something goes wrong */
    if (!disk || !cd || !cpu)
        return 1;
    if (*disk)
        ADD("--disk"), ADD(disk);
    else if (!*cd)
        setenv("PT_GUEST_SYSTEM", "PtolemyBIOS", 0); /* the page that says what to do (machine.c), not a bare prompt */
    if (*cd) {
        ADD("--cd"), ADD(cd);
        if (yes("bootcd") || !*disk)
            ADD("--boot-cd");
    }
    if (strcmp(setting("ether", "slirp"), "none"))
        ADD("--network-user");
    if (!yes("nosound"))
        ADD("--audio");
    fprintf(stderr, "Ptolemy-Ports " PP_VERSION "; settings: %s\n", settings);
    int code = pt_engine_main(n, a);
    static char self[PATH_MAX];
    uint32_t size = sizeof self;
    if (again && !_NSGetExecutablePath(self, &size))
        execv(self, (char *[]){self, NULL});
    return code;
}
