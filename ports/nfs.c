/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the Unix folder. A folder of this computer that Mac OS X shows as a volume (setting "extfs", as in
 * ShapeShiftShaver and Basilisk II). Mac OS X can mount an NFS volume without anything added to it: here is a small NFS
 * version 3 server (RFC 1813) for this guest alone, with the little that its mount command asks first (the port mapper,
 * RFC 1833, and the mount protocol, RFC 1813 appendix I). The guest calls 192.0.2.1; net.c leads it here.
 *
 * Every request opens the file, works and closes it, so the folder may change at any time (Dropbox, another program).
 * What Mac OS keeps beside a file's contents (resource fork, type, colour) it writes itself in "._name" files.
 * A write is answered once this computer's system has it, as for any program here: the guest never waits for the disk. */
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

enum { MOST = 65536, ROOM = MOST + 2048, LONG = 4096, CALLERS = 8, NOBODY = -1 };
enum { STALE = 70, NOT_SUPPORTED = 10004 };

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
#ifdef _WIN32 /* characters that a name cannot have there: the ones macOS itself writes on such disks instead (SFM) */
static const char refused[] = "\"*:<>?\\|";
#endif
/* A name of this computer as Mac OS X writes it; to: four times its room. */
static void name_for_mac(char *to, const char *name) {
    while (*name) {
        uint32_t c = letter(&name);
#ifdef _WIN32
        if (c >= 0xF020 && c < 0xF028)
            c = (uint8_t)refused[c - 0xF020];
#endif
        to = write_apart(to, c);
    }
    *to = 0;
}
static void name_for_here(char *to, const char *name) {
    char *last = NULL; /* where the last letter began: a mark may join it */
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
        if (no)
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
static uint32_t nodes, room, chain[4096]; /* 0 is the folder itself, and the end of a chain */
static uint32_t era;                  /* counts the folders shown: the numbers of the last one mean nothing any more */
static char root[LONG];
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
/* The path of a file, or of a name in a folder, written from its end; "" (no file) for one that is gone. Two can be in use. */
static const char *path(uint32_t n, const char *name) {
    static char text[2][LONG];
    static int turn;
    char *b = text[turn ^= 1], *p = b + LONG - 1;
    size_t k = strlen(root);
    *p = 0;
    while (name || n) {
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
    return n == 8 && (word(p) == era || !word(p + 4)) ? word(p + 4) : UINT32_MAX;
}
static void put_file(uint32_t n) { put(8), put(era), put(n); }
static int get_name(char *to) { /* 0: a name that no file can have */
    char name[1024];
    uint32_t n;
    const uint8_t *p = get_bytes(&n, sizeof name - 1);
    memcpy(name, p, n);
    name[n] = 0;
    name_for_here(to, name);
    return n && strlen(name) == n && !strchr(name, '/');
}
static void put_time(struct timespec t) { put((uint32_t)t.tv_sec), put((uint32_t)t.tv_nsec); }
#ifdef __APPLE__
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec
#endif
static int put_attributes(uint32_t n) {
    struct stat s;
    if (stat(path(n, NULL), &s))
        return 0;
    put(S_ISDIR(s.st_mode) ? 2 : 1), put(s.st_mode & 0777), put(1), put(owner), put(group);
    put64((uint64_t)s.st_size), put64((uint64_t)s.st_size), put64(0), put64(1), put64(n + 2ull);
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
static uint32_t read_folder(uint32_t n, uint64_t after, const uint8_t *end) {
    DIR *d = opendir(path(n, NULL));
    if (!d)
        return error();
    struct entry *e = NULL;
    size_t k = 0, places = 0, i = 0;
    for (struct dirent *x; (x = readdir(d));) {
        uint64_t key = 14695981039346656037u;
        for (const char *p = x->d_name; *p; p++)
            key = (key ^ (uint8_t)*p) * 1099511628211u;
        key = !strcmp(x->d_name, ".") ? 1 : !strcmp(x->d_name, "..") ? 2 : (key >> 2) + 3;
        if (key <= after)
            continue;
        if (k == places) {
            struct entry *more = realloc(e, (places * 2 + 256) * sizeof *e);
            if (!more)
                break;
            e = more, places = places * 2 + 256;
        }
        e[k++] = (struct entry){key, strdup(x->d_name)};
    }
    closedir(d);
    qsort(e, k, sizeof *e, by_key);
    put_after(n), put64(0);
    for (char name[4 * 1024]; i < k && strlen(e[i].name) < 1024; i++) {
        name_for_mac(name, e[i].name);
        if (out + strlen(name) + 40 > end)
            break;
        uint32_t it = e[i].key == 1 ? n : e[i].key == 2 ? node[n].up : number(n, e[i].name);
        put(1), put64(it + 2ull), put_text(name), put64(e[i].key);
    }
    put(0), put(i == k);
    for (i = 0; i < k; i++)
        free(e[i].name);
    free(e);
    return 0;
}

/* ---- the procedures: 0 and the answer's body written, or an error ------------------------------------------------------ */

static uint32_t work(uint32_t procedure) {
    char name[LONG], to[LONG];
    struct change c;
    struct statvfs v;
    struct stat s;
    const char *p, *q;
    const uint8_t *bytes;
    uint32_t n, how, h = get_file();
    uint64_t at;
    ssize_t done;
    int f;
    if (h >= nodes || (h && !node[h].name))
        return STALE;
    switch (procedure) {
    case 1: /* attributes */
        return put_attributes(h) ? 0 : STALE;
    case 2: /* set attributes */
        c = get_change();
        if (apply(path(h, NULL), &c))
            return error();
        put_changed(h);
        return 0;
    case 3: /* look up a name */
        if (!get_name(name))
            return 22;
        if (!strcmp(name, "."))
            n = h;
        else if (!strcmp(name, ".."))
            n = node[h].up;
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
        put_changed(h), put(n), put(2), put64(1);
        return 0;
    case 8: /* new file: 0 or the one there is, 1 only a new one, 2 the same with a number for the caller to know it by */
    case 9: /* new folder */
        if (!get_name(name))
            return 22;
        how = procedure == 8 ? get() : 1;
        c = (struct change){-1, -1, {{0, UTIME_OMIT}, {0, UTIME_OMIT}}};
        if (how < 2)
            c = get_change();
        p = path(h, name);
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
        if (!get_name(name))
            return 22;
        if (procedure == 12 ? unlink(path(h, name)) : rmdir(path(h, name)))
            return error();
        forget(h, name);
        put_changed(h);
        return 0;
    case 14: /* rename */
        n = !get_name(name);
        how = get_file();
        if (n || !get_name(to))
            return 22;
        if (how >= nodes || (how && !node[how].name))
            return STALE;
        p = path(h, name), q = path(how, to);
        if (rename(p, q))
            return error();
        if (h != how || strcmp(name, to))
            renamed(h, name, how, to);
        put_changed(h), put_changed(how);
        return 0;
    case 16: /* read a folder */
        at = get64(), get64();
        n = get();
        return read_folder(h, at, out + (n < 1024 ? 1024 : n < most ? n : most) - 100);
    case 18: /* room on the disk */
        if (statvfs(root, &v))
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
    else if (program == 100005 && procedure == 1) /* mount */
        put(0), put_file(0), put(1), put(1);
    else if (program == 100005 && procedure == 5) /* what can be mounted */
        put(1), put_text("/" PP_NFS_NAME), put(0), put(0);
    else if (program == 100003 && procedure && procedure < 22) {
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
int pp_nfs_open(const char *folder) {
    struct stat s;
    char *full = realpath(folder, NULL);
    int e = !full || strlen(full) >= LONG / 2 || stat(full, &s) ? errno ? errno : ENAMETOOLONG : !S_ISDIR(s.st_mode) ? ENOTDIR : 0;
    pthread_mutex_lock(&busy);
    if (!e) {
        learn_marks();
        while (nodes)
            free(node[--nodes].name);
        era++;
        number(0, "/"); /* the folder itself */
        memset(chain, 0, sizeof chain);
        strcpy(root, strcmp(full, "/") ? full : "");
    }
    pthread_t t;
    if (!e && listening == NOBODY &&
        ((listening = here(SOCK_STREAM, &stream_port)) < 0 || (datagrams = here(SOCK_DGRAM, &datagram_port)) < 0 ||
         pthread_create(&t, NULL, serve, NULL)))
        e = errno ? errno : EIO, listening = NOBODY;
    pthread_mutex_unlock(&busy);
    free(full);
    return e;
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
