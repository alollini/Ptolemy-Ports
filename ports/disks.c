/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the disks of the list after the first, which the Mac starts from: images of ShapeShiftShaver and of Basilisk II (HFS,
 * HFS+, with or without a partition map), any raw disk, a .sparsebundle. The Mac has each as a USB disk of its own (machine.c, slots 3
 * to 9), reads and writes it itself. Ejected in the Mac, or at the end, the image is let go: another emulator may have it (block.c). */
#include "disks.h"
#include "kind.h"
#include "settings.h"
#include "tools.h"
#include "usbdisk.h"
#include <SDL.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

const char pp_busy[] = "in use by another emulator (ShapeShiftShaver, Basilisk II, or this one). Two at once would damage it: quit that one, "
                       "or eject the disk in it, first.";
const char *pp_disk_name(int i) {
    static const char *const names[PP_DISKS] = {"disk", "disk2", "disk3", "disk4", "disk5", "disk6", "disk7", "disk8"};
    return names[i];
}
int pp_disks_has(const char *path) {
    for (int i = 0; i < PP_DISKS; i++) {
        const char *v = pp_setting(pp_disk_name(i), "");
        if (!strcmp(v + (*v == '*'), path))
            return 1;
    }
    return 0;
}
int pp_disks_add(const char *path, int only_read) {
    char value[PATH_MAX + 2];
    snprintf(value, sizeof value, "%s%s", only_read ? "*" : "", path);
    for (int i = 0; !pp_disks_has(path); i++) {
        if (i == PP_DISKS)
            return 0;
        if (!*pp_setting(pp_disk_name(i), ""))
            pp_set(pp_disk_name(i), value);
    }
    return 1;
}
void pp_disks_first(const char *path) {
    static char list[PP_DISKS][PATH_MAX + 2];
    int n = 0;
    for (int i = 0; i < PP_DISKS; i++) {
        const char *v = pp_setting(pp_disk_name(i), "");
        if (*v && strcmp(v + (*v == '*'), path))
            snprintf(list[n++], sizeof *list, "%s", v);
    }
    pp_set("disk", path);
    for (int i = 1; i < PP_DISKS; i++)
        pp_set(pp_disk_name(i), i <= n ? list[i - 1] : "");
}

static struct {
    char path[PATH_MAX + 2]; /* as in the list; empty: a free slot */
} slot[PP_MEDIA_SLOTS];
static int room; /* the slots that this machine has, from 3 */
static SDL_atomic_t changed;
static char told[4 * PATH_MAX]; /* what did not come in, and why */

static void not_in(const char *path, const char *why) {
    const size_t n = strlen(told);
    snprintf(told + n, sizeof told - n, "%s%s\nis %s", n ? "\n\n" : "", path, why);
    fprintf(stderr, "disk: %s is %s\n", path, why);
}
static void told_it(void) { strncat(told, " It then comes on the Mac's desktop by itself.", sizeof told - strlen(told) - 1); }
/* 1: another emulator has it */
static int bring(const char *value, int again) {
    const char *path = value + (*value == '*'), *why = NULL;
    int to = 0, only_read = *value == '*', kind = pp_kind(path, &why), e;
    for (int s = 3; s < PP_MEDIA_SLOTS; s++) {
        if (!strcmp(slot[s].path + (*slot[s].path == '*'), path))
            return 0;
        if (!to && s < room && !*slot[s].path && pp_media_state(s) == PP_MEDIA_NONE)
            to = s;
    }
    if (kind == PP_IS_MISSING)
        return not_in(path, "not there: its drive is unplugged, or it was moved."), 0;
    if (kind == PP_IS_LOCKED) { /* Windows: what another program has open */
        char text[200];
        snprintf(text, sizeof text, "not to be opened: %s.", why);
#ifdef _WIN32
        return again ? 1 : (not_in(path, pp_busy), told_it(), 1);
#endif
        return not_in(path, text), 0;
    }
    if (kind != PP_IS_DISK)
        return not_in(path, kind == PP_IS_CD ? "a CD, not a disk." : why), 0;
    if (!to)
        return not_in(path, "for the next start: the Mac has no place left for one more disk until then."), 0;
    e = pp_media(path, to, !only_read);
    if (!only_read && (e == EACCES || e == EROFS || e == EPERM)) /* a file that this account may only read */
        only_read = 1, e = pp_media(path, to, 0);
    if (e == EWOULDBLOCK || e == EAGAIN)
        return again ? 1 : (not_in(path, pp_busy), told_it(), 1);
    if (e)
        return not_in(path, strerror(e)), 0;
    snprintf(slot[to].path, sizeof slot[to].path, "%s", value);
    fprintf(stderr, "disk: %s: in the Mac%s\n", path, only_read ? ", only read" : "");
    if (only_read && pp_journal_dirty(path))
        not_in(path, "not shown by Mac OS X as long as it may only read it: it was not ejected the last time, and its journal must be finished "
                     "first, which needs writing. Give it once unlocked, and eject it.");
    return 0;
}
static int follow(void *unused) {
    char value[PATH_MAX + 2];
    int waits[PP_DISKS] = {0};
    for (unsigned turn = 1;; SDL_Delay(1000), turn++) {
        const int all = SDL_AtomicSet(&changed, 0);
        for (int i = 1; i < PP_DISKS; i++)
            if (all || (waits[i] && !(turn % 5))) {
                snprintf(value, sizeof value, "%s", pp_setting(pp_disk_name(i), ""));
                waits[i] = *value && bring(value, waits[i]);
            }
        for (int s = 3; s < room; s++)
            if (*slot[s].path && pp_media_state(s) == PP_MEDIA_EJECTED && !pp_media(NULL, s, 0)) {
                fprintf(stderr, "disk: %s: ejected in the Mac, let go\n", slot[s].path);
                *slot[s].path = 0;
            }
        if (*told && pp_tell(told, 1)) /* 0: no window yet */
            *told = 0;
    }
    return (void)unused, 0;
}
void pp_disks_start(void) {
    int n = 0;
    for (int i = 1; i < PP_DISKS; i++)
        n += *pp_setting(pp_disk_name(i), "") != 0;
    room = n + 5 < PP_MEDIA_SLOTS ? n + 5 : PP_MEDIA_SLOTS; /* two more, for what is dropped on the window */
    pp_media_room(room);
    if (n)
        pp_disks_use();
}
void pp_disks_use(void) {
    static int started;
    SDL_AtomicSet(&changed, 1);
    if (!started)
        started = 1, SDL_DetachThread(SDL_CreateThread(follow, "disks", NULL));
}
