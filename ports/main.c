/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the program's start. Reads the settings, a text file of "name value" lines with ShapeShiftShaver's
 * names, and starts upstream's engine (firmware.c, whose main() the build renames) with the options they stand for.
 * Started with options of its own ("--rom ..."), it hands them to the engine as they are: tests, and a restart. */
#include "cores.h"
#include "disks.h"
#include "block.h"
#include "history.h"
#include "machine.h"
#include "nfs.h"
#include "nvram.h"
#include "settings.h"
#include "threads.h"
#include "tools.h"
#include "usbdisk.h"
#include "version.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef __x86_64__
#include <cpuid.h>
extern int pt_jit_count; /* exec_backend.h */
#endif
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int pt_engine_main(int argc, char **argv);
#ifdef PP_M4 /* the program for Apple silicon: m4/build.sh */
#include "m4.h"
#define M4_NAME " Apple silicon"
/* Ptolemy's own engine, as its program starts it */
static void m4_engine(void) {
    static const char *const like[][2] = {{"PT_POINTER_V2", "1"}, {"PT_R1_UX", "1"}, {"PT_PRODUCT_UI", "1"}, {"PT_FIT", "1"},
                                          {"PT_CAMERA", "0"}, {"PT_ANTIKYTHERA", "1"}, {"PT_UPDATE_OFFER", "0"},
                                          {"PT_MACHINE_NAME", "Ptolemy-Ports"}};
    char cache[PATH_MAX + 32];
    for (unsigned i = 0; i < sizeof like / sizeof *like; i++)
        setenv(like[i][0], like[i][1], 0);
    snprintf(cache, sizeof cache, "%soptics-programs.bin", pp_settings_folder());
    setenv("OPTICS_PROGRAM_CACHE", cache, 1); /* not beside Ptolemy's */
}
#else
#define M4_NAME ""
#endif

static const char FIRST[] =
        "# Ptolemy-Ports settings, one \"name value\" a line (the names of ShapeShiftShaver).\n"
        "# disk: a disk made by Ptolemy (the .sparsebundle folder) or a raw disk image; work on a copy.\n"
        "# disk2 to disk8: more disks on the Mac's desktop, .dsk of ShapeShiftShaver and of Basilisk II too; \"*\" before the path: only read.\n"
        "# cdrom: a CD or DVD image, .iso or .cdr; bootcd true starts from it.\n"
        "# cpu: 750 (G3), 7400, 7447a or 7455 (G4).\n"
        "# screen: win/0/0 the room that a window has here, dga/0/0 full screen, or a size: win/1024/768.\n"
        "# modkeys: Ctrl, Alt and Windows (Command) keys give c Control, o Option, m Command: com, cmo...\n"
        "# settingsatstart true: the settings window at each start; Ctrl and the comma show it during a session.\n"
        "# extfs, extfs2, extfs3... extfs8: folders of this computer that Mac OS X shows on its desktop, under their own names.\n"
        "# extfsall, extfs2all... true: a folder for work, with all that Mac OS keeps beside its files (types, labels, resource\n"
        "# forks); otherwise only what would be lost goes in it, the rest in \"beside\" next to this file: for Dropbox.\n"
        "# usbdisk: the name (or the UUID) of a USB disk that the Mac uses itself, HFS+, plugged in now or later; \"*\" first: only read.\n"
        "# history: earlier states of the disk are kept beside it, one at each start and one an hour, in so many GB at most; 0: none.\n"
        "disk\n"
        "cdrom\n"
        "usbdisk\n"
        "history 10\n"
        "bootcd false\n"
        "ramsize 1610612736\n"
        "cpu 7447a\n"
        "jit true\n"
        "screen win/0/0\n"
        "modkeys\n"
        "extfs\n"
        "ether slirp\n"
        "nosound false\n";

static char folder[PATH_MAX], settings[PATH_MAX + 16], own_place[PATH_MAX];

/* A file "prefs" beside the program (on macOS, beside the application) serves alone, and its paths are read from its folder: a
 * folder that can be copied to another computer, as /EMULATION/Ptolemy-Ports is (ORCHESTRE 008). What the program keeps for
 * itself (nvram, log, the Tools' channel) stays in our own folder. */
static void look_near(const char *base) {
    char there[PATH_MAX], own[PATH_MAX + 16];
#ifdef __APPLE__
    snprintf(there, sizeof there, "%s../../..", base); /* Contents/Resources/ */
#else
    snprintf(there, sizeof there, "%s.", base);
#endif
#ifdef _WIN32
    snprintf(own_place, sizeof own_place, "%s", base);
#else
    if (!realpath(there, own_place) || strlen(own_place) + 2 > sizeof own_place)
        own_place[0] = 0;
    else if (own_place[1])
        strcat(own_place, "/");
#endif
    snprintf(own, sizeof own, "%sprefs", own_place);
    if (own_place[0] && !access(own, F_OK))
        snprintf(settings, sizeof settings, "%s", own);
    else
        own_place[0] = 0;
}
static int is_path(const char *name) { return !strncmp(name, "disk", 4) || !strcmp(name, "cdrom") || (!strncmp(name, "extfs", 5) && !strstr(name, "all")); }
/* Our own folder and file: never Ptolemy's nor ShapeShiftShaver's. Windows: beside the program, as ShapeShiftShaver. */
static void find_settings(const char *base) {
#ifdef _WIN32
    snprintf(folder, sizeof folder, "%s", base);
    snprintf(settings, sizeof settings, "%sPtolemy-Ports_prefs", base);
#else
    (void)base;
    const char *home = getenv("HOME");
#ifdef __APPLE__
    snprintf(folder, sizeof folder, "%s/Library/Application Support/Ptolemy-Ports" M4_NAME "/", home ? home : ".");
#ifdef PP_M4 /* the first trial's name, of 26 Dec */
    snprintf(settings, sizeof settings, "%s/Library/Application Support/Ptolemy-Ports M4", home ? home : ".");
    if (access(folder, F_OK))
        rename(settings, folder);
#endif
#else
    snprintf(folder, sizeof folder, "%s/.config", home ? home : ".");
    mkdir(folder, 0700);
    snprintf(folder, sizeof folder, "%s/.config/Ptolemy-Ports/", home ? home : ".");
#endif
    mkdir(folder, 0700);
    chmod(folder, 0700); /* the Tools' channel is in it: the engine refuses a folder that others can open */
    snprintf(settings, sizeof settings, "%sprefs", folder);
#endif
    look_near(base);
}
#ifndef _WIN32
static void clean(void) { /* the Tools' channels left by programs that were killed */
    DIR *d = opendir(folder);
    char path[PATH_MAX + 300];
    int pid;
    for (struct dirent *e; d && (e = readdir(d));)
        if (sscanf(e->d_name, "tools.%d", &pid) == 1 && kill(pid, 0) && errno == ESRCH) {
            snprintf(path, sizeof path, "%s%s", folder, e->d_name);
            unlink(path);
        }
    if (d)
        closedir(d);
}
#endif
/* The value of a setting, or what it is without one. The last line of a name wins. */
const char *pp_setting(const char *name, const char *otherwise) {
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
    const char *path = out + (*out == '*'); /* "*": only read */
    if (own_place[0] && strcmp(out, otherwise) && *path && *path != '/' && !strchr(path, ':') && is_path(name)) {
        const size_t k = strlen(own_place), r = path - out;
        if (r + k + strlen(path) < PATH_MAX)
            memmove(out + r + k, path, strlen(path) + 1), memcpy(out + r, own_place, k);
    }
    if (f)
        fclose(f);
    return out;
}
const char *pp_settings_file(void) { return settings; }
const char *pp_settings_folder(void) { return folder; }
static int yes(const char *name) { return !strcmp(pp_setting(name, "false"), "true"); }
/* Writes one setting; the other lines, the user's own notes included, stay as they are. */
void pp_set(const char *name, const char *value) {
    char line[PATH_MAX], *old = NULL;
    size_t bytes = 0, n = strlen(name), only_read = *value == '*';
    const int inside = own_place[0] && is_path(name) && !strncmp(value + only_read, own_place, strlen(own_place));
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
        fprintf(f, "%s%s %s%s\n", old ? old : "", name, inside && only_read ? "*" : "", inside ? value + only_read + strlen(own_place) : value);
        fclose(f);
    }
    free(old);
}
#ifdef __APPLE__
void pp_mac_start(char **argv); /* mac.m */
int pp_rosetta(void);
#else
#define pp_rosetta() 0
#endif
/* What decides the speed, in the log: the processor, what it has (FMA3: fma.h), what a look at the clock costs. */
static void log_host(void) {
#if PP_ONE_G4
    fprintf(stderr, "computer: %d threads, memory in pages of %ld KB\n", SDL_GetCPUCount(), sysconf(_SC_PAGESIZE) / 1024);
#elif defined __x86_64__
    uint32_t name[13] = {0};
    struct timespec t;
    for (uint32_t i = 0; i < 3; i++)
        __get_cpuid(0x80000002 + i, &name[4 * i], &name[4 * i + 1], &name[4 * i + 2], &name[4 * i + 3]);
    Uint64 began = SDL_GetPerformanceCounter();
    for (int i = 0; i < 10000; i++)
        clock_gettime(CLOCK_MONOTONIC, &t);
    fprintf(stderr, "computer: %s%s, %d threads; AVX %s, FMA3 %s; clock %d ns\n", (char *)name,
            pp_rosetta() ? " (Rosetta)" : "", SDL_GetCPUCount(),
            __builtin_cpu_supports("avx") ? "yes" : "no", __builtin_cpu_supports("fma") ? "yes" : "no",
            (int)((SDL_GetPerformanceCounter() - began) * 100000 / SDL_GetPerformanceFrequency()));
#endif
}
static int can_translate(void) {
#ifdef __x86_64__
    if (!__builtin_cpu_supports("sse4.1"))
        return fprintf(stderr, "translator: it needs SSE4.1, Intel since 2008, AMD since 2011: without it, very slow\n"), 0;
#endif
    return 1;
}
static void say(const char *text) {
    fprintf(stderr, "%s\n", text);
#ifdef PP_M4
    pp_m4_say(text);
    return;
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Ptolemy-Ports", text, NULL);
}
static int disk_is_full(int tries) { /* usbdisk.h: the thread that writes the guest's disk */
    if (tries < 0) {
        pp_pause(0);
        pp_tell(NULL, 0);
        return 1;
    }
    if (!tries) {
        pp_pause(1);
        pp_tell("This computer's disk is full: the Mac waits...", 0);
        pp_tell("There is no room left on this computer's disk for what the Mac writes on its own. The Mac waits, nothing is lost: "
                "it goes on by itself as soon as there is room.", 1);
        fprintf(stderr, "disk: no room left, the machine waits\n");
    }
    SDL_Delay(1000);
    return !pp_stopping();
}
/* The memory that a Mac keeps without power (startup disk, sound level). The engine refuses to start with a damaged one, as a
 * guest that crashes can leave it: then a new one, as with the keys Cmd, Option, P and R; the other is kept beside it. */
static void look_at_nvram(const char *file) {
    static PtNvram n;
    char aside[PATH_MAX + 32];
    unsigned changes;
    FILE *f = fopen(file, "rb");
    if (!f)
        return;
    size_t size = fread(n.data, 1, sizeof n.data, f);
    fclose(f);
    if (size == sizeof n.data && !pt_nvram_prepare(&n, 1, &changes))
        return;
    snprintf(aside, sizeof aside, "%s.damaged", file);
    fprintf(stderr, "nvram: damaged, as after a crash; a new one\n");
    rename(file, aside);
}
/* The path of a disk or a CD in the settings; without it, and said so, when it is not there (another drive unplugged), or is not one:
 * Mac OS X would offer to erase it. */
static char *present(const char *name) {
    char text[PATH_MAX + 500], *path = strdup(pp_setting(name, ""));
    const char *why = "";
    int kind = path && *path == '*' ? (why = "locked, in the settings: Mac OS X does not start from a disk that it may only read.", PP_IS_OTHER) :
               path && *path ? pp_kind(path, &why) : PP_IS_DISK;
    if (kind == PP_IS_MISSING || kind == PP_IS_OTHER || kind == PP_IS_FOLDER) {
        snprintf(text, sizeof text, kind == PP_IS_MISSING ? "Not found, starting without it:\n%s" : "Not a disk, starting without it:\n%s\n\nThis is %s", path, why);
        say(text);
        *path = 0;
    }
    return path;
}
static int bare, again; /* nothing to start from; a first disk was dropped on the window: start with it */
static unsigned ram_mb(void) {
    unsigned long long bytes = strtoull(pp_setting("ramsize", "1610612736"), NULL, 10);
    unsigned mb = (unsigned)(bytes <= 8192 ? bytes : bytes >> 20); /* bytes, as ShapeShiftShaver; a small number: MB */
    return mb < 512 ? 512 : mb > 2048 ? 2048 : mb & ~63u;
}
/* The shared folders, seen by the guest at once and at the next starts. As many as nfs.c has volumes; the names: extfs, extfs2... */
static const char *shared(int i, const char *end) {
    static char name[4][16];
    static unsigned next;
    char *b = name[next++ % 4];
    snprintf(b, sizeof name[0], i ? "extfs%d%s" : "extfs%.0d%s", i ? i + 1 : 0, end);
    return b;
}
/* This program, this computer, these settings: the first line of log.txt, and Ptolemy-Ports.txt in the shared folders. */
/* The cores of this computer, not their threads (a MacBook Air of 2015: 2 cores, 4 threads). 0: not known. PP_PHYSICAL for the lab. */
static int cores(void) {
    const char *lab = getenv("PP_PHYSICAL");
    int n = lab ? atoi(lab) : 0;
#if defined(__linux__)
    for (int cpu = 0, first; !lab && cpu < 1024; cpu++) { /* the first thread of each core names itself first */
        char path[96];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", cpu);
        FILE *f = fopen(path, "r");
        if (!f)
            break;
        n += fscanf(f, "%d", &first) == 1 && first == cpu;
        fclose(f);
    }
#elif defined(__APPLE__)
    size_t size = sizeof n;
    if (!lab && sysctlbyname("hw.physicalcpu", &n, &size, NULL, 0))
        n = 0;
#elif defined(_WIN32)
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION info[256];
    DWORD bytes = sizeof info;
    if (!lab && GetLogicalProcessorInformation(info, &bytes))
        for (DWORD i = 0; i < bytes / sizeof *info; i++)
            n += info[i].Relationship == RelationProcessorCore;
#endif
    return n;
}
/* As many G4s as the settings say, if this computer can carry them: the settings may come from a larger one (a clone, a key). Each G4 has a
 * processor of its own and as many are left for the rest; with two cores or one, one G4 (Alex, 30 Dec): two G4s on two cores left nothing to
 * the card, the sound and the system. */
static int g4s_here(int *asked, const char **why) {
    static char said[64];
    int threads = SDL_GetCPUCount(), most = threads / 2, own = cores();
    *asked = PP_ONE_G4 ? 1 : atoi(pp_setting("cpus", "1"));
    int n = *asked > most && most ? most : *asked;
    if (own > 0 && own <= 2)
        n = 1, snprintf(said, sizeof said, "%d core%s", own, own > 1 ? "s" : "");
    else
        snprintf(said, sizeof said, "%d threads", threads);
    *why = said;
    return n < 1 ? 1 : n;
}
/* --fits, for a session that chooses its emulator before it starts one (Fusion-2005; Alex, 30 Dec): 2 GB of this computer's memory stay for its
 * system, the rest must hold the Mac's. One line, and the answer in the exit code: 0 yes, 3 no. */
static int fits(void) {
    const char *why;
    int asked, g4s = g4s_here(&asked, &why), here = SDL_GetSystemRAM(), mac = (int)ram_mb(), ok = here >= 2048 + mac;
    printf("fits: %s: %d MB here, 2048 for the system, %d for the Mac; %d G4 (%s)\n", ok ? "yes" : "no", here, mac, g4s, why);
    return ok ? 0 : 3;
}
static void describe(void) {
    char how[64];
    snprintf(how, sizeof how, "%s ; %s ; %u MB", strcmp(pp_setting("jit", "true"), "false") ? "JIT" : "interpreter", pp_setting("cpu", "7447a"), ram_mb());
    pp_computer(pp_nfs_about, how);
}
static void share(void) {
    static char now[PP_NFS_VOLUMES][PATH_MAX + 8];
    char beside[PATH_MAX + 8], want[PATH_MAX + 8];
    snprintf(beside, sizeof beside, "%sbeside/", folder);
    if (*pp_setting(shared(0, ""), "")) { /* on Windows it is beside the program: someone asked what it was (issue 10) */
        char what[PATH_MAX + 40];
        struct stat st;
        mkdir(beside, 0700);
#ifdef _WIN32 /* not for the user's hands (issue 10); elsewhere the settings' folder is hidden already */
        pp_hide(beside);
#endif
        snprintf(what, sizeof what, "%sWHAT IS THIS.txt", beside);
        FILE *f = stat(what, &st) ? fopen(what, "w") : NULL;
        if (f)
            fputs("What Mac OS X keeps about the files of your shared folders (types, labels,\nicons, places of the windows), when it must not go in the folders themselves.\n"
                  "Your files are not here. Without this folder, only those details are lost.\n", f), fclose(f);
    }
    describe();
    for (int i = 0; i < PP_NFS_VOLUMES; i++) {
        const char *path = pp_setting(shared(i, ""), "");
        int all = yes(shared(i, "all"));
        snprintf(want, sizeof want, "%s%s", *path ? all ? "all " : "clean " : "", path);
        if (!strcmp(want, now[i]))
            continue;
        strcpy(now[i], want);
        int e = pp_nfs_open(i, *path ? path : NULL, all, beside);
        if (e)
            fprintf(stderr, "folder %s: %s\n", path, strerror(e)), pp_nfs_open(i, NULL, 0, beside);
        else if (*path)
            pp_alone_start(i, path, folder);
        pp_tools_mount();
    }
}
/* What it is (kind.c), after telling the user, unless quiet, why it is neither a disk nor a CD. */
static int kind_of(const char *path, int quiet) {
    char text[PATH_MAX + 500];
    const char *why;
    int kind = pp_kind(path, &why);
    if (kind != PP_IS_DISK && kind != PP_IS_CD && !quiet) {
        snprintf(text, sizeof text, "%s\n\n%s%s", path, kind < PP_IS_OTHER ? "It cannot be opened: " : "This is ", why);
        say(text);
    }
    return kind;
}
/* A disk is given, on the program's icon or on the running Mac's window. The Mac has none to start from: this one. Else it is one more
 * in the list, after a word: which it starts from is never changed without it. 0: Cancel, or nothing was changed. */
static int give_disk(const char *path, int runs) {
    char now[PATH_MAX], text[2 * PATH_MAX + 300];
    int answer = 0;
    snprintf(now, sizeof now, "%s", pp_setting("disk", ""));
    if (!*now || pp_kind(now, NULL) == PP_IS_OTHER)
        return pp_set("disk", path), 1;
    if (!strcmp(now, path))
        return runs ? say("The Mac starts from this disk already."), 0 : 1;
    if (runs && pp_disks_has(path))
        return pp_disks_use(), say("The Mac has this disk already, in its list. If it was ejected, it comes back on the desktop now."), 0;
    snprintf(text, sizeof text, "One more disk for the Mac, on its desktop%s:\n%s\n\nOne emulator at a time may have it. The Mac starts from:\n%s",
             runs ? " now and at each start" : "", path, now);
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}, {0, 2, runs ? "Only read" : "Start from it"},
                                                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, runs ? "Read and write" : "Add"}};
    const SDL_MessageBoxData box = {0, NULL, "Ptolemy-Ports", text, 3, buttons, NULL};
    if (SDL_ShowMessageBox(&box, &answer) || answer < 1)
        return 0;
    if (!runs && answer == 2)
        return pp_disks_first(path), 1;
    if (!pp_disks_add(path, runs && answer == 2))
        return say("Eight disks are in the list already: the settings, Ctrl and the comma, have it."), 0;
    if (runs)
        pp_disks_use();
    return 1;
}
static void put_cd(const char *path, int (*insert)(const char *, int)) {
    int e = insert(path, 0);
    if (e) {
        char text[160];
        snprintf(text, sizeof text, "The CD was not put in the drive: %s.",
                 e == EPERM ? "the Mac is using the one that is there, eject it first" : strerror(e));
        say(text);
    }
}
/* The settings window during a session: the folders, the CD and the keys change at once, the rest at the next start. */
void pp_session_settings(int (*insert)(const char *, int)) {
    char *cd = strdup(pp_setting("cdrom", ""));
    if (cd && pp_settings_window(NULL, 1)) {
        const char *c = pp_setting("cdrom", "");
        share();
        pp_disks_use();
        if (*c && strcmp(c, cd))
            put_cd(c, insert);
        setenv("PP_MODKEYS", pp_setting("modkeys", ""), 1); /* host_sdl.c */
        pp_usb_use(pp_setting("usbdisk", ""));
    }
    free(cd);
}
/* Dropped on the window. A disk or a CD image: a machine that had none to start from starts again with it; a running one gets the CD in
 * its drive, and the disk on its desktop, at once. A folder becomes a volume. Another file: a copy goes to the guest's
 * desktop. */
int pp_dropped(const char *path, int (*insert)(const char *, int)) {
    int empty = bare, kind = kind_of(path, !empty);
    if (kind == PP_IS_FOLDER && !empty) {
        char text[PATH_MAX + 500];
        int answer = 0, i = 0;
        while (i < PP_NFS_VOLUMES && *pp_setting(shared(i, ""), "") && strcmp(pp_setting(shared(i, ""), ""), path))
            i++;
        if (i == PP_NFS_VOLUMES)
            return say("Eight folders are shared already: the settings, Ctrl and the comma, have the list."), 0;
        snprintf(text, sizeof text, "Mac OS X shows this folder on its desktop, now and at each start:\n%s\n\n"
                 "For work: all that Mac OS keeps beside its files (types, labels, resource forks) is written in it.\n"
                 "For Dropbox: only what would be lost without it.", path);
        const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}, {0, 2, "For work"},
                                                    {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "For Dropbox"}};
        const SDL_MessageBoxData box = {0, NULL, "Ptolemy-Ports", text, 3, buttons, NULL};
        if (!SDL_ShowMessageBox(&box, &answer) && answer > 0) {
            pp_set(shared(i, ""), path), pp_set(shared(i, "all"), answer == 2 ? "true" : "false");
            share();
        }
        return 0;
    }
    if (kind != PP_IS_DISK && kind != PP_IS_CD) {
        if (!empty && !pp_tools_send(path))
            say("In this version, files go to Mac OS X through a folder: drop the folder that holds this file.");
        return 0;
    }
    if (kind == PP_IS_CD && !empty)
        put_cd(path, insert);
    else if (kind == PP_IS_CD)
        pp_set("cdrom", path);
    else if (!give_disk(path, !empty))
        return 0;
    return again = empty;
}

/* A copy of log.txt goes to the folder "debug" of a shared folder, where there is one, beside the journals of the Mac's own programs:
 * PPlogp6-pro13tde12260837.txt: version, computer, month, day, hour and minute of the start; 31 characters at most, for Mac OS 9.
 * At each start, what is known then; whole when the session ends (over), or at the next start if it could not. */
static void log_to_debug(const char *log, int over) {
    static const char done[] = "log: copied to ";
    char version[8], machine[12], when[9], to[PATH_MAX + 64];
    struct stat st;
    fflush(stderr);
    FILE *f = fopen(log, "rb"), *out = NULL;
    char *text = f && !fstat(fileno(f), &st) ? calloc(1, (size_t)st.st_size + 1) : NULL;
    size_t n = text ? fread(text, 1, (size_t)st.st_size, f) : 0;
    char *h = n ? strstr(text, "Ptolemy-Ports p") : NULL, *m = h ? strstr(h, " ; machine ") : NULL, *t = n ? strstr(text, "\nstarted ") : NULL;
    if (m && !strstr(n > 600 ? text + n - 600 : text, done) && sscanf(h, "Ptolemy-Ports %7s", version) == 1 && sscanf(m, " ; machine %11s", machine) == 1) {
        if (!t || sscanf(t, "\nstarted %8s", when) != 1) /* p5 and before */
            strftime(when, sizeof when, "%m%d%H%M", localtime(&st.st_mtime));
        for (int i = 0; !out && i < PP_NFS_VOLUMES; i++) {
            snprintf(to, sizeof to, "%s/debug/PPlog%s-%s%s.txt", pp_setting(shared(i, ""), "/"), version, machine, when);
            out = fopen(to, "wb"); /* no folder debug: no */
        }
        if (out)
            fwrite(text, 1, n, out), fclose(out);
        if (out && over)
            fprintf(stderr, "%s%s\n", done, to);
    }
    free(text);
    if (f)
        fclose(f);
}

int main(int argc, char **argv) {
#ifdef __APPLE__
    pp_mac_start(argv);
#endif
#ifdef __x86_64__
    pt_jit_count = 0;
#endif
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN); /* a network connection closed by the other side is an error code, not the end */
#endif
    SDL_SetMainReady();
    char *base = SDL_GetBasePath();
    if (!base)
        return 1;
    find_settings(base);
    if (argc > 1 && !strcmp(argv[1], "--fusion")) /* Fusion-2005's session: host_sdl.c; also after a restart of the Mac */
        setenv("PP_FUSION", "1", 1), argc--, argv++;
    if (argc > 1 && !strcmp(argv[1], "--fits"))
        return fits();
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
    int kind = argc > 1 ? kind_of(argv[1], 0) : PP_IS_OTHER; /* a disk dropped on the program's icon */
    if (kind == PP_IS_DISK || kind == PP_IS_CD) {
        if (kind == PP_IS_CD)
            pp_set("cdrom", argv[1]);
        else if (!give_disk(argv[1], 0))
            return PP_EXIT_STOPPED;
    } else if (!getenv("PP_NOGUI") && pp_settings_needed() && !pp_settings_window(NULL, 0))
        return PP_EXIT_STOPPED;
#ifdef PP_M4
    if (!getenv("PP_NOGUI")) { /* SDL has shown the settings: the engine, in Cocoa, gets a program without it */
        static char me[PATH_MAX];
        uint32_t n = sizeof me;
        setenv("PP_NOGUI", "1", 1);
        if (!_NSGetExecutablePath(me, &n))
            execv(me, (char *[]){me, NULL});
    }
    m4_engine();
#endif
    static char rom[PATH_MAX], nvram[PATH_MAX + 16], tools[PATH_MAX + 32], tools_disc[PATH_MAX], log[PATH_MAX + 16], ram[16];
    snprintf(log, sizeof log, "%slog.txt", folder);
    log_to_debug(log, 1); /* that of a session that was killed */
#ifdef _WIN32 /* started from its icon, the program has no standard error, and Windows' C library then calls it a terminal: no log until p7 */
    if (!freopen(log, "w", stderr))
        (void)!freopen("NUL", "w", stderr); /* a folder that cannot be written */
#else
    if (!isatty(2) && !freopen(log, "w", stderr))
        return 1;
#endif
    setvbuf(stderr, NULL, _IOLBF, 4096);
    snprintf(rom, sizeof rom, "%sopenbios-ppc", base);
    snprintf(tools_disc, sizeof tools_disc, "%sPtolemyTools.dmg", base);
    snprintf(nvram, sizeof nvram, "%snvram.bin", folder);
    snprintf(tools, sizeof tools, "%stools.%d", folder, (int)getpid());
    snprintf(ram, sizeof ram, "%u", ram_mb());
    int anew = getenv("PP_SETTINGS") != NULL; /* started by itself: the settings may have changed since */
    if (anew)
        unsetenv("PT_EDID_MODE"), unsetenv("PP_MONITOR"); /* host_sdl.c finds the size again */
#ifdef PP_M4 /* upstream's window: without a size, it takes the screen's */
    unsigned w = 0, h = 0;
    char mode[32];
    if (sscanf(pp_setting("screen", "win/1024/768"), "%*[^/]/%u/%u", &w, &h) == 2 && w && h)
        snprintf(mode, sizeof mode, "%ux%u", w, h), setenv("PT_EDID_MODE", mode, 0);
    setenv("PP_MONITOR", pp_setting("monitor", "0"), 0); /* machine.c */
#endif
    const char *why;
    int g4s, here = g4s_here(&g4s, &why);
    char cpus[8];
    snprintf(cpus, sizeof cpus, "%d", here);
    if (here != g4s)
        fprintf(stderr, "processors: %s G4 and not %d: this computer has %s\n", cpus, g4s, why);
    setenv("PT_CPUS", cpus, anew || PP_ONE_G4);
    setenv("PT_WEB", strcmp(pp_setting("webgate", "true"), "true") ? "0" : "1", anew); /* the secure web for Safari: web.c, upstream's own on Apple silicon */
    setenv("PP_MODKEYS", pp_setting("modkeys", ""), anew); /* host_sdl.c */
    setenv("PP_CORES", pp_setting("cores", "auto"), anew); /* cores.c */
    setenv("PT_PROFILE", yes("jitcounters") ? "1" : "0", anew); /* what the translator does, in log.txt (translator.c) */

    describe(); /* before anything else: log_to_debug() looks for this line */
    char now[16];
    time_t began = time(NULL);
    strftime(now, sizeof now, "%m%d%H%M", localtime(&began));
#ifndef PP_BUILD /* the commit: ports/Makefile. A version is tried several times before it is one */
#define PP_BUILD "unknown"
#endif
    fprintf(stderr, "%s\nstarted %s ; build %s\nsettings: %s\n", pp_nfs_about, now, PP_BUILD, settings);
    log_host();
    log_to_debug(log, 0);

    char *disk = present("disk"), *cd = present("cdrom"), *cpu = strdup(pp_setting("cpu", "7447a"));
    static char *a[40];
    int n = 0;
    a[n++] = argv[0];
#define ADD(x) a[n++] = (char *)(x)
    ADD("--rom"), ADD(rom), ADD("--radeon-fast"), ADD("--window"), ADD("--seconds"), ADD("0");
    ADD("--cpu"), ADD(cpu), ADD("--ram-mb"), ADD(ram), ADD("--nvram"), ADD(nvram);
    look_at_nvram(nvram);
#ifdef _WIN32
    setenv("PT_PCM_LATENCY_MS", "60", 0); /* sound kept ready, 25 elsewhere: a thread can wait longer for its turn (issue 2) */
    strcpy(tools, "//tools"); /* Ptolemy Tools' channel: a name from the root is asked, and means nothing (compat/win/pp_win.c) */
#else
    clean();
#endif
    if (strlen(tools) < 100) /* a socket's name is short: 104 bytes at most on macOS */
        ADD("--agent-socket"), ADD(tools), pp_tools_start(tools, yes("bootcd") || !*pp_setting("disk", "") || !strcmp(pp_setting("toolsdisc", "true"), "false") ? "" : tools_disc);
    share();
    pp_usb_start(pp_setting("usbdisk", ""));
    pp_disks_start();
    ADD("--of"), ADD("auto-boot?=true");
    if (!strcmp(pp_setting("jit", "true"), "false") || !can_translate())
        ADD("--interpreter"); /* one instruction after the other: slow, to compare when something goes wrong */
    if (!disk || !cd || !cpu)
        return 1;
    if (*disk && pp_block_busy(disk)) {
        char text[PATH_MAX + 300];
        snprintf(text, sizeof text, "The disk that the Mac starts from is %s\n\n%s", pp_busy, disk);
        return say(text), PP_EXIT_STOPPED;
    }
    bare = !*disk && !*cd;
    if (*disk)
        ADD("--disk"), ADD(disk);
    else if (!*cd)
        setenv("PT_GUEST_SYSTEM", "PtolemyBIOS", 0); /* the page that says what to do (machine.c), not a bare prompt */
    if (*cd) {
        ADD("--cd"), ADD(cd);
        if (yes("bootcd") || !*disk)
            ADD("--boot-cd");
    }
    if (strcmp(pp_setting("ether", "slirp"), "none"))
        ADD("--network-user");
    if (!yes("nosound"))
        ADD("--audio");
#ifdef PP_M4
    ADD("--vram-mb"), ADD("128");
#endif
    pp_on_full = disk_is_full;
    pp_history_start(disk, (unsigned)atoi(pp_setting("history", "10")));
    setenv("PP_NOGUI", "1", 1); /* when it starts itself again: here below, and for a Restart (machine.c) */
    setenv("PP_SETTINGS", "1", 1);
    int code = pt_engine_main(n, a);
    /* For who starts this program and goes on when it ends (Fusion): 0, the Mac was shut down by its own menu; anything else, not. */
    if (!code && pp_stopping())
        code = PP_EXIT_STOPPED;
    fprintf(stderr, "end: %s (exit code %d)\n", code == PP_EXIT_STOPPED ? "stopped from outside, not by the Mac" : code ? "not by the Mac's menu" : "the Mac was shut down by its menu", code);
    pp_threads_end();
    pp_alone_end();
    static char self[PATH_MAX];
    uint32_t size = sizeof self;
    pp_cores_free();
    log_to_debug(log, 1);
    if (again && !_NSGetExecutablePath(self, &size))
        execv(self, (char *[]){self, NULL});
    return code;
}
