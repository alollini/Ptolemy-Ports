/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: Ptolemy Tools in the guest, asked through the engine's own channel (src/agent.c) as the Mac's window does:
 * the shared folders (nfs.c) mounted at each login, files dropped on the window copied to the desktop, and the clipboard. One
 * thread, which sleeps between two looks. */
#include "history.h"
#include "machine.h"
#include "nfs.h"
#include "tools.h"
#include "usbdisk.h"
#include <SDL.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

static char channel[104], *queue[32];
static const char *disc = "";
static unsigned first, last; /* files that wait: first to last - 1 */
static int look = 1;         /* at the volumes: there may be others by now */
static char mounted[PP_NFS_VOLUMES][256]; /* their names in the guest */
static char *clip; /* text of this computer on its way to the guest */
static int clip_ask; /* the guest's text is wanted */
static SDL_mutex *lock;
static SDL_cond *news;

static int all(int s, void *p, size_t n, int out) {
    for (ssize_t k; n; p = (char *)p + k, n -= (size_t)k)
        if ((k = out ? send(s, p, n, 0) : recv(s, p, n, 0)) <= 0)
            return 0;
    return 1;
}
/* One request, its body at b. What the guest said is in answer (size bytes, a zero at the end); the result is the command's
 * (0: well), -1 without one. */
static int request(uint32_t what, void *b, uint32_t n, uint32_t seconds, char *answer, uint32_t size) {
    uint32_t h[4];
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    struct timeval t = {.tv_sec = what == 2 ? 0 : seconds + 15}; /* a file: as long as the guest takes pieces */
    int s = socket(AF_UNIX, SOCK_STREAM, 0), result = -1;
    *answer = 0;
    memcpy(h, "PTA1", 4), h[1] = htonl(what), h[2] = htonl(n), h[3] = htonl(seconds);
    strcpy(a.sun_path, channel);
    if (s >= 0 && !setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t) && !connect(s, (struct sockaddr *)&a, sizeof a) &&
        all(s, h, 16, 1) && all(s, b, n, 1) && all(s, h, 16, 0) && !memcmp(h, "PTA1", 4)) {
        uint32_t k = ntohl(h[3]) < size ? ntohl(h[3]) : size - 1;
        if (all(s, answer, k, 0))
            answer[k] = 0, result = h[1] ? -1 : (int)ntohl(h[2]);
    }
    if (s >= 0)
        close(s);
    return result;
}
/* 0 how are you, 1 run this command, 2 take this file (its path, its name); the first line of the answer. */
static int ask(uint32_t what, const char *const *text, uint32_t n, uint32_t seconds, char answer[1024]) {
    static uint8_t b[16384];
    uint32_t h, at = 0;
    if (what == 1)
        h = htonl(n), memcpy(b, &h, 4), at = 4;
    for (uint32_t i = 0; i < n; i++) {
        size_t k = strlen(text[i]);
        if (at + k + 4 > sizeof b)
            k = 0;
        h = htonl((uint32_t)k), memcpy(b + at, &h, 4), memcpy(b + at + 4, text[i], k);
        at += (uint32_t)k + 4;
    }
    int result = request(what, b, at, seconds, answer, 1024);
    answer[strcspn(answer, "\r\n")] = 0;
    return result;
}
/* Mounts a volume, unless it is there; 3: the guest has no address on our network. Its icon is the guest's own for an external
 * disk, copied the first time to the place that nfs.c gives it, never into the folder. That a volume has an icon of its own,
 * Carbon reads for any but Mac OS's own disks beside it, in /Volumes/._name. Both must be there when the volume appears. The
 * Finder shows it once it is asked about it, by its name in UTF-16: osascript's own letters are MacRoman. */
static int mount_folder(const char *name, char answer[1024]) {
    char wide[1100], *w = wide;
    for (const uint8_t *p = (const uint8_t *)name; *p && w < wide + 1080;) {
        int n = *p < 0xC0 ? 0 : *p < 0xE0 ? 1 : *p < 0xF0 ? 2 : 3;
        uint32_t c = n ? *p++ & (0x3F >> n) : *p++;
        while (n-- && *p)
            c = c << 6 | (*p++ & 0x3F);
        w += c > 0xFFFF ? sprintf(w, "%04X%04X", 0xD7C0 + (c >> 10), 0xDC00 + (c & 0x3FF)) : sprintf(w, "%04X", c);
    }
    static const char script[] =
            "E=\"192.0.2.1:/$1\"; N=\"$1\"; m() { mkdir -p \"/Volumes/$N\" && /sbin/mount_nfs -T -3 -i -o browse \"$E\" \"/Volumes/$N\"; }\n"
            "mount | grep -qF \"$E on \" && exit 0; /sbin/ifconfig -a | grep -q 'inet 10.77.0.' || exit 3\n"
            "mount | grep -qF \" on /Volumes/$N \" && N=\"$N (PP)\" && W=00200028005000500029; m || exit 1; V=\"/Volumes/$N\"; I=\"$V/.VolumeIcon.icns\"\n"
            "[ -s \"$I\" -a -s \"/Volumes/._$N\" ] || { cp /System/Library/Extensions/IOStorageFamily.kext/Contents/Resources/External.icns \"$I\"\n"
            "cp \"$V/._.\" \"/Volumes/._$N\"; umount \"$V\" && m; }\n"
            "osascript -e \"tell application \\\"Finder\\\" to update (POSIX file (\307data utxt002F0056006F006C0075006D00650073002F$2$W\310 as Unicode text) as alias)\"";
    return ask(1, (const char *const[]){"/bin/sh", "-c", script, "sh", name, wide}, 6, 30, answer);
}
/* The volumes that are not there yet, and those that are no more. 0: all is as it should be. */
static int mount_all(int *told) {
    int wrong = 0;
    for (int i = 0; i < PP_NFS_VOLUMES; i++) {
        char name[256], answer[1024];
        pp_nfs_name(i, name);
        if (!strcmp(name, mounted[i]))
            continue;
        if (*mounted[i])
            ask(1, (const char *const[]){"/bin/sh", "-c", "umount -f \"/Volumes/$1\"", "sh", mounted[i]}, 5, 30, answer), *mounted[i] = 0;
        int e = *name ? mount_folder(name, answer) : 0;
        if (!e)
            strcpy(mounted[i], name);
        if (*name && (!e || *told != e))
            fprintf(stderr, "folder %s: %s\n", name, !e ? "on the desktop" : e == 3 ? "waits for the guest's Ethernet, to be set to DHCP" : answer);
        wrong = e ? e : wrong;
    }
    return *told = wrong;
}
static void send_file(const char *file, char answer[1024]) {
    const char *name = strrchr(file, '/') + 1, *dot = strrchr(name, '.');
    char title[1400];
    snprintf(title, sizeof title, "Copying %s...", name);
    pp_tell(title, 0);
    int e = ask(2, (const char *[]){file, name}, 2, 600, answer);
    fprintf(stderr, "file: %s: %s\n", name, *answer ? answer : "no answer");
    if (e) {
        snprintf(title, sizeof title, "%s was not copied: %s.", name, *answer ? answer : "Ptolemy Tools does not answer");
        pp_tell(title, 1);
    } else if (dot && strstr(".zip.tar.tgz.gz.bz2.sit.sitx.hqx.sea.bin.dmg.", dot) && !strncmp(answer, "published ", 10)) {
        char copy[1024]; /* an archive or a disk image: opened, as by a double click */
        strcpy(copy, answer + 10);
        ask(1, (const char *[]){"/usr/bin/open", copy}, 2, 30, answer);
    }
    pp_tell(NULL, 0);
}
/* The clipboard, text only. When the window comes to the front, and at each copy made elsewhere while it is there, this
 * computer's text goes to the guest; when the window leaves the front, the guest's comes here, if keys or buttons were used
 * meanwhile. What the other side has already is not sent again: there it may have styles, or a picture beside it. */
enum { CLIP_MAX = 1 << 20 }; /* the channel's limit */
static void clip_to_guest(char *text) {
    char answer[256];
    int e = request(3, text, (uint32_t)strlen(text), 30, answer, sizeof answer);
    if (e)
        fprintf(stderr, "clipboard: not sent: %s\n", *answer ? answer : "no answer");
    free(text);
}
static Uint32 clip_event;
static void clip_from_guest(void) {
    static uint8_t body[256];
    static const char *const command[] = {"/bin/sh", "-c", /* in UTF-8 */
            "LANG=en_US.UTF-8 __CF_USER_TEXT_ENCODING=`printf 0x%X $UID`:0x8000100:0x8000100 exec pbpaste"};
    uint32_t n = 4, h = htonl(3);
    memcpy(body, &h, 4);
    for (int i = 0; i < 3; i++) {
        uint32_t k = (uint32_t)strlen(command[i]);
        h = htonl(k), memcpy(body + n, &h, 4), memcpy(body + n + 4, command[i], k), n += k + 4;
    }
    char *text = malloc(CLIP_MAX + 1);
    if (text && !request(1, body, n, 30, text, CLIP_MAX + 1) && *text) {
        for (char *p = text; *p; p++) /* a program of Mac OS 9 */
            *p = *p == '\r' ? '\n' : *p;
        SDL_Event e = {.type = clip_event};
        e.user.data1 = text;
        if (SDL_PushEvent(&e) == 1)
            return;
    }
    free(text);
}
/* The window's thread, every event. 1: it was ours. */
int pp_clipboard(const SDL_Event *e, SDL_Window *win) {
    static char *both; /* the text both sides have */
    static int fresh, used; /* something was copied here since the last look; keys or buttons since the window came to the front */
    if (!lock)
        return 0;
    if (e->type == clip_event) { /* the guest's. Something copied here since then goes first */
        char *text = e->user.data1;
        if (!fresh && !(both && !strcmp(text, both)) && !SDL_SetClipboardText(text))
            SDL_free(both), both = SDL_strdup(text);
        free(text);
        return 1;
    }
    int focus = e->type == SDL_WINDOWEVENT ? e->window.event : 0;
    used |= e->type == SDL_KEYDOWN || e->type == SDL_MOUSEBUTTONUP;
    fresh |= e->type == SDL_CLIPBOARDUPDATE;
    if (focus == SDL_WINDOWEVENT_FOCUS_LOST && used) {
        SDL_LockMutex(lock);
        used = 0, clip_ask = 1;
        SDL_CondSignal(news);
        SDL_UnlockMutex(lock);
    } else if (focus == SDL_WINDOWEVENT_FOCUS_GAINED ||
               (e->type == SDL_CLIPBOARDUPDATE && SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) {
        char *text = SDL_GetClipboardText();
        fresh = 0;
        if (text && *text && strlen(text) <= CLIP_MAX && !(both && !strcmp(text, both))) {
            SDL_LockMutex(lock);
            free(clip), clip = strdup(text), clip_ask = 0;
            SDL_CondSignal(news);
            SDL_UnlockMutex(lock);
            SDL_free(both), both = text;
        } else
            SDL_free(text);
    }
    return 0;
}
/* A Mac without the Tools has no shared folder, no clipboard, no dropped files, and nothing says why: their disc comes on its
 * desktop by itself, two and a half minutes after the start or at the first dropped file, and leaves when they answer. */
static void offer_disc(int there, int now) {
    static int state, tries; /* 1: it is there; 2: enough */
    static Uint32 from;
    char answer[1024];
    const char *lab = getenv("PP_TOOLS_AFTER"); /* seconds */
    from = from ? from : SDL_GetTicks() + 1; /* 1 more than now: the difference has a sign (p8 before 27 Dec: the disc came at once) */
    if (there && state == 1 && pp_media_state(2) == PP_MEDIA_THERE && tries++ < 3) /* just installed, its Terminal holds it: until the next start */
        ask(1, (const char *[]){"/usr/sbin/diskutil", "eject", "/Volumes/ptolemytools"}, 3, 30, answer);
    else if (there)
        state = 2;
    else if (!state && *disc && (now || (Sint32)(SDL_GetTicks() - from) > (lab ? atoi(lab) : 150) * 1000) && pp_media_state(2) == PP_MEDIA_NONE &&
             !pp_media(disc, 2, 0)) {
        state = 1;
        fprintf(stderr, "Ptolemy Tools do not answer: their disc is on the Mac's desktop\n");
        pp_tell("For shared folders and the clipboard: open the disc ptolemytools on the Mac's desktop, then install.command", 0);
    }
}
/* The battery's own item in the menu bar, once for each user of each Mac: who takes it away does not see it again. */
static void show_battery(void) {
    char answer[1024];
    ask(1, (const char *[]){"/bin/sh", "-c", "D=io.github.alollini.ptolemy-ports; defaults read $D battery > /dev/null 2>&1 || "
        "{ open '/System/Library/CoreServices/Menu Extras/Battery.menu' && defaults write $D battery shown; }"}, 3, 30, answer);
}
static int follow(void *unused) {
    char answer[1024];
    for (int there = 0, wait = 5, told = 0;;) {
        ask(0, NULL, 0, 5, answer);
        int now = strstr(answer, "agent=registered") != NULL, battery = pp_battery_look();
        if (battery && now && !there)
            show_battery();
        SDL_LockMutex(lock);
        if (now && !there)
            memset(mounted, 0, sizeof mounted), look = 1, wait = 5; /* a login: volumes of the last one are gone */
        there = now;
        int mount = there && look;
        look = mount ? 0 : look;
        char *file = first == last ? NULL : queue[first % 32], *text = there ? clip : NULL;
        int paste = there && clip_ask;
        clip_ask = 0;
        if (text)
            clip = NULL; /* without the guest it waits */
        SDL_UnlockMutex(lock);
        offer_disc(there, file != NULL);
        if (pp_history_due()) {
            if (now)
                ask(1, (const char *[]){"/bin/sync"}, 1, 30, answer);
            pp_history_now();
        }
        if (pp_media_state(2) == PP_MEDIA_EJECTED)
            pp_history_show(NULL);
        if (text)
            clip_to_guest(text);
        if (paste)
            clip_from_guest();
        if (mount) {
            int e = mount_all(&told);
            SDL_LockMutex(lock);
            look |= e != 0;
            SDL_UnlockMutex(lock);
            wait = e && wait < 60 ? wait * 2 : e ? 60 : 5;
        }
        if (file && there) {
            send_file(file, answer);
            free(file);
            SDL_LockMutex(lock);
            first++;
            SDL_UnlockMutex(lock);
            continue;
        }
        if (file) {
            pp_tell("Files can be copied when Mac OS X is running with Ptolemy Tools. Their disc, ptolemytools, comes on the Mac's desktop: open it, then install.command.", 1);
            SDL_LockMutex(lock);
            for (; first != last; first++)
                free(queue[first % 32]);
            SDL_UnlockMutex(lock);
        }
        SDL_LockMutex(lock);
        if (first == last && !clip_ask && !(there && clip))
            SDL_CondWaitTimeout(news, lock, (Uint32)wait * 1000);
        SDL_UnlockMutex(lock);
    }
    return unused != NULL;
}
void pp_tools_start(const char *path, const char *tools_disc) {
    if (strlen(path) >= sizeof channel)
        return;
    disc = tools_disc;
    strcpy(channel, path);
    clip_event = SDL_RegisterEvents(1);
    lock = SDL_CreateMutex(), news = SDL_CreateCond();
    SDL_DetachThread(SDL_CreateThread(follow, "tools", NULL));
}
void pp_tools_mount(void) {
    if (!lock)
        return;
    SDL_LockMutex(lock);
    look = 1;
    SDL_CondSignal(news);
    SDL_UnlockMutex(lock);
}
int pp_tools_send(const char *file) {
    if (!lock)
        return 0;
    char *copy = malloc(strlen(file) + 2); /* from the root, as upstream wants it; Windows: "/C:/..." */
    copy[0] = '/', strcpy(copy + (*file != '/'), file);
    for (char *p = copy; *p; p++)
        *p = SDL_strcmp(SDL_GetPlatform(), "Windows") || *p != '\\' ? *p : '/';
    SDL_LockMutex(lock);
    if (last - first < 32)
        queue[last++ % 32] = copy;
    SDL_CondSignal(news);
    SDL_UnlockMutex(lock);
    return 1;
}
