/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the secure web for the guest's old browsers (setting "webgate"). Tiger's Safari stops at TLS 1.0, which today's
 * sites refuse. As upstream does on a Mac (src/web_macos.m, whose rules these are, with its src/web.c for the pages): the guest's
 * plain connections to port 80 come here (net_user.c), this computer fetches the same address over HTTPS, its own certificates
 * checked, and https:// becomes http:// in what goes back, so that the next click comes here too. The HTTPS itself is Plume's
 * module (hote_web/, from classic-mac-tools, MIT): libcurl on Linux, WinHTTP on Windows, the Mac's own on a Mac.
 *   Not touched: port 443, and browsers that are of today (PowerFox, TenFourFox): their connections pass as they are.
 *   Plain HTTP only where there is no HTTPS: the local network, or a site that never answered on 443. A bad certificate is said,
 *   never passed over. */
#include "hote_web/hote_web.h"
#include "settings.h"
#include "web.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

enum { LINKS = 64, WHOLE_MAX = 64 << 20, AHEAD_MAX = 32 << 20 };
typedef struct {
    int fd, status, answered, ended, code, users;
    int32_t no;
    char *head, why[160]; /* the site's header lines */
    size_t head_n;
    uint8_t *data; /* what has come and is not sent yet: from "at" to "n" */
    size_t at, n, room;
    pthread_cond_t news;
} Link;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t free_place = PTHREAD_COND_INITIALIZER;
static Link *links[LINKS];

/* ---- what the module says, on its thread: a request is known by its number only */
static Link *found(int32_t no) { /* locked; to give back with done_with() */
    for (int i = 0; i < LINKS; i++)
        if (links[i] && links[i]->no == no)
            return links[i]->users++, links[i];
    return NULL;
}
static void done_with(Link *l) {
    l->users--;
    pthread_cond_broadcast(&l->news);
}
void hw_note_etape(int32_t no, int step) { (void)no, (void)step; }
int hw_note_reponse(int32_t no, int status, int undone, const char *lines, size_t n) {
    (void)undone;
    pthread_mutex_lock(&lock);
    Link *l = found(no);
    if (l && (l->head = malloc(n + 1))) {
        memcpy(l->head, lines, n), l->head[l->head_n = n] = 0;
        l->status = status, l->answered = 1;
    }
    if (l)
        done_with(l);
    pthread_mutex_unlock(&lock);
    return l ? 0 : -1;
}
int hw_note_octets(int32_t no, const void *p, size_t n) {
    pthread_mutex_lock(&lock);
    Link *l = found(no);
    int r = l ? 0 : -1;
    while (l && l->fd >= 0 && l->n - l->at > AHEAD_MAX + WHOLE_MAX) /* a guest slower than the network */
        pthread_cond_wait(&l->news, &lock);
    if (l && l->fd >= 0) {
        if (l->at && l->at == l->n)
            l->at = l->n = 0;
        if (l->n + n > l->room) {
            size_t room = (l->n + n) * 2;
            uint8_t *more = realloc(l->data, room);
            if (more)
                l->data = more, l->room = room;
            else
                r = -1;
        }
        if (!r)
            memcpy(l->data + l->n, p, n), l->n += n;
    } else
        r = -1;
    if (l)
        done_with(l);
    pthread_mutex_unlock(&lock);
    return r;
}
void hw_note_fin(int32_t no, int code, const char *why) {
    pthread_mutex_lock(&lock);
    Link *l = found(no);
    if (l) {
        l->code = code, l->ended = 1;
        snprintf(l->why, sizeof l->why, "%s", why ? why : "");
        done_with(l);
    }
    pthread_mutex_unlock(&lock);
}
void hw_rendre(HwEnvoi *e) { /* a password may have passed there */
    if (!e)
        return;
    for (int i = 0; i < e->nl; i++)
        memset(e->ligne[i], 0, strlen(e->ligne[i])), free(e->ligne[i]);
    if (e->corps)
        memset(e->corps, 0, e->n);
    free(e->corps), free(e->ligne), free(e->url), free(e);
}

/* ---- the guest's side */
static int send_all(int fd, const void *p, size_t n) {
    for (const char *b = p; n;) {
        ssize_t w = send(fd, b, n, MSG_NOSIGNAL);
        if (w < 0 && errno == EINTR)
            continue;
        if (w <= 0)
            return 0;
        b += w, n -= (size_t)w;
    }
    return 1;
}
static void say(int fd, int code, const char *host, const char *text) {
    char body[1024], head[256], name[256];
    size_t k = 0;
    for (; *host && k < sizeof name - 1; host++) /* it comes from the guest */
        name[k++] = strchr("<>&\"", *host) ? '?' : *host;
    name[k] = 0;
    int n = snprintf(body, sizeof body, "<html><head><title>Ptolemy-Ports</title></head><body><h3>%s</h3><p>%s</p></body></html>\n", name, text);
    int h = snprintf(head, sizeof head, "HTTP/1.0 %d Error\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", code, n);
    (void)(send_all(fd, head, (size_t)h) && send_all(fd, body, (size_t)n));
}
static const char *const names_of_today[] = {"PowerFox", "TenFourFox", "Goanna/", "Basilisk/", "PaleMoon/", "Plume", "curl/", "Wget/", NULL};
static int of_today(const char *agent) {
    static const struct {
        const char *name;
        int from;
    } engine[] = {{"Firefox/", 45}, {"Chrome/", 60}, {"AppleWebKit/", 600}, {NULL, 0}};
    if (!agent)
        return 0;
    for (int i = 0; names_of_today[i]; i++)
        if (strstr(agent, names_of_today[i]))
            return 1;
    for (int i = 0; engine[i].name; i++) {
        const char *at = strstr(agent, engine[i].name);
        if (at && atoi(at + strlen(engine[i].name)) >= engine[i].from)
            return 1;
    }
    return 0;
}
/* 1: this computer itself, never reached from the guest; 2: the local network, where nobody has a certificate */
static int near_by(const char *host) {
    struct in_addr a;
    if (*host == '[' || !strcasecmp(host, "localhost") || !*host)
        return 1;
    if (inet_pton(AF_INET, host, &a) == 1) {
        uint32_t ip = ntohl(a.s_addr);
        if (ip >> 24 == 127 || !(ip >> 24))
            return 1;
        return ip >> 24 == 10 || ip >> 20 == 0xac1 || ip >> 16 == 0xc0a8 || ip >> 16 == 0xa9fe ? 2 : 0;
    }
    size_t n = strlen(host);
    return !strchr(host, '.') || (n > 6 && !strcasecmp(host + n - 6, ".local")) || (n > 4 && !strcasecmp(host + n - 4, ".lan")) ? 2 : 0;
}
/* As if this program were not there: to the site's own port, both ways, until both have finished. */
static void pass(int fd, const char *host, const char *port, const char *first, size_t n) {
    struct addrinfo ask = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *to = NULL;
    if (getaddrinfo(host, port, &ask, &to) || !to) {
        say(fd, 502, host, "This name is not known.");
        return;
    }
    struct sockaddr_in a = *(struct sockaddr_in *)to->ai_addr;
    freeaddrinfo(to);
    int out = ntohl(a.sin_addr.s_addr) >> 24 == 127 ? -1 : socket(AF_INET, SOCK_STREAM, 0);
    if (out < 0 || connect(out, (struct sockaddr *)&a, sizeof a) || !send_all(out, first, n))
        say(fd, 502, host, "No answer.");
    else
        for (int open = 3; open;) {
            char b[16384];
            struct pollfd p[2] = {{.fd = open & 1 ? fd : -1, .events = POLLIN}, {.fd = open & 2 ? out : -1, .events = POLLIN}};
            if (poll(p, 2, 300000) <= 0)
                break;
            for (int i = 0; i < 2; i++)
                if (p[i].revents) {
                    ssize_t r = recv(i ? out : fd, b, sizeof b, 0);
                    if (r <= 0)
                        open &= ~(1 << i), shutdown(i ? fd : out, SHUT_WR);
                    else if (!send_all(i ? fd : out, b, (size_t)r))
                        open = 0;
                }
        }
    if (out >= 0)
        close(out);
}

/* ---- one request */
static int listed(const char *name, const char *const *list) {
    for (; *list; list++)
        if (!strcasecmp(name, *list))
            return 1;
    return 0;
}
static HwEnvoi *request(const PtWebRequest *q, const char *scheme, const char *host, const char *path, const uint8_t *body, size_t n) {
    static const char *const ours[] = {"Host", "Connection", "Proxy-Connection", "Keep-Alive", "Proxy-Authorization", "TE", "Trailer",
                                       "Transfer-Encoding", "Upgrade", "Content-Length", "Accept-Encoding", "Expect", NULL};
    HwEnvoi *e = calloc(1, sizeof *e);
    if (!e)
        return NULL;
    e->methode = q->method[0] == 'H' ? "HEAD" : q->method[0] == 'P' ? "POST" : "GET";
    size_t k = (size_t)sprintf(e->url = malloc(strlen(scheme) + strlen(host) + 3 * strlen(path) + 8), "%s://%s", scheme, host);
    for (const char *p = path; *p && *p != '#'; p++) /* what an old browser leaves as it is */
        k += (size_t)sprintf(e->url + k, *p <= ' ' || (unsigned char)*p > 126 || strchr("\"<>\\^`{|}", *p) ? "%%%02X" : "%c", (unsigned char)*p);
    e->ligne = calloc(q->headers + 1, sizeof *e->ligne);
    for (unsigned i = 0; i < q->headers; i++) {
        const char *v = q->value[i], *up = "";
        if (listed(q->name[i], ours))
            continue;
        if ((!strcasecmp(q->name[i], "Referer") || !strcasecmp(q->name[i], "Origin")) && !strncmp(v, "http://", 7) && scheme[4] == 's')
            up = "https://", v += 7;
        char *line = malloc(strlen(q->name[i]) + strlen(v) + 12);
        sprintf(line, "%s: %s%s", q->name[i], up, v);
        e->ligne[e->nl++] = line;
    }
    if (n && (e->corps = malloc(n)))
        memcpy(e->corps, body, e->n = n);
    return e;
}
static int launch(Link *l, HwEnvoi *e) { /* 1: the site has answered; 0: it has not, l->code says why */
    static int32_t number;
    pthread_mutex_lock(&lock);
    free(l->head);
    l->head = NULL, l->head_n = l->at = l->n = 0, l->status = l->answered = l->ended = l->code = 0;
    e->no = l->no = number = (number + 1) & 0x3fffffff;
    pthread_mutex_unlock(&lock);
    int r = hw_sys_lancer(e);
    if (r)
        hw_rendre(e), l->code = r;
    pthread_mutex_lock(&lock);
    while (!r && !l->answered && !l->ended)
        pthread_cond_wait(&l->news, &lock);
    pthread_mutex_unlock(&lock);
    return l->answered;
}
static const char *value_of(const char *head, const char *name) { /* from its first letter to the end of its line */
    size_t n = strlen(name);
    for (const char *p = head; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (!strncasecmp(p, name, n) && p[n] == ':')
            return p + n + 1 + strspn(p + n + 1, " \t");
    return NULL;
}
static int contains(const char *line, const char *what) { /* within this line */
    size_t n = strlen(what);
    for (; line && *line && *line != '\r' && *line != '\n'; line++)
        if (!strncasecmp(line, what, n))
            return 1;
    return 0;
}
/* The site's header lines, for a browser of 2005: HTTP/1.0, no line that would send it to port 443, cookies for http://. */
static int send_head(Link *l, long long length) {
    static const char *const not_for_it[] = {"Content-Encoding", "Content-Length", "Transfer-Encoding", "Connection", "Keep-Alive", "Alt-Svc",
        "Strict-Transport-Security", "Content-Security-Policy", "Content-Security-Policy-Report-Only", "Public-Key-Pins", "Expect-CT", "Upgrade", NULL};
    static const char *const cookie_words[] = {"secure", "samesite", "partitioned", "priority", NULL};
    char *out = malloc(l->head_n + 512), name[64];
    if (!out)
        return 0;
    size_t k = (size_t)sprintf(out, "HTTP/1.0 %d %s\r\n", l->status == 308 ? 301 : l->status == 307 ? 302 : l->status, l->status < 400 ? "OK" : "Error");
    for (char *p = l->head; *p;) {
        char *end = p + strcspn(p, "\r\n"), *next = end + strspn(end, "\r\n"), *colon = memchr(p, ':', (size_t)(end - p));
        if (colon && (size_t)(colon - p) < sizeof name) {
            memcpy(name, p, (size_t)(colon - p)), name[colon - p] = 0;
            if (!strcasecmp(name, "Set-Cookie")) {
                for (char *part = p, *stop; part < end; part = stop + 1) {
                    stop = memchr(part, ';', (size_t)(end - part));
                    stop = stop ? stop : end;
                    char word[16] = "";
                    char *w = part + strspn(part, " \t");
                    size_t wn = strcspn(w, "=; \t\r\n");
                    snprintf(word, sizeof word, "%.*s", wn < sizeof word ? (int)wn : 0, w);
                    if (part == p || !listed(word, cookie_words))
                        k += (size_t)sprintf(out + k, "%s%.*s", part == p ? "" : ";", (int)(stop - part), part);
                }
                k += (size_t)sprintf(out + k, "\r\n");
            } else if (!listed(name, not_for_it)) {
                size_t from = k;
                k += (size_t)sprintf(out + k, "%.*s\r\n", (int)(end - p), p);
                k = from + pt_web_downgrade((uint8_t *)out + from, k - from);
            }
        }
        p = next;
    }
    if (length >= 0)
        k += (size_t)sprintf(out + k, "Content-Length: %lld\r\n", length);
    k += (size_t)sprintf(out + k, "Connection: close\r\n\r\n");
    int ok = send_all(l->fd, out, k);
    free(out);
    return ok;
}
static int to_rewrite(const char *type, const char *path) { /* upstream's list; Software Update's catalogues have their links too */
    static const char *const in[] = {"text/", "javascript", "json", "xml", "plist", NULL};
    for (int i = 0; in[i]; i++)
        if (contains(type, in[i]))
            return 1;
    size_t n = strcspn(path, "?#");
    for (const char *const *e = (const char *const[]){".sucatalog", ".dist", ".smd", ".plist", NULL}; *e; e++)
        if (n > strlen(*e) && !strncasecmp(path + n - strlen(*e), *e, strlen(*e)))
            return 1;
    return 0;
}
static int secure_before(const char *host, int now) { /* a site once seen with HTTPS is never asked without it (this session) */
    static uint8_t seen[8192];
    uint32_t h = 2166136261u;
    for (; *host; host++)
        h = (h ^ (uint8_t)(*host | 32)) * 16777619u;
    if (now)
        seen[h >> 16 & 8191] |= 1u << (h & 7);
    return seen[h >> 16 & 8191] >> (h & 7) & 1;
}
static void serve(Link *l) {
    char *head = malloc(PT_WEB_HEAD + 1), *blank = NULL;
    size_t n = 0, end;
    while (head && !blank && n < PT_WEB_HEAD) {
        ssize_t r = recv(l->fd, head + n, PT_WEB_HEAD - n, 0);
        if (r <= 0)
            break;
        head[n += (size_t)r] = 0;
        blank = strstr(head, "\r\n\r\n");
    }
    char *whole = blank ? malloc(n) : NULL, host[256] = "", *port;
    uint8_t *body = NULL;
    PtWebRequest q;
    if (!whole)
        goto out;
    memcpy(whole, head, n); /* pt_web_parse cuts it in place */
    end = (size_t)(blank - head) + 4;
    if (pt_web_parse(head, end, &q)) {
        say(l->fd, 400, "Ptolemy-Ports", "This request could not be read.");
        goto out;
    }
    const char *path = q.target, *h = pt_web_header(&q, "Host");
    if (!strncasecmp(path, "http://", 7)) {
        size_t k = strcspn(path + 7, "/?");
        snprintf(host, sizeof host, "%.*s", (int)k, path + 7), path += 7 + k;
    } else if (h)
        snprintf(host, sizeof host, "%s", h);
    if ((port = strrchr(host, ':')))
        *port++ = 0;
    if (*path != '/')
        path = "/";
    int near = near_by(host), post = !strcmp(q.method, "POST");
    if (near == 1 || strpbrk(host, " \t@/\\%")) {
        say(l->fd, 403, host, "This address is the computer that runs Ptolemy-Ports: it is not reachable from here.");
        goto out;
    }
    const char *te = pt_web_header(&q, "Transfer-Encoding"), *cl = pt_web_header(&q, "Content-Length"), *agent = pt_web_header(&q, "User-Agent");
    if (near || of_today(agent) || te || (!post && strcmp(q.method, "GET") && strcmp(q.method, "HEAD"))) {
        pass(l->fd, host, port ? port : "80", whole, n);
        goto out;
    }
    size_t want = cl ? strtoul(cl, NULL, 10) : 0, have = n - end < want ? n - end : want;
    if (want > WHOLE_MAX) {
        say(l->fd, 413, host, "This is too large to be sent from here.");
        goto out;
    }
    if (want && (body = malloc(want))) {
        memcpy(body, whole + end, have);
        while (have < want) {
            ssize_t r = recv(l->fd, body + have, want - have, 0);
            if (r <= 0)
                goto out;
            have += (size_t)r;
        }
    }
    HwEnvoi *e = request(&q, "https", host, path, body, want);
    if (e && launch(l, e))
        secure_before(host, 1);
    else if ((l->code == HW_E_LIAISON || l->code == HW_E_SILENCE || l->code == HW_E_CHIFFRE) && !secure_before(host, 0)) { /* no HTTPS there */
        pass(l->fd, host, "80", whole, n);
        goto out;
    }
    if (!l->answered) {
        say(l->fd, 502, host, l->code == HW_E_CERTIFICAT ? "This site's certificate is refused by this computer: the connection was not made."
                              : l->code == HW_E_NOM      ? "This name is not known."
                                                         : "This site does not answer.");
        goto out;
    }
    const char *to = l->status / 100 == 3 ? value_of(l->head, "Location") : NULL;
    size_t hn = strlen(host), pn = strlen(path);
    if (to && !post && !strncasecmp(to, "http://", 7) && !strncasecmp(to + 7, host, hn) && !strncmp(to + 7 + hn, path, pn) && strchr("\r\n", to[7 + hn + pn])) {
        hw_sys_annuler(l->no); /* a site that sends HTTPS back to the same page without it: it would turn round for ever */
        pass(l->fd, host, "80", whole, n);
        goto out;
    }
    const char *type = value_of(l->head, "Content-Type"), *length = value_of(l->head, "Content-Length");
    int rewrite = q.method[0] != 'H' && to_rewrite(type, path);
    if (!rewrite && !send_head(l, length && !value_of(l->head, "Content-Encoding") ? atoll(length) : -1))
        goto cancel;
    for (int ended = 0; !ended;) {
        uint8_t *b = NULL;
        size_t k = 0;
        pthread_mutex_lock(&lock);
        while (!l->ended && (rewrite ? l->n < WHOLE_MAX : l->at == l->n))
            pthread_cond_wait(&l->news, &lock);
        ended = l->ended;
        if (!rewrite && l->n > l->at) /* what is there is this thread's now; the module goes on with an empty one */
            b = l->data, k = l->n, end = l->at, l->data = NULL, l->at = l->n = l->room = 0;
        pthread_cond_broadcast(&l->news);
        pthread_mutex_unlock(&lock);
        if (rewrite && !ended) { /* too large to rewrite: as it is */
            rewrite = 0;
            if (!send_head(l, -1))
                goto cancel;
        }
        int ok = !k || send_all(l->fd, b + end, k - end);
        free(b);
        if (!ok)
            goto cancel;
    }
    if (rewrite) {
        size_t k = l->n >= 6 && !memcmp(l->data, "bplist", 6) ? l->n : l->n ? pt_web_downgrade(l->data, l->n) : 0, m = 0;
        uint8_t *page = k && contains(type, "text/html") ? pt_web_html(l->data, k, pt_web_profile(agent), &m) : NULL;
        (void)(send_head(l, (long long)(page ? m : k)) && send_all(l->fd, page ? page : l->data, page ? m : k));
        free(page);
    }
    goto out;
cancel:
    hw_sys_annuler(l->no);
out:
    free(body), free(whole), free(head);
}
static void *one_link(void *x) {
    Link *l = x;
    serve(l);
    pthread_mutex_lock(&lock);
    int fd = l->fd;
    l->no = 0, l->fd = -1; /* nobody finds it any more; who has it already leaves */
    pthread_cond_broadcast(&l->news);
    while (l->users)
        pthread_cond_wait(&l->news, &lock);
    for (int i = 0; i < LINKS; i++)
        if (links[i] == l)
            links[i] = NULL;
    pthread_cond_signal(&free_place);
    pthread_mutex_unlock(&lock);
    close(fd);
    pthread_cond_destroy(&l->news);
    free(l->data), free(l->head), free(l);
    return NULL;
}
static void *doorman(void *x) {
    int door = (int)(intptr_t)x;
    for (;;) {
        int fd = accept(door, NULL, NULL), i = 0;
        if (fd < 0) {
            if (errno == EINTR || errno == ECONNABORTED)
                continue;
            return NULL;
        }
        Link *l = calloc(1, sizeof *l);
        pthread_t t;
        if (!l) {
            close(fd);
            continue;
        }
        l->fd = fd;
        pthread_cond_init(&l->news, NULL);
        pthread_mutex_lock(&lock);
        for (;; pthread_cond_wait(&free_place, &lock)) {
            for (i = 0; i < LINKS && links[i]; i++)
                ;
            if (i < LINKS)
                break;
        }
        links[i] = l;
        pthread_mutex_unlock(&lock);
        if (pthread_create(&t, NULL, one_link, l))
            one_link(l);
        else
            pthread_detach(t);
    }
}
uint16_t pt_web_start(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof a;
    pthread_t t;
    if (strcmp(pp_setting("webgate", "true"), "true") || !hw_sys_ouvrir())
        return 0;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return 0;
    if (bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 64) || getsockname(fd, (struct sockaddr *)&a, &n) ||
        pthread_create(&t, NULL, doorman, (void *)(intptr_t)fd)) {
        close(fd);
        return 0;
    }
    pthread_detach(t);
    fprintf(stderr, "network: the secure web for old browsers, by %s\n", hw_sys_nom());
    return ntohs(a.sin_port);
}
