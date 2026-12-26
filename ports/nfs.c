/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: folders of this computer that Mac OS X shows as volumes (settings "extfs", "extfs2"..., the first as in
 * ShapeShiftShaver and Basilisk II). Mac OS X can mount an NFS volume without anything added to it: here is a small NFS
 * version 3 server (RFC 1813) for this guest alone, with the little that its mount command asks first (the port mapper,
 * RFC 1833, and the mount protocol, RFC 1813 appendix I). The guest calls 192.0.2.1; net.c leads it here.
 *
 * Every request opens the file, works and closes it, so the folder may change at any time (Dropbox, another program).
 * A write is answered once this computer's system has it, as for any program here: the guest never waits for the disk.
 *
 * What Mac OS keeps beside a file's contents (resource fork, type, colour) it writes itself in "._name" files, and the look of
 * a folder's window in .DS_Store. In a folder for work ("extfsall", complete) they are where Mac OS puts them. Otherwise they
 * stay out of the folder, in one of this program's own with the same tree, until they hold what would be lost without them:
 * ShapeShiftShaver's rule (companion.cpp), as both programs share such folders. The volume's icon always stays out, and the file
 * that asks Spotlight not to read all of it.
 *
 * On a Mac, a folder for work keeps them as that Mac does: in the file itself. Its "._name" is then a view of them, outside. */
#include "threads.h"
#include "nfs.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __APPLE__
#include <copyfile.h>
#include <sys/xattr.h>
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec
#endif

enum { MOST = 65536, ROOM = MOST + 2048, LONG = 4096, CALLERS = 8, NOBODY = -1 };
enum { STALE = 70, NOT_SUPPORTED = 10004, VOLUMES = PP_NFS_VOLUMES, MINE = 0x50503035 };

/* ---- a request is read and its answer written in words of 4 bytes, the high one first (XDR, RFC 1832) --------------- */

static const uint8_t *in, *in_end;
static uint8_t *out;
static int short_of;  /* the request ended too early */
static uint32_t most; /* bytes of a file in one request or answer: less in a datagram, which must fit in one packet */
static uint32_t word(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t get(void) {
    if (in_end - in < 4)
        return short_of = 1, 0;
    in += 4;
    return word(in - 4);
}
static uint64_t get64(void) {
    uint64_t high = get();
    return high << 32 | get();
}
static const uint8_t *get_bytes(uint32_t *n, uint32_t most) {
    const uint8_t *p = in + 4;
    *n = get();
    if (short_of || *n > most || (int64_t)in_end - (int64_t)in < (int64_t)((*n + 3) & ~3u))
        return short_of = 1, *n = 0, in;
    in += (*n + 3) & ~3u;
    return p;
}
static void put(uint32_t v) {
    out[0] = v >> 24, out[1] = v >> 16, out[2] = v >> 8, out[3] = v;
    out += 4;
}
static void put64(uint64_t v) { put(v >> 32), put((uint32_t)v); }
static void put_text(const char *s) {
    size_t n = strlen(s);
    put((uint32_t)n);
    memset(out + (n & ~3u), 0, 4);
    memcpy(out, s, n);
    out += (n + 3) & ~3u;
}

/* ---- names: Mac OS X writes an accent as a letter of its own after its letter, Linux and Windows both in one --------- */

#ifdef _WIN32 /* what goes with the volume itself; a name cannot end with a dot there, see refused[] */
#define OF_ROOT "._\xEF\x80\xA9"
#else
#define OF_ROOT "._."
#endif
#ifdef __APPLE__ /* the same system on both sides */
static void learn_marks(void) {}
static void name_for_mac(char *to, const char *name) { strcpy(to, name); }
static void name_for_here(char *to, const char *name) { strcpy(to, name); }
#else
static const struct {
    uint16_t mark;
    const char *text;
} marks[] = {
#include "marks.h"
};
static struct {
    uint16_t base, mark, whole;
} pair[900];
static unsigned pairs;
static uint32_t letter(const char **p) { /* the next letter of UTF-8; a byte that is none stands for itself, from 0x110000 */
    const uint8_t *s = (const uint8_t *)*p;
    int n = *s < 0x80 ? 0 : *s >= 0xC2 && *s < 0xE0 ? 1 : *s >= 0xE0 && *s < 0xF0 ? 2 : *s >= 0xF0 && *s < 0xF5 ? 3 : -1;
    uint32_t c = n > 0 ? *s & (0x3F >> n) : n ? 0x110000u + *s : *s;
    for (int i = 1; i <= n; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return *p += 1, 0x110000u + *s;
        c = c << 6 | (s[i] & 0x3F);
    }
    *p += n > 0 ? n + 1 : 1;
    return c;
}
static char *write_letter(char *t, uint32_t c) {
    if (c < 0x80 || c >= 0x110000)
        *t++ = (char)c;
    else {
        int n = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        *t++ = (char)(0xFF80 >> n | c >> 6 * n);
        while (n--)
            *t++ = (char)(0x80 | (c >> 6 * n & 0x3F));
    }
    return t;
}
static void learn_marks(void) {
    for (unsigned i = 0; !pair[838].base && i < sizeof marks / sizeof *marks; i++)
        for (const char *p = marks[i].text; *p && pairs < 899; pairs++) {
            pair[pairs].base = (uint16_t)letter(&p);
            pair[pairs].mark = marks[i].mark;
            pair[pairs].whole = (uint16_t)letter(&p);
        }
}
static char *write_apart(char *t, uint32_t c) {
    for (unsigned i = 0; c >= 0xC0 && c < 0x3100 && i < pairs; i++)
        if (pair[i].whole == c)
            return write_letter(write_apart(t, pair[i].base), pair[i].mark);
    if (c >= 0xAC00 && c < 0xD7A4) { /* a Korean syllable: two or three letters */
        c -= 0xAC00;
        t = write_letter(write_letter(t, 0x1100 + c / 588), 0x1161 + c % 588 / 28);
        return c % 28 ? write_letter(t, 0x11A7 + c % 28) : t;
    }
    return write_letter(t, c);
}
#ifdef _WIN32 /* characters that a name cannot have there, the last two at its end: macOS itself writes others on such disks (SFM) */
static const char refused[] = "\"*:<>?\\| .";
#endif
/* A name of this computer as Mac OS X writes it; to: four times its room. */
static void name_for_mac(char *to, const char *name) {
    while (*name) {
        uint32_t c = letter(&name);
#ifdef _WIN32
        if (c >= 0xF020 && c < 0xF02A)
            c = (uint8_t)refused[c - 0xF020];
#endif
        to = write_apart(to, c);
    }
    *to = 0;
}
static void name_for_here(char *to, const char *name) {
    char *last = NULL; /* where the last letter began: a mark may join it */
#ifdef _WIN32
    int folder = !strcmp(name, ".") || !strcmp(name, "..");
#endif
    uint32_t before = 0;
    while (*name) {
        uint32_t c = letter(&name), whole = 0;
        for (unsigned i = 0; last && c >= 0x300 && c < 0x30A0 && i < pairs && !whole; i++)
            if (pair[i].mark == c && pair[i].base == before)
                whole = pair[i].whole;
        if (before >= 0x1100 && before < 0x1113 && c >= 0x1161 && c < 0x1176)
            whole = 0xAC00 + ((before - 0x1100) * 21 + c - 0x1161) * 28;
        else if (before >= 0xAC00 && before < 0xD7A4 && (before - 0xAC00) % 28 == 0 && c > 0x11A7 && c < 0x11C3)
            whole = before + c - 0x11A7;
#ifdef _WIN32
        const char *no = c < 0x80 ? strchr(refused, (int)c) : NULL;
        if (no && (no < refused + 8 || (!*name && !folder)))
            c = 0xF020 + (uint32_t)(no - refused);
#endif
        if (!whole)
            last = to;
        before = whole ? whole : c;
        to = write_letter(last, before);
    }
    *to = 0;
}
#endif

/* ---- files: a number for each name met, that stays its file's when it is renamed --------------------------------------- */

static struct node {
    uint32_t up, next; /* its folder; the next one of its chain */
    char *name;        /* as this computer writes it; NULL: gone */
} *node;
static uint32_t nodes, room, chain[4096]; /* the first ones are the volumes; 0: also the end of a chain */
static struct volume {
    char root[LONG / 2], out[LONG / 2]; /* the folder; the one of this program for what stays out of it */
    char name[256];                     /* "": no such volume */
    int complete, fresh; /* fresh: being mounted */
} volume[VOLUMES];
#define ABOUT "Ptolemy-Ports.txt"
char pp_nfs_about[201];
static uint32_t owner = 501, group = 20; /* every file belongs to the user who mounts the volume */

static uint32_t *place(uint32_t up, const char *name) {
    uint32_t h = up * 31;
    for (const char *p = name; *p; p++)
        h = h * 33 ^ (uint8_t)*p;
    uint32_t *l = &chain[h * 2654435761u >> 20];
    while (*l && (node[*l].up != up || strcmp(node[*l].name, name)))
        l = &node[*l].next;
    return l;
}
static uint32_t number(uint32_t up, const char *name) {
    if (nodes + 1 >= room) {
        struct node *more = realloc(node, (room * 2 + 256) * sizeof *node);
        if (!more)
            return 0;
        node = more, room = room * 2 + 256;
    }
    uint32_t *l = place(up, name);
    if (!*l) {
        node[nodes] = (struct node){up, 0, strdup(name)};
        *l = nodes++;
    }
    return *l;
}
static void forget(uint32_t up, const char *name) {
    uint32_t *l = place(up, name), n = *l;
    if (n) {
        *l = node[n].next;
        free(node[n].name);
        node[n].name = NULL;
    }
}
static void renamed(uint32_t up, const char *name, uint32_t to_up, const char *to) {
    uint32_t *l = place(up, name), n = *l;
    if (!n)
        return;
    *l = node[n].next;
    forget(to_up, to);
    free(node[n].name);
    node[n] = (struct node){to_up, 0, strdup(to)};
    *place(to_up, to) = n;
}
static uint32_t volume_of(uint32_t n) {
    while (n >= VOLUMES)
        n = node[n].up;
    return n;
}
/* The path of a file, or of a name in a folder, written from its end; "" (no file) for one that is gone. Eight can be in use.
 * out: where it is when it stays out of the folder. */
static char *written(uint32_t n, const char *name, int out) {
    static char text[8][LONG];
    static unsigned turn;
    char *b = text[turn++ % 8], *p = b + LONG - 1, *root = n < nodes ? out ? volume[volume_of(n)].out : volume[volume_of(n)].root : b;
    size_t k = strlen(root);
    *p = 0;
    while (name || n >= VOLUMES) {
        const char *s = name ? name : n < nodes ? node[n].name : NULL;
        size_t l = s ? strlen(s) : 0;
        if (!s || (size_t)(p - b) < l + 1 + k)
            return "";
        p -= l + 1;
        *p = '/';
        memcpy(p + 1, s, l);
        n = name ? n : node[n].up;
        name = NULL;
    }
    return memcpy(p - k, root, k);
}
static int stays_out(uint32_t n, const char *name) {
    static const char *const always[] = {OF_ROOT, ".VolumeIcon.icns", "._.VolumeIcon.icns", ".metadata_never_index", ABOUT, ("._" ABOUT)};
    for (unsigned i = 0; n < VOLUMES && i < sizeof always / sizeof *always; i++)
        if (!strcmp(name, always[i]))
            return 1;
    return !volume[volume_of(n)].complete && (!strncmp(name, "._", 2) || !strcmp(name, ".DS_Store"));
}
static void make_way(char *p) { /* the folders that lead to it */
    for (char *s = strchr(p + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(p, 0700);
        *s = '/';
    }
}
#ifdef __APPLE__ /* what this Mac keeps in the file itself */
static int in_file(const char *its) { /* anything? */
    return getxattr(its, XATTR_FINDERINFO_NAME, NULL, 0, 0, 0) > 0 || getxattr(its, XATTR_RESOURCEFORK_NAME, NULL, 0, 0, 0) > 0;
}
static void from_file(const char *its, const char *view) { unlink(view), copyfile(its, view, NULL, COPYFILE_PACK | COPYFILE_XATTR); }
static int into_file(const char *view, const char *its) { return copyfile(view, its, NULL, COPYFILE_UNPACK | COPYFILE_XATTR); }
static void out_of_file(const char *its) { removexattr(its, XATTR_FINDERINFO_NAME, 0), removexattr(its, XATTR_RESOURCEFORK_NAME, 0); }
#define IN_FILES 1
#elif !defined IN_FILES
#define in_file(its) 0
#define into_file(view, its) 0
#define out_of_file(its) (void)0
#define look_at(n, name, view) (void)0
#define IN_FILES 0
#endif
static int is_view(uint32_t n, const char *name) { /* of what a file of a folder for work has in itself */
    return IN_FILES && volume[volume_of(n)].complete && !strncmp(name, "._", 2) && !(n < VOLUMES && stays_out(n, name));
}
#if IN_FILES
static int newer(const struct timespec *a, const struct timespec *b) { return a->tv_sec != b->tv_sec ? a->tv_sec > b->tv_sec : a->tv_nsec > b->tv_nsec; }
static void look_at(uint32_t n, const char *name, char *view) { /* the view as the file is now */
    struct stat s, v;
    const char *its = written(n, name + 2, 0);
    if (stat(its, &s))
        return;
    int there = !stat(view, &v);
    if (!in_file(its)) {
        if (there && newer(&s.st_ctim, &v.st_mtim))
            unlink(view);
    } else if (!there || newer(&s.st_ctim, &v.st_mtim))
        make_way(view), from_file(its, view);
}
#endif
static int outside; /* what the last call of path() gave */
static char *path(uint32_t n, const char *name) { /* one that is in the folder already counts */
    char *p = written(n, name, 0);
    if (!name && n >= VOLUMES && n < nodes)
        name = node[n].name, n = node[n].up;
    outside = *p && name && n < nodes && (stays_out(n, name) || is_view(n, name)) && access(p, F_OK);
    if (!outside)
        return p;
    p = written(n, name, 1);
    if (is_view(n, name))
        look_at(n, name, p);
    return p;
}
/* A "._name" outside that holds by now what would be lost goes beside its file; one that is a view, into it. */
static void settle(uint32_t n) {
    char *from = path(n, NULL), b[8192];
    const char *name = node[n].name, *its = written(node[n].up, name + 2, 0);
    if (outside && is_view(node[n].up, name)) {
        struct stat s;
        if (stat(its, &s) || !pp_companion_whole(from) || into_file(from, its))
            return;
#if IN_FILES
        utimensat(AT_FDCWD, its, (struct timespec[2]){s.st_atim, s.st_mtim}, 0);
        utimensat(AT_FDCWD, from, NULL, 0); /* the view is the newer one */
#endif
        return;
    }
    if (!outside || strncmp(name, "._", 2) || !strcmp(name, OF_ROOT) || !pp_companion_matters(from, its))
        return;
    char *to = written(n, NULL, 0);
    if (!rename(from, to))
        return;
    int f = open(from, O_RDONLY | O_CLOEXEC), t = open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666); /* on another disk */
    ssize_t k = -1;
    while (f >= 0 && t >= 0 && (k = read(f, b, sizeof b)) > 0 && write(t, b, (size_t)k) == k)
        ;
    if (f >= 0)
        close(f);
    if (t >= 0 && (close(t) || k))
        unlink(to); /* it stays outside, whole */
    else if (t >= 0)
        unlink(from);
}
static uint32_t error(void) {
    switch (errno) {
    case EPERM: return 1;
    case ENOENT: return 2;
    case EACCES: return 13;
    case EEXIST: return 17;
    case EXDEV: return 18;
    case ENOTDIR: return 20;
    case EISDIR: return 21;
    case EINVAL: return 22;
    case EFBIG: return 27;
    case ENOSPC: return 28;
    case EROFS: return 30;
    case ENAMETOOLONG: return 63;
    case ENOTEMPTY: return 66;
    default: return 5;
    }
}

/* ---- the protocol's pieces ------------------------------------------------------------------------------------------- */

static uint32_t get_file(void) {
    uint32_t n;
    const uint8_t *p = get_bytes(&n, 64);
    return n == 8 && word(p) == MINE ? word(p + 4) : UINT32_MAX;
}
static void put_file(uint32_t n) { put(8), put(MINE), put(n); }
#ifdef __APPLE__
#define as_here(up, to, name) (void)0
#else
static void as_here(uint32_t up, char *to, const char *name) { /* a file that came from a Mac (Dropbox, unar) can have its accents apart here too */
    char mac[4 * 256];
    const char *p = up < nodes && strcmp(to, name) ? path(up, to) : "";
    if (!*p || !access(p, F_OK))
        return;
    DIR *d = opendir(path(up, NULL));
    for (struct dirent *e; d && (e = readdir(d));) {
        name_for_mac(mac, e->d_name);
        if (strcmp(mac, name))
            continue;
        strcpy(to, e->d_name);
        break;
    }
    if (d)
        closedir(d);
}
#endif
static int get_name(char *to, uint32_t from, uint32_t up) { /* 0: a name that no file can have; up: its folder */
    char name[1024];
    uint32_t n;
    const uint8_t *p = get_bytes(&n, sizeof name - 1);
    n = n < from ? 0 : n - from;
    memcpy(name, p + from, n);
    name[n] = 0;
    name_for_here(to, name);
    if (!n || strlen(name) != n || strchr(name, '/'))
        return 0;
    as_here(up, to, name);
    return 1;
}
static void put_time(struct timespec t) { put((uint32_t)t.tv_sec), put((uint32_t)t.tv_nsec); }
static int put_attributes(uint32_t n) {
    struct stat s;
    if (stat(path(n, NULL), &s))
        return 0;
    put(S_ISDIR(s.st_mode) ? 2 : 1), put(s.st_mode & 0777), put(1), put(owner), put(group);
    put64((uint64_t)s.st_size), put64((uint64_t)s.st_size), put64(0), put64(volume_of(n) + 1), put64(n + 2ull);
#ifdef _WIN32
    put_time((struct timespec){s.st_atime, 0}), put_time((struct timespec){s.st_mtime, 0});
    put_time((struct timespec){s.st_mtime, 0});
#else
    put_time(s.st_atim), put_time(s.st_mtim), put_time(s.st_ctim);
#endif
    return 1;
}
static void put_after(uint32_t n) { /* a file's attributes after the work, if it is still there */
    uint8_t *yes = out;
    put(1);
    if (!put_attributes(n))
        out = yes, put(0);
}
static void put_changed(uint32_t n) { put(0), put_after(n); } /* those before the work: not told */
struct change {
    int mode;
    int64_t size;
    struct timespec t[2];
};
static struct change get_change(void) {
    struct change c = {.mode = get() ? (int)(get() & 0777) : -1};
    if (get())
        get(); /* the owner and the group are the same for all */
    if (get())
        get();
    c.size = get() ? (int64_t)get64() : -1;
    for (int i = 0; i < 2; i++) {
        uint32_t how = get();
        c.t[i].tv_sec = how == 2 ? get() : 0;
        c.t[i].tv_nsec = how == 2 ? get() : how == 1 ? UTIME_NOW : UTIME_OMIT;
    }
    return c;
}
static int apply(const char *p, const struct change *c) {
    return (c->size >= 0 && truncate(p, c->size)) || (c->mode >= 0 && chmod(p, (mode_t)c->mode)) ||
           ((c->t[0].tv_nsec != UTIME_OMIT || c->t[1].tv_nsec != UTIME_OMIT) && utimensat(AT_FDCWD, p, c->t, 0));
}
static int open_file(const char *p, int how) { /* a file only: a pipe or a device would make the server wait */
    struct stat s;
    int f = open(p, how | O_NONBLOCK | O_CLOEXEC);
    if (f >= 0 && (fstat(f, &s) || !S_ISREG(s.st_mode))) {
        close(f);
        errno = EINVAL;
        return -1;
    }
    return f;
}

/* A page of a folder's names, in the order of a number made from each: whatever is added or removed between two pages,
 * the others are given once. */
struct entry {
    uint64_t key;
    char *name;
};
static int by_key(const void *a, const void *b) {
    uint64_t x = ((const struct entry *)a)->key, y = ((const struct entry *)b)->key;
    return x < y ? -1 : x > y;
}
static uint32_t up_from(uint32_t n) { return n < VOLUMES ? n : node[n].up; }
static uint32_t read_folder(uint32_t n, uint64_t after, const uint8_t *end) {
    DIR *d = opendir(written(n, NULL, 0));
    if (!d)
        return error();
    struct entry *e = NULL;
    size_t k = 0, places = 0, i = 0;
    int out_there = 0; /* what stays out of the folder is listed too: Mac OS's own libraries look for "._name" in this list */
    for (struct dirent *x; d;) {
        if (!(x = readdir(d))) {
            closedir(d);
            d = out_there++ ? NULL : opendir(written(n, NULL, 1));
            continue;
        }
        if (out_there && (!stays_out(n, x->d_name) || !access(written(n, x->d_name, 0), F_OK)))
            continue;
        uint64_t key = 14695981039346656037u;
        for (const char *p = x->d_name; *p; p++)
            key = (key ^ (uint8_t)*p) * 1099511628211u;
        key = !strcmp(x->d_name, ".") ? 1 : !strcmp(x->d_name, "..") ? 2 : (key >> 2) + 3;
        if (key <= after)
            continue;
        if (k + 1 >= places) {
            struct entry *more = realloc(e, (places * 2 + 256) * sizeof *e);
            if (!more)
                break;
            e = more, places = places * 2 + 256;
        }
        e[k++] = (struct entry){key, strdup(x->d_name)};
        if (IN_FILES && !out_there && key > 2 && strlen(x->d_name) < 254) { /* its view */
            char view[260];
            snprintf(view, sizeof view, "._%s", x->d_name);
            if (is_view(n, view) && access(written(n, view, 0), F_OK) && in_file(written(n, x->d_name, 0))) {
                key = 14695981039346656037u;
                for (const char *p = view; *p; p++)
                    key = (key ^ (uint8_t)*p) * 1099511628211u;
                key = (key >> 2) + 3;
                if (key > after)
                    e[k++] = (struct entry){key, strdup(view)};
            }
        }
    }
    if (d)
        closedir(d);
    qsort(e, k, sizeof *e, by_key);
    put_after(n), put64(0);
    for (char name[4 * 1024]; i < k && strlen(e[i].name) < 1024; i++) {
        name_for_mac(name, e[i].name);
        if (out + strlen(name) + 40 > end)
            break;
        uint32_t it = e[i].key == 1 ? n : e[i].key == 2 ? up_from(n) : number(n, e[i].name);
        put(1), put64(it + 2ull), put_text(name), put64(e[i].key);
    }
    put(0), put(i == k);
    for (i = 0; i < k; i++)
        free(e[i].name);
    free(e);
    return 0;
}

/* A volume of the network has no Trash in Mac OS X, and the Finder never gives it an icon of its own: HIServices refuses even to
 * look for one (IOAllowedForVolume). So ours say that they are local, by one bit in the kernel's record of the volume (struct
 * mount: mnt_flag, 108 bytes before the name of its place). It is set while the kernel waits for our first answer, before anyone
 * hears of the volume. The record is known by what it says; if none is found, the volume is one of the network, as before. */
static void call_it_local(const struct volume *v) {
    uint64_t size;
    uint8_t *ram = pp_guest_ram(&size), what[1100] = "nfs";
    int found = 0;
    uint32_t nfs;
    memcpy(&nfs, what, 4);
    for (int way = 0; ram && way < 2 && !found; way++) { /* the name with its accents apart, or as it is here */
        memcpy(what + 16, "/Volumes/", 9);
        if (way)
            strcpy((char *)what + 25, v->name);
        else
            name_for_mac((char *)what + 25, v->name);
        size_t n = 25 + strlen((char *)what + 25) + 1;
        for (uint8_t *p = ram + 92; p + n <= ram + size; p += 4) {
            uint8_t *flag = p + 16 - 108; /* then the kernel's own flags, and its state: 0, neither in use for its end nor gone */
            if (*(const uint32_t *)p != nfs || memcmp(p, what, n) || ((p - ram) & 4095) < 92 || word(flag) >> 12 || word(flag + 8))
                continue;
            flag[2] |= 0x10; /* MNT_LOCAL */
            found++;
        }
    }
    if (ram && !found)
        fprintf(stderr, "folder %s: a volume of the network, its record was not found\n", v->name);
}

/* ---- the procedures: 0 and the answer's body written, or an error ------------------------------------------------------ */

static uint32_t work(uint32_t procedure) {
    char name[LONG], to[LONG];
    struct change c;
    struct statvfs v;
    struct stat s;
    char *p, *q;
    const uint8_t *bytes;
    uint32_t n, how, h = get_file();
    uint64_t at;
    ssize_t done;
    int f;
    if (h >= nodes || !node[h].name)
        return STALE;
    if (h < VOLUMES && volume[h].fresh)
        volume[h].fresh = 0, call_it_local(&volume[h]);
    switch (procedure) {
    case 1: /* attributes */
        return put_attributes(h) ? 0 : STALE;
    case 2: /* set attributes */
        c = get_change();
        if (apply(path(h, NULL), &c))
            return error();
        settle(h);
        put_changed(h);
        return 0;
    case 3: /* look up a name */
        if (!get_name(name, 0, h))
            return 22;
        if (!strcmp(name, "."))
            n = h;
        else if (!strcmp(name, ".."))
            n = up_from(h);
        else if (stat(path(h, name), &s))
            return error();
        else
            n = number(h, name);
        put_file(n), put_after(n), put_after(h);
        return 0;
    case 4: /* what may be done: read 1, look up 2, change 4, extend 8, delete 16, run 32 */
        how = get();
        p = path(h, NULL);
        if (stat(p, &s))
            return STALE;
        n = access(p, R_OK) ? 0 : 1;
        n |= access(p, W_OK) ? 0 : 4 | 8 | 16;
        n |= access(p, X_OK) ? 0 : S_ISDIR(s.st_mode) ? 2 : 32;
        put_after(h), put(how & n);
        return 0;
    case 6: { /* read */
        at = get64(), n = get();
        if ((f = open_file(path(h, NULL), O_RDONLY)) < 0)
            return error();
        put_after(h);
        uint8_t *head = out;
        done = pread(f, head + 12, n < most ? n : most, (off_t)at);
        how = done >= 0 && !fstat(f, &s) && at + (uint64_t)done >= (uint64_t)s.st_size;
        n = done < 0 ? error() : 0;
        close(f);
        if (n)
            return n;
        put((uint32_t)done), put(how), put((uint32_t)done);
        memset(out + done, 0, 3);
        out += (done + 3) & ~3;
        return 0;
    }
    case 7: /* write */
        at = get64(), get(), get();
        bytes = get_bytes(&n, MOST);
        if (short_of || (f = open_file(path(h, NULL), O_WRONLY)) < 0)
            return short_of ? 22 : error();
        for (how = 0; how < n; how += (uint32_t)done)
            if ((done = pwrite(f, bytes + how, n - how, (off_t)(at + how))) <= 0)
                break;
        how = how < n ? error() : 0;
        if (close(f) && !how)
            how = error();
        if (how)
            return how;
        settle(h);
        put_changed(h), put(n), put(2), put64(1);
        return 0;
    case 8: /* new file: 0 or the one there is, 1 only a new one, 2 the same with a number for the caller to know it by */
    case 9: /* new folder */
        if (!get_name(name, 0, h))
            return 22;
        how = procedure == 8 ? get() : 1;
        c = (struct change){-1, -1, {{0, UTIME_OMIT}, {0, UTIME_OMIT}}};
        if (how < 2)
            c = get_change();
        p = path(h, name);
        if (outside)
            make_way(p);
        if (procedure == 9)
            f = mkdir(p, 0777);
        else if ((f = open(p, O_WRONLY | O_CREAT | O_NONBLOCK | O_CLOEXEC | (how ? O_EXCL : 0), 0666)) >= 0)
            close(f);
        if (f < 0 || apply(p, &c))
            return error();
        n = number(h, name);
        put(1), put_file(n), put_after(n), put_changed(h);
        return 0;
    case 12: /* remove a file */
    case 13: /* remove a folder */
        if (!get_name(name, 0, h))
            return 22;
        p = path(h, name);
        if (procedure == 12 && outside && is_view(h, name) && !access(written(h, name + 2, 0), F_OK))
            out_of_file(written(h, name + 2, 0));
        if (procedure == 12 ? unlink(p) : rmdir(p))
            return error();
        if (procedure == 13) { /* and what stayed out of it */
            p = written(h, name, 1);
            if ((size_t)snprintf(to, sizeof to, "%s/.DS_Store", p) < sizeof to)
                unlink(to);
            rmdir(p);
        }
        forget(h, name);
        put_changed(h);
        return 0;
    case 14: /* rename */
        n = !get_name(name, 0, h);
        how = get_file();
        if (n || !get_name(to, 0, how))
            return 22;
        if (how >= nodes || !node[how].name)
            return STALE;
        if (IN_FILES && strncmp(name, "._", 2)) { /* its view is made while it is still there: Mac OS X renames it next, or, */
            char view[LONG + 2]; /* without one, removes the new name's: what the file has in itself would be lost */
            snprintf(view, sizeof view, "._%s", name);
            path(h, view);
        }
        p = path(h, name);
        n = (uint32_t)outside;
        q = n ? path(how, to) : written(how, to, 0);
        if (n && outside)
            make_way(q);
        if (rename(p, q))
            return error();
        p = written(h, name, 1); /* what stayed out of a folder goes with it */
        if (!n && !access(p, F_OK))
            q = written(how, to, 1), make_way(q), rename(p, q);
        if (h != how || strcmp(name, to))
            renamed(h, name, how, to);
        put_changed(h), put_changed(how);
        return 0;
    case 16: /* read a folder */
        at = get64(), get64();
        n = get();
        return read_folder(h, at, out + (n < 1024 ? 1024 : n < most ? n : most) - 100);
    case 18: /* room on the disk */
        if (statvfs(volume[volume_of(h)].root, &v))
            return error();
        put_after(h);
        put64((uint64_t)v.f_blocks * v.f_frsize), put64((uint64_t)v.f_bfree * v.f_frsize);
        put64((uint64_t)v.f_bavail * v.f_frsize), put64(v.f_files), put64(v.f_ffree), put64(v.f_ffree), put(0);
        return 0;
    case 19: /* sizes: of a read, of a write, of a page of names, of a file; clock step; names in one space, times settable */
        put_after(h);
        for (int i = 0; i < 2; i++)
            put(most), put(most), put(512);
        put(most < 8192 ? most : 8192), put64(INT64_MAX), put(0), put(1), put(8 | 16);
        return 0;
    case 20: /* names: links, length, too long is an error, owners fixed, capitals do not matter, but are kept */
#if defined _WIN32 || defined __APPLE__
        f = 1; /* "A" and "a" are the same file there */
#else
        f = 0;
#endif
        put_after(h), put(1), put(255), put(1), put(1), put((uint32_t)f), put(1);
        return 0;
    case 21: /* written to the disk: see the top */
        put_changed(h), put64(1);
        return 0;
    }
    return NOT_SUPPORTED; /* links and devices; a page of names with their attributes */
}
/* One call (RFC 1831): who asks, which program, which procedure. The answer goes from `out` on; 0: none. */
static int answer(void) {
    uint32_t call = get(), type = get(), n;
    get();
    uint32_t program = get(), version = get(), procedure = get(), kind = get();
    const uint8_t *who = get_bytes(&n, 400), *user = n > 8 ? who + 8 + ((word(who + 4) + 3) & ~3u) : NULL;
    static int known; /* the user who mounts the volume; when the system does it (0), the first user who comes */
    if (kind == 1 && user && word(who + 4) < 256 && user + 8 <= who + n && word(user) && (program == 100005 || !known))
        owner = word(user), group = word(user + 4), known = 1;
    get(), get_bytes(&n, 400);
    if (short_of || type)
        return 0;
    put(call), put(1), put(0), put(0), put(0);
    uint8_t *status = out;
    put(0);
    if (program != 100000 && program != 100003 && program != 100005)
        out = status, put(1); /* no such program: file locks (100021) stay inside the guest */
    else if (program == 100000 && procedure == 3) { /* the port mapper: NFS and the mount protocol are at 2049 */
        n = get();
        put(n == 100003 || n == 100005 ? 2049 : 0);
    } else if (program == 100000 ? procedure == 4 : program == 100005 && procedure == 2)
        put(0); /* an empty list */
    else if ((program == 100005 || program == 100003) && procedure && version != 3 && !(program == 100005 && procedure > 2))
        out = status, put(2), put(3), put(3); /* another version */
    else if (program == 100005 && procedure == 1) { /* mount: a volume by its name, or the first there is */
        char name[LONG], there[LONG];
        uint32_t v = 0;
        get_name(name, 1, UINT32_MAX);
        while (v < VOLUMES && (name_for_here(there, volume[v].name), !*volume[v].name || strcmp(name, there)))
            v++;
        for (n = 0; v == VOLUMES && n < VOLUMES; n++)
            v = *volume[n].name ? n : v;
        if (v < VOLUMES)
            put(0), put_file(v), put(1), put(1), volume[v].fresh = 1;
        else
            put(2);
    } else if (program == 100005 && procedure == 5) { /* what can be mounted */
        for (int i = 0; i < VOLUMES; i++)
            if (*volume[i].name) {
                char name[260];
                snprintf(name, sizeof name, "/%s", volume[i].name);
                put(1), put_text(name), put(0);
            }
        put(0);
    } else if (program == 100003 && procedure && procedure < 22) {
        uint8_t *result = out;
        put(0);
        uint32_t e = work(procedure);
        if (e) { /* an error's body: attributes that are not told, as many words as each procedure has */
            out = result, put(e);
            for (int k = "0021111222222243111112"[procedure] - '0'; k > 0; k--)
                put(0);
        }
    } else if (procedure && program != 100005)
        out = status, put(3); /* no such procedure */
    if (short_of)
        out = status, put(4);
    return 1;
}

/* ---- connections: only this program's own network may call ------------------------------------------------------------- */

static int listening = NOBODY, datagrams = NOBODY;
static uint16_t stream_port, datagram_port;
static _Atomic uint16_t ours[256]; /* the ports that the guest's connections leave from: no other program has them */
static pthread_mutex_t busy = PTHREAD_MUTEX_INITIALIZER;

static int is_ours(const struct sockaddr_in *a, int once) {
    for (int i = 0; i < 256; i++) {
        uint16_t port = a->sin_port;
        if (port && a->sin_addr.s_addr == htonl(INADDR_LOOPBACK) && (once ? atomic_compare_exchange_strong(&ours[i], &port, 0) : ours[i] == port))
            return 1;
    }
    return 0;
}
static uint32_t reply(const uint8_t *request, uint32_t n, uint8_t *to, uint32_t limit) {
    pthread_mutex_lock(&busy);
    most = limit;
    in = request, in_end = in + n, out = to, short_of = 0;
    n = answer() ? (uint32_t)(out - to) : 0;
    pthread_mutex_unlock(&busy);
    return n;
}
static int send_all(int fd, const uint8_t *p, size_t n) {
    for (ssize_t k; n; p += k, n -= (size_t)k)
        if ((k = send(fd, p, n, 0)) <= 0)
            return 0;
    return 1;
}
static void *serve(void *unused) {
    pp_thread("folders");
    static struct caller {
        int fd;
        uint32_t n;
        uint8_t *b;
    } caller[CALLERS];
    static uint8_t answer_room[ROOM + 4];
    for (int i = 0; i < CALLERS; i++)
        caller[i].fd = NOBODY;
    for (;;) {
        struct pollfd p[CALLERS + 2] = {{listening, POLLIN, 0}, {datagrams, POLLIN, 0}};
        for (int i = 0; i < CALLERS; i++)
            p[i + 2] = (struct pollfd){caller[i].fd, POLLIN, 0};
        if (poll(p, CALLERS + 2, -1) < 0 && errno != EINTR)
            return unused;
        struct sockaddr_in a = {0};
        socklen_t l = sizeof a;
        if (p[0].revents) {
            int fd = accept(listening, (struct sockaddr *)&a, &l), one = 1, i = 0;
            while (i < CALLERS && caller[i].fd != NOBODY)
                i++;
            if (fd >= 0 && (i == CALLERS || !is_ours(&a, 1) || !(caller[i].b = malloc(ROOM + 4))))
                close(fd);
            else if (fd >= 0) {
                setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
                caller[i].fd = fd, caller[i].n = 0;
            }
        }
        if (p[1].revents) {
            uint8_t b[1500];
            ssize_t n = recvfrom(datagrams, b, sizeof b, 0, (struct sockaddr *)&a, &l);
            uint32_t k = n > 0 && is_ours(&a, 0) ? reply(b, (uint32_t)n, answer_room, 1024) : 0;
            if (k)
                sendto(datagrams, answer_room, k, 0, (struct sockaddr *)&a, l);
        }
        for (int i = 0; i < CALLERS; i++) { /* a call comes after its length, whose high bit says that it is whole */
            struct caller *c = &caller[i];
            if (c->fd == NOBODY || !p[i + 2].revents)
                continue;
            ssize_t n = recv(c->fd, c->b + c->n, ROOM + 4 - c->n, 0);
            int good = n > 0;
            for (c->n += good ? (uint32_t)n : 0; good && c->n >= 4;) {
                uint32_t size = word(c->b) & 0x7fffffff, k;
                if (size > ROOM || !(c->b[0] & 0x80))
                    good = 0;
                if (!good || c->n < size + 4)
                    break;
                if ((k = reply(c->b + 4, size, answer_room + 4, MOST))) {
                    out = answer_room;
                    put(k | 0x80000000);
                    good = send_all(c->fd, answer_room, k + 4);
                }
                memmove(c->b, c->b + size + 4, c->n -= size + 4);
            }
            if (!good) {
                close(c->fd);
                free(c->b);
                c->fd = NOBODY;
            }
        }
    }
}
static int here(int type, uint16_t *port) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof a;
    int fd = socket(AF_INET, type, 0);
    if (fd >= 0 && (bind(fd, (struct sockaddr *)&a, n) || getsockname(fd, (struct sockaddr *)&a, &n) ||
                    (type == SOCK_STREAM && listen(fd, CALLERS)))) {
        close(fd);
        return -1;
    }
    *port = a.sin_port;
    return fd;
}
int pp_nfs_open(int i, const char *folder, int complete, const char *out) {
    struct stat s;
    char *full = folder ? realpath(folder, NULL) : NULL;
    int e = !folder ? 0 : !full || strlen(full) >= LONG / 2 || strlen(out) >= LONG / 4 || stat(full, &s) ? errno ? errno : ENAMETOOLONG : !S_ISDIR(s.st_mode) ? ENOTDIR : 0;
    struct volume *v = &volume[i];
    pthread_mutex_lock(&busy);
    if (!nodes) {
        learn_marks();
        while (nodes < VOLUMES)
            number(VOLUMES, "/"), chain[0] = 0, memset(chain, 0, sizeof chain);
    }
    if (!e) {
        for (uint32_t n = VOLUMES; n < nodes; n++) /* the files of the folder it was mean nothing any more */
            if (volume_of(n) == (uint32_t)i)
                free(node[n].name), node[n].name = NULL;
        memset(chain, 0, sizeof chain);
        for (uint32_t n = VOLUMES; n < nodes; n++)
            if (node[n].name)
                node[n].next = 0, *place(node[n].up, node[n].name) = n;
        *v->name = 0;
    }
    if (!e && full) {
        uint32_t h = 0;
        const char *last = strrchr(full, '/') + 1;
        for (const char *p = full; *p; p++)
            h = h * 33 ^ (uint8_t)*p;
        strcpy(v->root, strcmp(full, "/") ? full : "");
        char name[240];
        snprintf(name, sizeof name, "%s", *last ? last : "Unix");
        for (char *p = name; *p; p++)
            *p = strchr("\"\\\r\n", *p) ? '_' : *p;
        snprintf(v->out, sizeof v->out, "%s%s-%08x", out, name, h);
        v->complete = complete;
        int same = 1;
        for (int k = 0; k < VOLUMES; k++) /* two folders of the same name */
            same += k != i && !strncmp(volume[k].name, name, strlen(name)) && strchr(" ", volume[k].name[strlen(name)]);
        snprintf(v->name, sizeof v->name, same > 1 ? "%s %d" : "%s", name, same);
        char *icon = written((uint32_t)i, OF_ROOT, 1);
        make_way(icon);
        pp_companion_make(icon, 0);
        close(open(written((uint32_t)i, ".metadata_never_index", 1), O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
        FILE *about = *pp_nfs_about ? fopen(written((uint32_t)i, ABOUT, 1), "w") : NULL;
        if (about)
            fputs(pp_nfs_about, about), fclose(about), pp_companion_make(written((uint32_t)i, "._" ABOUT, 1), 1);
    }
    pthread_t t;
    if (!e && full && listening == NOBODY &&
        ((listening = here(SOCK_STREAM, &stream_port)) < 0 || (datagrams = here(SOCK_DGRAM, &datagram_port)) < 0 ||
         pthread_create(&t, NULL, serve, NULL)))
        e = errno ? errno : EIO, listening = NOBODY;
    pthread_mutex_unlock(&busy);
    free(full);
    return e;
}
void pp_nfs_name(int i, char name[256]) {
    pthread_mutex_lock(&busy);
    strcpy(name, volume[i].name);
    pthread_mutex_unlock(&busy);
}
int pp_nfs_here(int fd, struct sockaddr_in *to) {
    static unsigned next;
    struct sockaddr_in me = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof me, l = sizeof(int);
    int type = 0, one = 1;
    if (to->sin_addr.s_addr != htonl(PP_NFS_ADDRESS))
        return 0;
    if (listening == NOBODY || getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &l) || bind(fd, (struct sockaddr *)&me, n) ||
        getsockname(fd, (struct sockaddr *)&me, &n))
        return -1;
    if (type == SOCK_STREAM)
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); /* a request goes in many pieces: none waits */
    atomic_store(&ours[next++ % 256], me.sin_port);
    to->sin_addr = me.sin_addr;
    to->sin_port = type == SOCK_STREAM ? stream_port : datagram_port;
    return 0;
}
