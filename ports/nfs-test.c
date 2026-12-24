/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the Unix folder's server (nfs.c), asked as Mac OS X asks it: mount, files, folders, names with accents.
 * Run by tests.sh, on Linux and for Windows. */
#include "nfs.c"
#include <sys/time.h>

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

int main(void) {
    char here_is[] = "nfs-test.XXXXXX", list[4096], path_here[600];
    static uint8_t block[MOST], back[MOST];
    struct stat s;
    uint32_t n;
    File f, d, old;
    if (!mkdtemp(here_is) || pp_nfs_open("no such folder") == 0 || pp_nfs_open(here_is))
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
    call(100005, 3, 1), name("/Unix");
    CHECK(!ask(0)), r_file(&top);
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
    CHECK(in_folder(top, list) == 4 && strstr(list, "e\xCC\x81te\xCC\x81.txt|") && strstr(list, "moved|"));
#ifdef _WIN32
    CHECK(!make(top, "a:b?", 0) && in_folder(top, list) == 5 && strstr(list, "a:b?|")); /* names that Windows refuses */
    call(100003, 3, 12), file(top), name("a:b?");
    CHECK(!ask(0));
#endif
    call(100003, 3, 12), file(top), name("moved");
    CHECK(!ask(0));
    remove(path_here), rmdir(here_is);
    return bad || puts("PASS") < 0;
}
