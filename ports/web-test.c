/* SPDX-License-Identifier: GPL-2.0-or-later */
/* web-test.c - the secure web for old browsers (web.c) with a site that is not one: what is asked of it, and what the browser gets.
 * One in five of its answers comes on another thread, in pieces. */
#include "hote_web/hote_web.h"
#include "web.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static _Atomic int asked;
static char last[4096], sent[256]; /* method, address, lines; the body */
const char *pp_setting(const char *name, const char *otherwise) { return (void)name, otherwise; }
int hw_sys_ouvrir(void) { return 1; }
const char *hw_sys_nom(void) { return "a test"; }
void hw_sys_annuler(int32_t no) { (void)no; }
void hw_sys_fermer(void) {}
static void *answer(void *x) {
    HwEnvoi *e = x;
    const char *u = e->url;
    if (strstr(u, "bad."))
        hw_note_fin(e->no, HW_E_CERTIFICAT, "refused");
    else if (strstr(u, "back."))
        hw_note_reponse(e->no, 301, 0, "Location: http://back.example.invalid/page\r\n", 44), hw_note_fin(e->no, 0, "");
    else if (strstr(u, ".png"))
        hw_note_reponse(e->no, 200, 0, "Content-Type: image/png\r\nContent-Length: 20\r\n", 45), hw_note_octets(e->no, "https://un", 10), usleep(2000),
            hw_note_octets(e->no, "touched.  ", 10), hw_note_fin(e->no, 0, "");
    else {
        const char *h = "Content-Type: text/html\r\nContent-Length: 999\r\nSet-Cookie: a=b; Path=/; Secure; SameSite=None\r\nStrict-Transport-Security: max-age=9\r\nX-Is: https://site.example.invalid/x\r\n";
        hw_note_reponse(e->no, 200, 0, h, strlen(h));
        const char *b = "<html><body><a href=\"https://other.example.invalid/\">x</a></body></html>";
        for (size_t i = 0; i < strlen(b) && *e->methode != 'H'; i += 9)
            hw_note_octets(e->no, b + i, strlen(b) - i < 9 ? strlen(b) - i : 9);
        hw_note_fin(e->no, 0, "");
    }
    hw_rendre(e);
    return NULL;
}
int hw_sys_lancer(HwEnvoi *e) {
    size_t n = (size_t)snprintf(last, sizeof last, "%s %s\n", e->methode, e->url);
    for (int i = 0; i < e->nl; i++)
        n += (size_t)snprintf(last + n, sizeof last - n, "%s\n", e->ligne[i]);
    snprintf(sent, sizeof sent, "%.*s", (int)e->n, e->corps ? (char *)e->corps : "");
    pthread_t t;
    if (asked++ % 5 || pthread_create(&t, NULL, answer, e))
        answer(e);
    else
        pthread_detach(t);
    return 0;
}
static char got[65536];
static int port, wrong;
static void ask(const char *request) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    size_t n = 0;
    ssize_t r;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) || send(fd, request, strlen(request), 0) < 0)
        perror("connect"), exit(1);
    while ((r = recv(fd, got + n, sizeof got - 1 - n, 0)) > 0)
        n += (size_t)r;
    got[n] = 0;
    close(fd);
}
static void see(const char *what, int right) {
    if (!right)
        wrong++, printf("FAIL %s\n---- asked\n%s---- got\n%s\n", what, last, got);
}
#define SAFARI "User-Agent: Mozilla/5.0 (Macintosh; U; PPC Mac OS X 10_4_11; en) AppleWebKit/533.19.4 Safari/533.19.4\r\n"
int main(void) {
    port = pt_web_start();
    ask("GET /a%20b?c=\"d\" HTTP/1.1\r\nHost: site.example.invalid\r\n" SAFARI "Referer: http://site.example.invalid/\r\nCookie: k=v\r\nAccept-Encoding: gzip\r\nConnection: keep-alive\r\n\r\n");
    see("the request", strstr(last, "GET https://site.example.invalid/a%20b?c=%22d%22\n") == last && strstr(last, "Referer: https://site") && strstr(last, "Cookie: k=v\n") && !strstr(last, "gzip") && !strstr(last, "Connection"));
    see("the page", !strncmp(got, "HTTP/1.0 200", 12) && strstr(got, "href=\"http://other.example.invalid/\"") && !strstr(got, "https://") && strstr(got, "Set-Cookie: a=b; Path=/\r\n") && !strstr(got, "Strict") && !strstr(got, "999"));
    ask("GET /i.png HTTP/1.0\r\nHost: site.example.invalid\r\n" SAFARI "\r\n");
    see("a picture", strstr(got, "Content-Length: 20\r\n") && strstr(got, "\r\n\r\nhttps://untouched.  "));
    ask("POST /form HTTP/1.1\r\nHost: site.example.invalid\r\n" SAFARI "Content-Type: text/plain\r\nContent-Length: 11\r\n\r\nname=Alex&x");
    see("a form", strstr(last, "POST https://site.example.invalid/form\n") == last && !strcmp(sent, "name=Alex&x") && strstr(got, "HTTP/1.0 200") == got);
    ask("HEAD / HTTP/1.1\r\nHost: site.example.invalid\r\n" SAFARI "\r\n");
    see("HEAD", strstr(last, "HEAD ") == last && strstr(got, "HTTP/1.0 200") == got && !strstr(got, "<html>"));
    int before = asked;
    ask("GET / HTTP/1.1\r\nHost: localhost:631\r\n" SAFARI "\r\n");
    see("this computer", strstr(got, "HTTP/1.0 403") == got && asked == before);
    ask("GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n" SAFARI "\r\n");
    see("this computer's address", strstr(got, "HTTP/1.0 403") == got && asked == before);
    ask("GET / HTTP/1.1\r\nHost: site.example.invalid\r\nUser-Agent: Mozilla/5.0 (Macintosh; PPC) Goanna/6.7 PowerFox/26.4\r\n\r\n");
    see("a browser of today", strstr(got, "not known") && asked == before);
    ask("GET / HTTP/1.1\r\nHost: bad.example.invalid\r\n" SAFARI "\r\n");
    see("a bad certificate", strstr(got, "HTTP/1.0 502") == got && strstr(got, "certificate is refused") && asked == before + 1);
    ask("GET /page HTTP/1.1\r\nHost: back.example.invalid\r\n" SAFARI "\r\n");
    see("sent back without HTTPS", strstr(got, "not known") != NULL);
    ask("no request at all\r\n\r\n");
    see("no request", strstr(got, "HTTP/1.0 400") == got);
    printf("%d wrong\n", wrong);
    return wrong != 0;
}
