/* SPDX-License-Identifier: MIT */
/* sys.h - what secure-mail.c asks of the system. On Tiger: the kernel's own calls, no library (there is no Mac OS X kit on the Debian that
 * makes the program); elsewhere, for the tests: the C library. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef TIGER /* given by make.sh */
#define CALL(number, a, b, c, d, e)                                                                                                    \
    ({                                                                                                                                \
        register long r0 __asm__("r0") = (number), r3 __asm__("r3") = (long)(a), r4 __asm__("r4") = (long)(b), r5 __asm__("r5") = (long)(c), \
                      r6 __asm__("r6") = (long)(d), r7 __asm__("r7") = (long)(e);                                                      \
        __asm__ volatile("sc\n\tb 1f\n\tb 2f\n1:\tli 3,-1\n2:" /* an error comes back one instruction earlier */                       \
                         : "+r"(r0), "+r"(r3), "+r"(r4), "+r"(r5), "+r"(r6), "+r"(r7)                                                 \
                         :                                                                                                            \
                         : "r8", "r9", "r10", "r11", "r12", "cr0", "cr1", "cr5", "cr6", "cr7", "ctr", "xer", "lr", "memory");        \
        r3;                                                                                                                           \
    })
static long sys_read(int fd, void *b, size_t n) { return CALL(3, fd, b, n, 0, 0); }
static long sys_write(int fd, const void *b, size_t n) { return CALL(4, fd, b, n, 0, 0); }
static int sys_open(const char *path) { return (int)CALL(5, path, 0, 0, 0, 0); }
static void sys_close(int fd) { CALL(6, fd, 0, 0, 0, 0); }
static uint32_t sys_time(void) { /* the kernel gives the seconds back; its library writes them down */
    uint32_t t[2] = {0, 0};
    long r = CALL(116, t, 0, 0, 0, 0);
    return t[0] ? t[0] : (uint32_t)r;
}
static long sys_select(int n, uint32_t *set, uint32_t *to_write, long *t) { return CALL(93, n, set, to_write, 0, t); }
static int sys_reach(uint32_t ip, int port, int datagram) {
    struct {
        uint8_t size, family;
        uint16_t port;
        uint32_t ip, none[2];
    } to = {16, 2, (uint16_t)port, ip, {0, 0}};
    int fd = (int)CALL(97, 2, datagram ? 2 : 1, 0, 0, 0);
    if (fd < 0)
        return -1;
    CALL(92, fd, 4, 4, 0, 0); /* F_SETFL, O_NONBLOCK: a door that does not answer is left after 12 s, not 75 */
    if (CALL(98, fd, &to, 16, 0, 0) < 0) {
        uint32_t set[32] = {0};
        long t[2] = {12, 0};
        int32_t wrong = 1, size = 4;
        set[fd / 32] |= 1u << (fd % 32);
        if (fd >= 1024 || sys_select(fd + 1, 0, set, t) <= 0 || CALL(118, fd, 0xffff, 0x1007, &wrong, &size) < 0 || wrong) { /* SO_ERROR */
            sys_close(fd);
            return -1;
        }
    }
    CALL(92, fd, 4, 0, 0, 0);
    return fd;
}
static int sys_port(int fd) { /* the port here of a connection */
    uint8_t at[16] = {0};
    int32_t size = 16;
    CALL(32, fd, at, &size, 0, 0);
    return at[2] << 8 | at[3];
}
/* What gcc and BearSSL ask for by name. */
void *memcpy(void *to, const void *from, size_t n) {
    for (size_t i = 0; i < n; i++)
        ((volatile char *)to)[i] = ((const char *)from)[i];
    return to;
}
void *memmove(void *to, const void *from, size_t n) {
    if ((uintptr_t)to <= (uintptr_t)from)
        return memcpy(to, from, n);
    while (n--)
        ((volatile char *)to)[n] = ((const char *)from)[n];
    return to;
}
void *memset(void *to, int c, size_t n) {
    for (size_t i = 0; i < n; i++)
        ((volatile char *)to)[i] = (char)c;
    return to;
}
int memcmp(const void *a, const void *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (((const uint8_t *)a)[i] != ((const uint8_t *)b)[i])
            return ((const uint8_t *)a)[i] - ((const uint8_t *)b)[i];
    return 0;
}
size_t strnlen(const char *s, size_t most) {
    size_t n = 0;
    while (n < most && ((const volatile char *)s)[n])
        n++;
    return n;
}
size_t strlen(const char *s) { return strnlen(s, (size_t)-1); }
char *strchr(const char *s, int c) {
    for (;; s++)
        if (*s == (char)c)
            return (char *)(uintptr_t)s;
        else if (!*s)
            return 0;
}
static void sys_init(void) {}
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static long sys_read(int fd, void *b, size_t n) { return read(fd, b, n); }
static long sys_write(int fd, const void *b, size_t n) { return write(fd, b, n); }
static int sys_open(const char *path) { return open(!strncmp(path, "/etc/res", 8) && getenv("RESOLV") ? getenv("RESOLV") : path, O_RDONLY); }
static void sys_close(int fd) { close(fd); }
static uint32_t sys_time(void) { return (uint32_t)time(NULL); }
static long sys_select(int n, uint32_t *set, uint32_t *to_write, long *t) { /* to_write: of Tiger's alone */
    (void)to_write;
    fd_set s;
    struct timeval tv = {t[0], 0};
    FD_ZERO(&s);
    for (int i = 0; i < n; i++)
        if (set[i / 32] >> (i % 32) & 1)
            FD_SET(i, &s);
    long r = select(n, &s, NULL, NULL, &tv);
    for (int i = 0; i < n; i++)
        if (!FD_ISSET(i, &s))
            set[i / 32] &= ~(1u << (i % 32));
    return r;
}
static int sys_reach(uint32_t ip, int port, int datagram) {
    const char *test = getenv(datagram ? "TEST_DNS" : "TEST_PORT"); /* the tests' own servers */
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(test ? atoi(test) + (datagram ? 0 : port) : port), .sin_addr.s_addr = htonl(test ? 0x7F000001 : ip)};
    if (getenv("TEST_SHUT") && atoi(getenv("TEST_SHUT")) == port)
        return -1;
    int fd = socket(AF_INET, datagram ? SOCK_DGRAM : SOCK_STREAM, 0);
    struct timeval most = {12, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &most, sizeof most); /* of connect too, on Linux */
    if (fd >= 0 && connect(fd, (struct sockaddr *)&to, sizeof to) < 0)
        close(fd), fd = -1;
    return fd;
}
static int sys_port(int fd) {
    struct sockaddr_in at = {0};
    socklen_t size = sizeof at;
    getsockname(fd, (struct sockaddr *)&at, &size);
    return ntohs(at.sin_port);
}
static void sys_init(void) { signal(SIGPIPE, SIG_IGN); }
#endif
static int sys_random(void *b, size_t n) { /* 1: done */
    int fd = sys_open("/dev/urandom");
    long r = fd < 0 ? -1 : sys_read(fd, b, n);
    if (fd >= 0)
        sys_close(fd);
    return r == (long)n;
}
/* Waits for one or two connections (b: -1 if none): 1, a has something; 2, b; 3, both; 0, nothing in that time. */
static int sys_wait(int a, int b, int seconds) {
    uint32_t set[32] = {0};
    long t[2] = {seconds, 0};
    if (a >= 1024 || b >= 1024)
        return -1;
    set[a / 32] |= 1u << (a % 32);
    if (b >= 0)
        set[b / 32] |= 1u << (b % 32);
    if (sys_select((a > b ? a : b) + 1, set, 0, t) <= 0)
        return 0;
    return (int)(set[a / 32] >> (a % 32) & 1) | (b >= 0 ? (int)(set[b / 32] >> (b % 32) & 1) << 1 : 0);
}
