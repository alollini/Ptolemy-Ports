/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: Ptolemy Tools in the guest, asked through the engine's own channel (src/agent.c) as the Mac's window does:
 * the Unix folder (nfs.c) mounted at each login, and files dropped on the window copied to the desktop. One thread, which
 * sleeps between two looks. */
#include "nfs.h"
#include "tools.h"
#include <SDL.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

static char channel[104], *queue[32];
static unsigned first, last; /* files that wait: first to last - 1 */
static int wanted, mounted;  /* the volume */
static SDL_mutex *lock;
static SDL_cond *news;

static int all(int s, void *p, size_t n, int out) {
    for (ssize_t k; n; p = (char *)p + k, n -= (size_t)k)
        if ((k = out ? send(s, p, n, 0) : recv(s, p, n, 0)) <= 0)
            return 0;
    return 1;
}
/* One request: 0 how are you, 1 run this command, 2 take this file (its path, its name). What the guest said is in answer;
 * the result is the command's (0: well), -1 without one. */
static int ask(uint32_t request, const char *const *text, uint32_t n, uint32_t seconds, char answer[1024]) {
    static uint8_t b[16384];
    uint32_t h[4], at = 0;
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    struct timeval t = {.tv_sec = request == 2 ? 0 : seconds + 15}; /* a file: as long as the guest takes pieces */
    int s = socket(AF_UNIX, SOCK_STREAM, 0), result = -1;
    *answer = 0;
    if (request == 1)
        h[0] = htonl(n), memcpy(b, h, 4), at = 4;
    for (uint32_t i = 0; i < n; i++) {
        size_t k = strlen(text[i]);
        if (at + k + 4 > sizeof b)
            k = 0;
        h[0] = htonl((uint32_t)k), memcpy(b + at, h, 4), memcpy(b + at + 4, text[i], k);
        at += (uint32_t)k + 4;
    }
    memcpy(h, "PTA1", 4), h[1] = htonl(request), h[2] = htonl(at), h[3] = htonl(seconds);
    strcpy(a.sun_path, channel);
    if (s >= 0 && !setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t) && !connect(s, (struct sockaddr *)&a, sizeof a) &&
        all(s, h, 16, 1) && all(s, b, at, 1) && all(s, h, 16, 0) && !memcmp(h, "PTA1", 4)) {
        uint32_t k = ntohl(h[3]);
        if (all(s, answer, k < 1023 ? k : 1023, 0))
            answer[k < 1023 ? k : 1023] = 0, result = h[1] ? -1 : (int)ntohl(h[2]);
    }
    if (s >= 0)
        close(s);
    answer[strcspn(answer, "\r\n")] = 0;
    return result;
}
/* Mounts the volume, unless it is there; 3: the guest has no address on our network. The Finder shows it once it is asked
 * about it. */
static int mount_folder(char answer[1024]) {
    static const char *const command[] = {
            "/bin/sh", "-c",
            "V=/Volumes/" PP_NFS_NAME "; mount | grep -q '^192.0.2.1:' && exit 0; /sbin/ifconfig -a | grep -q 'inet 10.77.0.' || exit 3; "
            "mkdir -p $V && /sbin/mount_nfs -T -3 -i -o browse 192.0.2.1:/" PP_NFS_NAME " $V && "
            "osascript -e \"tell application \\\"Finder\\\" to update (POSIX file \\\"$V\\\" as alias)\""};
    return ask(1, command, 3, 30, answer);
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
static int follow(void *unused) {
    char answer[1024];
    for (int there = 0, wait = 5, told = 0;;) {
        ask(0, NULL, 0, 5, answer);
        int now = strstr(answer, "agent=registered") != NULL;
        SDL_LockMutex(lock);
        if (now && !there)
            mounted = 0, wait = 5; /* a login: volumes of the last one are gone */
        there = now;
        int mount = there && wanted && !mounted;
        char *file = first == last ? NULL : queue[first % 32];
        SDL_UnlockMutex(lock);
        if (mount) {
            int e = mount_folder(answer);
            SDL_LockMutex(lock);
            mounted = !e;
            SDL_UnlockMutex(lock);
            if (!e || told != e)
                fprintf(stderr, "Unix folder: %s\n", !e ? "on the desktop" : e == 3 ? "waits for the guest's Ethernet, to be set to DHCP" : answer);
            told = e;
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
            pp_tell("Files can be copied when Mac OS X is running with Ptolemy Tools.", 1);
            SDL_LockMutex(lock);
            for (; first != last; first++)
                free(queue[first % 32]);
            SDL_UnlockMutex(lock);
        }
        SDL_LockMutex(lock);
        if (first == last)
            SDL_CondWaitTimeout(news, lock, (Uint32)wait * 1000);
        SDL_UnlockMutex(lock);
    }
    return unused != NULL;
}
void pp_tools_start(const char *path) {
    if (strlen(path) >= sizeof channel)
        return;
    strcpy(channel, path);
    lock = SDL_CreateMutex(), news = SDL_CreateCond();
    SDL_DetachThread(SDL_CreateThread(follow, "tools", NULL));
}
void pp_tools_mount(void) {
    if (!lock)
        return;
    SDL_LockMutex(lock);
    wanted = 1, mounted = 0;
    SDL_CondSignal(news);
    SDL_UnlockMutex(lock);
}
int pp_tools_send(const char *file) {
    if (!lock || *file != '/')
        return 0;
    SDL_LockMutex(lock);
    if (last - first < 32)
        queue[last++ % 32] = strdup(file);
    SDL_CondSignal(news);
    SDL_UnlockMutex(lock);
    return 1;
}
#else /* Windows: the engine's channel is not there yet; "Connect to Server" in the Finder, nfs://192.0.2.1/Unix */
void pp_tools_start(const char *path) { (void)path; }
void pp_tools_mount(void) {}
int pp_tools_send(const char *file) { return (void)file, 0; }
#endif
