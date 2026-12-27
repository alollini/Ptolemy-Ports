/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the Unix folder's server (nfs.c), asked as Mac OS X asks it: mount, files, folders, names with accents.
 * Run by tests.sh, on Linux and for Windows. */
#ifdef IN_FILES /* a folder for work on a Mac, here with Linux' attributes in the place of the Mac's */
#include "nfs.h"
#include <stdio.h>
#include <string.h>
#include <sys/xattr.h>
static int in_file(const char *its) { return getxattr(its, "user.info", NULL, 0) > 0 || getxattr(its, "user.fork", NULL, 0) > 0; }
static void from_file(const char *its, const char *view) {
    static uint8_t b[8192];
    remove(view), pp_companion_make(view, 0);
    FILE *f = fopen(view, "r+b");
    memset(b, 0, sizeof b);
    if (getxattr(its, "user.info", b, 32) >= 0)
        fseek(f, 50, SEEK_SET), fwrite(b, 1, 32, f);
    long n = getxattr(its, "user.fork", b, 3000);
    uint8_t size[4] = {0, 0, (uint8_t)(n >> 8), (uint8_t)n};
    if (n > 0)
        fseek(f, 46, SEEK_SET), fwrite(size, 1, 4, f), fseek(f, 0xEE2, SEEK_SET), fwrite(b, 1, (size_t)n, f);
    fclose(f);
}
static int into_file(const char *view, const char *its) {
    static uint8_t b[8192];
    FILE *f = fopen(view, "rb");
    size_t n = fread(b, 1, sizeof b, f), k = (size_t)b[48] << 8 | b[49];
    fclose(f);
    if (setxattr(its, "user.info", b + 50, 32, 0))
        return -1;
    return n >= 0xEE2 + k && k != 286 ? setxattr(its, "user.fork", b + 0xEE2, k, 0) : 0;
}
static void out_of_file(const char *its) { removexattr(its, "user.info"), removexattr(its, "user.fork"); }
#endif
#include "nfs.c"
#include <sys/time.h>

uint8_t *pp_guest_ram(uint64_t *size) { return *size = 0, NULL; }
static int ends[2]; /* a stream and a datagram socket, as the guest's network makes them */
static uint8_t question[ROOM + 4], said[ROOM + 4];
static const uint8_t *a_end;
static int bad;
#define CHECK(x) ((x) ? 0 : (bad++, printf("FAIL line %d: %s\n", __LINE__, #x)))

static int guest_socket(int type, uint32_t to, int ours) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(2049), .sin_addr.s_addr = htonl(to)};
    int fd = socket(AF_INET, type, 0);
    struct timeval t = {5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    if (ours)
        CHECK(!pp_nfs_here(fd, &a) && a.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    else
        a.sin_port = stream_port;
    return connect(fd, (struct sockaddr *)&a, sizeof a) ? -1 : fd;
}
/* The words of a call go into a buffer of its own: the server's are its own thread's. */
static uint8_t *q;
static void w(uint32_t v) { q[0] = v >> 24, q[1] = v >> 16, q[2] = v >> 8, q[3] = v, q += 4; }
static void text(const void *p, uint32_t n) {
    w(n);
    memset(q, 0, n + 4), memcpy(q, p, n);
    q += (n + 3) & ~3u;
}
static void name(const char *s) { text(s, (uint32_t)strlen(s)); }
static void call(uint32_t program, uint32_t version, uint32_t procedure) {
    q = question + 4;
    w(7), w(0), w(2), w(program), w(version), w(procedure);
    w(1), w(24), w(0), name("mac"), w(501), w(501), w(0), w(0), w(0);
}
static int whole(int fd, uint8_t *p, size_t n) {
    for (ssize_t k; n; p += k, n -= (size_t)k)
        if ((k = recv(fd, p, n, 0)) <= 0)
            return 0;
    return 1;
}
static uint32_t r(void) { a_end += 4; return word(a_end - 4); }
static const uint8_t *r_text(uint32_t *n) {
    *n = r();
    a_end += (*n + 3) & ~3u;
    return a_end - ((*n + 3) & ~3u);
}
static uint32_t ask(int datagram) { /* the first word of the answer, or 9999 */
    uint32_t n = (uint32_t)(q - question - 4);
    if (datagram) {
        if (send(ends[1], question + 4, n, 0) != (ssize_t)n || recv(ends[1], said, ROOM, 0) < 24)
            return 9999;
        a_end = said;
    } else {
        q = question, w(n | 0x80000000);
        if (!send_all(ends[0], question, n + 4) || !whole(ends[0], said, 4) || !whole(ends[0], said + 4, word(said) & 0xffffff))
            return 9999;
        a_end = said + 4;
    }
    CHECK(r() == 7 && r() == 1 && r() == 0 && r() == 0 && r() == 0);
    return r() ? 9999 : r();
}
typedef struct { uint8_t b[8]; } File;
static File top, there;
static void file(File f) { text(f.b, 8); }
static void r_file(File *f) { uint32_t n; const uint8_t *p = r_text(&n); CHECK(n == 8); memcpy(f->b, p, 8); }
static uint32_t find(File folder, const char *s) { /* what a name stands for goes to `there` */
    call(100003, 3, 3), file(folder), name(s);
    uint32_t e = ask(0);
    if (!e)
        r_file(&there);
    return e;
}
static uint32_t make(File folder, const char *s, int is_folder) {
    call(100003, 3, is_folder ? 9 : 8), file(folder), name(s);
    if (!is_folder)
        w(1);
    w(1), w(is_folder ? 0755 : 0640), w(0), w(0), w(0), w(0), w(0);
    uint32_t e = ask(0);
    if (!e)
        CHECK(r() == 1), r_file(&there);
    return e;
}
static uint32_t put_in(File f, uint32_t at, const void *p, uint32_t n) {
    call(100003, 3, 7), file(f), w(at >> 20), w(at << 12), w(n), w(2), text(p, n); /* at: in 4 KB */
    return ask(0);
}
static uint32_t in_folder(File folder, char *list) { /* the names, one after the other, over as many pages as it takes */
    uint32_t c[2] = {0, 0}, count = 0, n, e;
    *list = 0;
    do {
        call(100003, 3, 16), file(folder), w(c[0]), w(c[1]), w(0), w(0), w(1024);
        CHECK(!(e = ask(0)));
        if (e)
            return 0;
        CHECK(r() == 1);
        a_end += 84 + 8;
        while (r()) {
            r(), r();
            const uint8_t *p = r_text(&n);
            if (count++ < 8)
                strncat(list, (const char *)p, n), strcat(list, "|");
            c[0] = r(), c[1] = r();
        }
    } while (!r());
    return count;
}

static int is_there(const char *a, const char *b, const char *c) { /* in a real folder */
    char p[900];
    struct stat s;
    snprintf(p, sizeof p, "%s/%s%s", a, b, c);
    return !stat(p, &s);
}
/* A "._" file as Mac OS X writes it: type, creator, flags; a resource fork of one resource, or its empty one. */
static uint32_t companion(File folder, const char *its, const char *type, int flags, const char *resource) {
    static uint8_t b[8192];
    uint32_t e, n = resource ? 0xEE2 + 256 + 16 + 50 : 4096;
    snprintf((char *)b, 100, "%s", "icon.tmp");
    pp_companion_make("icon.tmp", 0);
    FILE *f = fopen("icon.tmp", "rb");
    CHECK(f && fread(b, 1, 4096, f) == 4096 && !fclose(f) && !remove("icon.tmp"));
    memcpy(b + 50, type, 8), b[58] = (uint8_t)(flags >> 8), b[59] = (uint8_t)flags;
    if (resource) {
        uint8_t *k = b + 0xEE2;
        memset(k, 0, 400);
        b[48] = (uint8_t)((n - 0xEE2) >> 8), b[49] = (uint8_t)(n - 0xEE2);
        k[2] = 1, k[6] = 1, k[7] = 16, k[11] = 16, k[15] = 50; /* at 256: 16 bytes; the map, 50, after them */
        k += 256 + 16;
        k[25] = 28, k[27] = 50, memcpy(k + 30, resource, 4), k[37] = 10;
    }
    if ((e = make(folder, its, 0)))
        return e;
    return put_in(there, 0, b, n);
}

int main(void) {
    char here_is[] = "nfs-test.XXXXXX", work_is[] = "nfs-work.XXXXXX", out_is[] = "nfs-out.XXXXXX", out[600], list[4096], path_here[600];
    static uint8_t block[MOST], back[MOST];
    struct stat s;
    uint32_t n;
    File f, d, old, work_top;
    char *full = mkdtemp(out_is) ? realpath(out_is, NULL) : NULL;
    snprintf(out, sizeof out, "%s/", full ? full : "");
    if (!full || !mkdtemp(here_is) || !mkdtemp(work_is) || !pp_nfs_open(0, "no such folder", 0, out) || pp_nfs_open(0, here_is, 0, out) ||
        pp_nfs_open(1, work_is, 1, out))
        return puts("FAIL: no folder to work in"), 1;
    struct sockaddr_in elsewhere = {.sin_family = AF_INET, .sin_port = 80, .sin_addr.s_addr = htonl(0x01020304)};
    CHECK(!pp_nfs_here(-1, &elsewhere) && elsewhere.sin_port == 80);
    ends[0] = guest_socket(SOCK_STREAM, PP_NFS_ADDRESS, 1), ends[1] = guest_socket(SOCK_DGRAM, PP_NFS_ADDRESS, 1);
    int stranger = guest_socket(SOCK_STREAM, INADDR_LOOPBACK, 0); /* another program of this computer: sent away */
    CHECK(stranger < 0 || recv(stranger, said, 1, 0) <= 0);

    call(100000, 2, 3), w(100005), w(3), w(6), w(0);
    CHECK(ask(1) == 2049);
    call(100021, 4, 0);
    CHECK(ask(1) == 9999); /* no file locks */
    snprintf(list, sizeof list, "/%s", work_is);
    call(100005, 3, 1), name(list);
    CHECK(!ask(0)), r_file(&work_top);
    call(100005, 3, 1), name("/Unix"); /* no such name: the first */
    CHECK(!ask(0)), r_file(&top);
    CHECK(memcmp(&top, &work_top, 8));
    call(100005, 3, 5);
    CHECK(ask(0) == 1 && r_text(&n) && n == strlen(here_is) + 1 && r() == 0 && r() == 1 && r_text(&n) && r() == 0 && r() == 0);
    call(100003, 3, 19), file(top);
    CHECK(!ask(1) && (a_end += 88, r()) == 1024); /* a datagram stays small */

    for (n = 0; n < MOST; n++)
        block[n] = (uint8_t)(n * 7 ^ n >> 8);
    CHECK(!make(top, "e\xCC\x81te\xCC\x81.txt", 0)), f = there; /* "été.txt", the accents apart */
    snprintf(path_here, sizeof path_here, "%s/\xC3\xA9t\xC3\xA9.txt", here_is); /* in one here */
    CHECK(!stat(path_here, &s));
    CHECK(make(top, "e\xCC\x81te\xCC\x81.txt", 0) == 17); /* only a new one */
    CHECK(!put_in(f, 0, block, MOST) && !put_in(f, 2 << 20, "end", 3)); /* 8 GB further */
    call(100003, 3, 6), file(f), w(2), w(0), w(100);
    CHECK(!ask(0) && (a_end += 88, r()) == 3 && r() == 1 && r() == 3 && !memcmp(a_end, "end", 3));
    call(100003, 3, 6), file(f), w(0), w(0), w(MOST);
    CHECK(!ask(0) && (a_end += 88, r()) == MOST && r() == 0 && r() == MOST);
    memcpy(back, a_end, MOST);
    CHECK(!memcmp(back, block, MOST));
    call(100003, 3, 2), file(f), w(0), w(0), w(0), w(1), w(0), w(5), w(0), w(2), w(1000000000), w(0), w(0); /* 5 bytes, 2001 */
    CHECK(!ask(0) && !stat(path_here, &s) && s.st_size == 5 && s.st_mtime == 1000000000);

#ifndef __APPLE__
    snprintf(path_here, sizeof path_here, "%s/lisse\xCC\x81", here_is); /* a file whose accents are apart here: it came from a Mac */
    CHECK((n = (uint32_t)open(path_here, O_WRONLY | O_CREAT, 0600)) != UINT32_MAX && !close((int)n));
    CHECK(!find(top, "lisse\xCC\x81") && make(top, "lisse\xCC\x81", 0) == 17);
    call(100003, 3, 12), file(top), name("lisse\xCC\x81");
    CHECK(!ask(0) && stat(path_here, &s));
#endif

    CHECK(!make(top, "folder", 1)), d = there;
    for (n = 0; n < 300; n++) {
        snprintf(list, sizeof list, "file %u", n);
        CHECK(!make(d, list, 0));
    }
    CHECK(in_folder(d, list) == 302 && strstr(list, "..|"));
    CHECK(!find(d, "file 7")), old = there;
    call(100003, 3, 14), file(d), name("file 7"), file(top), name("moved");
    CHECK(!ask(0) && !find(top, "moved") && !memcmp(&old, &there, 8) && find(d, "file 7") == 2); /* the same file, elsewhere */
    CHECK(!find(d, "..") && !memcmp(&there, &top, 8));
    CHECK(find(top, "a/b") == 22 && find(top, "") == 22);
    call(100003, 3, 13), file(top), name("folder");
    CHECK((n = ask(0)) == 66 || n == 17); /* not empty */
    for (n = 0; n < 300; n++) {
        snprintf(list, sizeof list, "file %u", n);
        call(100003, 3, 12), file(d), name(list);
        CHECK(ask(0) == (n == 7 ? 2 : 0));
    }
    call(100003, 3, 13), file(top), name("folder");
    CHECK(!ask(0));
    call(100003, 3, 1), file(d);
    CHECK(ask(0) == STALE);
    call(100003, 3, 18), file(top);
    CHECK(!ask(0) && (a_end += 88, r() | r()));
    CHECK(in_folder(top, list) == 6 && strstr(list, "e\xCC\x81te\xCC\x81.txt|") && strstr(list, "moved|"));
    /* what Mac OS keeps beside its files */
    snprintf(out, sizeof out, "%s", volume[0].out);
    CHECK(is_there(out, "", OF_ROOT) && !find(top, "._.") && in_folder(top, list) == 6 && strstr(list, "|._.|")); /* seen by the Mac */
    CHECK(!make(top, ".VolumeIcon.icns", 0) && !is_there(here_is, "", ".VolumeIcon.icns") && is_there(out, "", ".VolumeIcon.icns"));
    CHECK(!make(top, "a.txt", 0) && !companion(top, "._a.txt", "TEXTttxt", 0x100, NULL) && !is_there(here_is, "", "._a.txt") && is_there(out, "", "._a.txt"));
    CHECK(!make(top, "a.jpg", 0) && !companion(top, "._a.jpg", "JPEG8BIM", 0x100, "ICN#") && !is_there(here_is, "", "._a.jpg") && !find(top, "._a.jpg"));
    CHECK(!make(top, "b", 0) && !companion(top, "._b", "TEXTttxt", 0x100, NULL) && is_there(here_is, "", "._b") && !is_there(out, "", "._b")); /* its only type */
    CHECK(!make(top, "c.txt", 0) && !companion(top, "._c.txt", "TEXTttxt", 0x104, NULL) && is_there(here_is, "", "._c.txt")); /* a colour */
    CHECK(!make(top, "d.jpg", 0) && !companion(top, "._d.jpg", "JPEG8BIM", 0x100, "CODE") && is_there(here_is, "", "._d.jpg"));
    call(100003, 3, 14), file(top), name("._b"), file(top), name("._e"); /* it stays where it is needed */
    CHECK(!ask(0) && is_there(here_is, "", "._e") && !is_there(here_is, "", "._b"));
    call(100003, 3, 14), file(top), name("._a.txt"), file(top), name("._f.txt");
    CHECK(!ask(0) && !is_there(here_is, "", "._f.txt") && is_there(out, "", "._f.txt"));
    CHECK(!make(top, "one", 1) && (d = there, !make(d, "two", 1)) && (d = there, !make(d, ".DS_Store", 0)) && !is_there(here_is, "one/two/", ".DS_Store"));
    CHECK(!put_in(there, 0, "abc", 3) && is_there(out, "one/two/", ".DS_Store"));
    call(100003, 3, 14), file(top), name("one"), file(top), name("three");
    CHECK(!ask(0) && is_there(out, "three/two/", ".DS_Store") && !find(d, ".DS_Store"));
    CHECK(!find(top, "three") && (d = there, 1));
    call(100003, 3, 13), file(d), name("two");
    CHECK(!ask(0) && !is_there(out, "three/", "two") && find(d, "two") == 2);
    CHECK(!make(work_top, "a.txt", 0) && !companion(work_top, "._a.txt", "TEXTttxt", 0x100, NULL) && is_there(work_is, "", "._a.txt") != IN_FILES); /* complete */
#if IN_FILES
    char its[700], info[33] = "";
    snprintf(its, sizeof its, "%s/a.txt", work_is);
    CHECK(getxattr(its, "user.info", info, 32) == 32 && !memcmp(info, "TEXTttxt", 8) && getxattr(its, "user.fork", info, 0) < 0);
    CHECK(!find(work_top, "._a.txt") && in_folder(work_top, list) >= 4 && strstr(list, "|._a.txt|"));
    CHECK(!make(work_top, "app", 0) && !companion(work_top, "._app", "APPLttxt", 0x100, "CODE"));
    call(100003, 3, 14), file(work_top), name("app"), file(work_top), name("App"); /* as Mac OS X does it: the file, then its companion */
    CHECK(!ask(0) && !find(work_top, "._app"));
    call(100003, 3, 14), file(work_top), name("._app"), file(work_top), name("._App");
    snprintf(its, sizeof its, "%s/App", work_is);
    CHECK(!ask(0) && getxattr(its, "user.fork", info, 0) == 322 && !find(work_top, "._App") && find(work_top, "._app") == 2);
    CHECK(!setxattr(its, "user.info", "APPLnew!                        ", 32, 0) && !find(work_top, "._App")); /* changed on this side */
    call(100003, 3, 6), file(there), w(0), w(50), w(8);
    CHECK(!ask(0) && (a_end += 88, r()) == 8 && (a_end += 8, !memcmp(a_end, "APPLnew!", 8)));
    call(100003, 3, 12), file(work_top), name("._App");
    CHECK(!ask(0) && !in_file(its) && find(work_top, "._App") == 2);
    snprintf(its, sizeof its, "%s/here", work_is); /* a file of this computer, renamed there before its companion was ever asked for */
    fclose(fopen(its, "w"));
    CHECK(!setxattr(its, "user.fork", "a fork of its own, 46 bytes at least, as any fork", 49, 0));
    call(100003, 3, 14), file(work_top), name("here"), file(work_top), name("Here");
    CHECK(!ask(0) && !find(work_top, "._here")); /* otherwise Mac OS X removes "._Here" */
#endif
    CHECK(!make(work_top, ".DS_Store", 0) && is_there(work_is, "", ".DS_Store") && !make(work_top, "._.VolumeIcon.icns", 0) && !is_there(work_is, "", "._.VolumeIcon.icns"));
    f = there, old = d;
    CHECK(!find(work_top, "a.txt") && (d = there, !pp_nfs_open(1, NULL, 0, out)));
    call(100003, 3, 1), file(d);
    CHECK(ask(0) == STALE && !find(top, "three") && !memcmp(&there, &old, 8)); /* one folder changes, the other stays */
    snprintf(out, sizeof out, "%s/", full), free(full);
    strcpy(pp_nfs_about, "Ptolemy-Ports, a test"); /* what a program of the Mac reads to know where it is */
    CHECK(!pp_nfs_open(1, here_is, 0, out) && !strcmp(volume[1].name + strlen(here_is), " 2"));
    CHECK(!find(work_top, "._" ABOUT) && !find(work_top, ABOUT) && !is_there(here_is, "", ABOUT));
    call(100003, 3, 6), file(there), w(0), w(0), w(100);
    CHECK(!ask(0) && (a_end += 88, r()) == 21 && r() == 1 && r() == 21 && !memcmp(a_end, "Ptolemy-Ports, a test", 21));
    /* "._" files that serve nothing any more: SSS's test_tidy. "._e" is alone, "._a.jpg" says nothing, "._c.txt" has a colour */
    char from[700];
    int gone;
    const long long day = 86400;
    CHECK(chdir(here_is) == 0 && !mkdir("in", 0777) && !mkdir(".hidden", 0777));
    snprintf(from, sizeof from, "%s/._a.jpg", volume[0].out);
    CHECK(!rename(from, "._a.jpg") && (pp_companion_make("in/._e", 1), pp_companion_make(".hidden/._e", 1), 1));
    FILE *text = fopen("._text", "w");
    fputs("a file of somebody's, not a companion", text), fclose(text);
    CHECK(!pp_companion_tidy(".", 0, day * 6, &gone) && !gone && is_there(".", "", "._a.jpg")); /* a complete folder keeps all */
    CHECK(!pp_companion_tidy(".", 1, 0, &gone) && gone == 1 && !is_there(".", "", "._a.jpg") && is_there(".", "", "._e") && !is_there(".", "", ".macos"));
    CHECK(pp_companion_tidy(".", 1, day * 8, &gone) == 2 && !gone && is_there(".macos/", "Lost companions/", "e.appledouble") && is_there(".macos/", "Lost companions/", "e 2.appledouble"));
    CHECK(!is_there(".", "", "._e") && !is_there("in/", "", "._e") && is_there(".hidden/", "", "._e") && is_there(".", "", "._text") && is_there(".", "", "._c.txt") && is_there(".", "", "._d.jpg"));
    CHECK(!pp_companion_tidy("nowhere", 1, day * 8, &gone) && !gone && chdir("..") == 0);
#ifdef _WIN32
    CHECK(!make(top, "a:b?", 0) && in_folder(top, list) > 5 && !find(top, "a:b?")); /* names that Windows refuses */
    call(100003, 3, 12), file(top), name("a:b?");
    CHECK(!ask(0));
#endif
    call(100003, 3, 12), file(top), name("moved");
    CHECK(!ask(0));
    snprintf(list, sizeof list, "rm -rf '%s' '%s' '%s'", here_is, out_is, work_is);
    n = (uint32_t)system(list);
    return bad || puts("PASS") < 0;
}
