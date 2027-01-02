/* SPDX-License-Identifier: MIT */
/* secure-mail.c - Tiger's Mail with today's mail services (ORCHESTRE 012, 6a). Mail speaks no newer than TLS 1.0, which they refuse. It is told
 * "localhost" for both servers; launchd listens there (127.0.0.1 alone, ports 143, 110 and 25) and starts this program for each
 * connection, as nobody. It takes the address and the password from Mail's own login, finds the provider by the address, logs in there
 * by TLS 1.2, the certificate checked, and relays. It writes no file and no log: the password stays in Mail's keychain.
 * The idea, the table and the way to answer in the server's place: mailbridge.c of TenLives (MIT, Copyright (c) 2026 The TenLives
 * contributors; LICENSE.txt here). The TLS: BearSSL 0.6 (MIT, Thomas Pornin). Certificate authorities: Mozilla's list (MPL 2.0).
 * The connection is on 0; its port says which of the three it is (for the tests: secure-mail imap|pop|smtp). Another server than the one it finds: the user name "me@example.com%mail.example.net". */
#include "bearssl.h"
#include "sys.h"
extern const br_x509_trust_anchor TAs[];
extern const size_t TAs_NUM;

static int same(const char *a, const char *b) { /* whatever the case */
    for (;; a++, b++) {
        int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y)
            return 0;
        if (!x)
            return 1;
    }
}
static int starts(const char *s, const char *with) {
    char head[32];
    size_t n = strlen(with);
    if (n >= sizeof head || strnlen(s, n) < n)
        return 0;
    memcpy(head, s, n), head[n] = 0;
    return same(head, with);
}
static int ends(const char *s, const char *with) {
    size_t n = strlen(s), m = strlen(with);
    return n >= m && same(s + n - m, with);
}
static int join(char *out, size_t size, const char *const *parts) { /* 0: it does not fit, and out is empty */
    size_t n = 0;
    for (; *parts; parts++) {
        size_t m = strlen(*parts);
        if (n + m >= size)
            return out[0] = 0, 0;
        memcpy(out + n, *parts, m), n += m;
    }
    out[n] = 0;
    return 1;
}
#define JOIN(out, ...) join(out, sizeof(out), (const char *const[]){__VA_ARGS__, 0})
static int put(int fd, const void *what, size_t n) {
    for (const char *p = what; n;) {
        long r = sys_write(fd, p, n);
        if (r <= 0)
            return -1;
        p += r, n -= (size_t)r;
    }
    return 0;
}
static void say(const char *s) { put(1, s, strlen(s)); }

/* ---- names: what this Mac's own resolver is told (/etc/resolv.conf), asked directly */
static int name_server(uint32_t ip[3]) {
    char b[2048];
    int fd = sys_open("/etc/resolv.conf"), n = 0;
    long r = fd < 0 ? 0 : sys_read(fd, b, sizeof b - 1);
    if (fd >= 0)
        sys_close(fd);
    b[r > 0 ? r : 0] = 0;
    for (char *l = b; *l && n < 3;) {
        if (!memcmp(l, "nameserver", 10)) {
            uint32_t v = 0, part = 0, dots = 0;
            char *p = l + 10;
            while (*p == ' ' || *p == '\t')
                p++;
            for (; (*p >= '0' && *p <= '9') || *p == '.'; p++)
                if (*p == '.')
                    v = v << 8 | part, part = 0, dots++;
                else
                    part = part * 10 + (uint32_t)(*p - '0');
            if (dots == 3)
                ip[n++] = v << 8 | part;
        }
        while (*l && *l++ != '\n')
            ;
    }
    return n;
}
/* A name of an answer, written out; where it ends in the answer, or -1. */
static int dns_name(const uint8_t *m, int n, int at, char *out, size_t size) {
    int end = -1, hops = 0;
    size_t k = 0;
    while (at < n && m[at]) {
        if (m[at] >= 0xC0) {
            if (at + 1 >= n || ++hops > 20)
                return -1;
            if (end < 0)
                end = at + 2;
            at = (m[at] & 63) << 8 | m[at + 1];
            continue;
        }
        int l = m[at++];
        if (l > 63 || at + l > n || k + (size_t)l + 2 > size)
            return -1;
        if (k)
            out[k++] = '.';
        memcpy(out + k, m + at, (size_t)l), k += (size_t)l, at += l;
    }
    out[k] = 0;
    return at >= n ? -1 : end < 0 ? at + 1 : end;
}
enum { A = 1, MX = 15 };
/* The first address of a name (A), or the name of its first mail exchanger (MX) in out. 0: none. */
static int ask(const char *name, int type, uint32_t *ip, char *out, size_t size) {
    uint8_t q[300], m[1500];
    uint32_t server[3];
    int servers = name_server(server), n = 12;
    size_t l = strlen(name);
    if (!servers || !l || l > 250)
        return 0;
    memset(q, 0, 12);
    sys_random(q, 2);
    q[2] = 1, q[5] = 1;
    for (const char *p = name; *p;) {
        int k = 0;
        while (p[k] && p[k] != '.')
            k++;
        if (!k || k > 63)
            return 0;
        q[n++] = (uint8_t)k, memcpy(q + n, p, (size_t)k), n += k, p += k;
        if (*p)
            p++;
    }
    q[n++] = 0, q[n++] = 0, q[n++] = (uint8_t)type, q[n++] = 0, q[n++] = 1;
    for (int turn = 0; turn < 3 * servers; turn++) {
        int fd = sys_reach(server[turn % servers], 53, 1);
        long r = -1;
        if (fd >= 0) {
            if (sys_write(fd, q, (size_t)n) == n && sys_wait(fd, -1, 3) > 0)
                r = sys_read(fd, m, sizeof m);
            sys_close(fd);
        }
        if (r < 12 || m[0] != q[0] || m[1] != q[1] || !(m[2] & 128))
            continue;
        int questions = m[4] << 8 | m[5], answers = m[6] << 8 | m[7], at = 12, best = 65536;
        char skipped[256];
        while (questions-- && at >= 0)
            if ((at = dns_name(m, (int)r, at, skipped, sizeof skipped)) >= 0)
                at += 4;
        while (answers-- && at >= 0 && (at = dns_name(m, (int)r, at, skipped, sizeof skipped)) >= 0 && at + 10 <= r) {
            int what = m[at] << 8 | m[at + 1], size_of = m[at + 8] << 8 | m[at + 9];
            at += 10;
            if (at + size_of > r)
                break;
            if (what == type && type == A && size_of == 4) {
                *ip = (uint32_t)m[at] << 24 | (uint32_t)m[at + 1] << 16 | (uint32_t)m[at + 2] << 8 | m[at + 3];
                return 1;
            }
            if (what == type && type == MX && size_of > 2 && (m[at] << 8 | m[at + 1]) < best) {
                best = m[at] << 8 | m[at + 1];
                if (dns_name(m, (int)r, at + 2, out, size) < 0)
                    return 0;
            }
            at += size_of;
        }
        return best < 65536;
    }
    return 0;
}

/* ---- which servers: by the address, or by who keeps the mail of its domain (its MX) */
typedef struct {
    const char *domain, *mx, *imap, *pop, *smtp;
    int port;
} Provider;
static const Provider known[] = {
        {"gmail.com", "google.com", "imap.gmail.com", "pop.gmail.com", "smtp.gmail.com", 465},
        {"googlemail.com", "googlemail.com", "imap.gmail.com", "pop.gmail.com", "smtp.gmail.com", 465},
        {"gandi.net", "gandi.net", "mail.gandi.net", "mail.gandi.net", "mail.gandi.net", 465},
        {"icloud.com", "icloud.com", "imap.mail.me.com", 0, "smtp.mail.me.com", 587},
        {"me.com", "", "imap.mail.me.com", 0, "smtp.mail.me.com", 587},
        {"mac.com", "", "imap.mail.me.com", 0, "smtp.mail.me.com", 587},
        {"yahoo.com", "yahoodns.net", "imap.mail.yahoo.com", "pop.mail.yahoo.com", "smtp.mail.yahoo.com", 465},
        {"aol.com", "", "imap.aol.com", "pop.aol.com", "smtp.aol.com", 465},
        {"fastmail.com", "messagingengine.com", "imap.fastmail.com", "pop.fastmail.com", "smtp.fastmail.com", 465},
        {"gmx.com", "gmx.net", "imap.gmx.com", "pop.gmx.com", "mail.gmx.com", 465},
        {"free.fr", "free.fr", "imap.free.fr", "pop.free.fr", "smtp.free.fr", 465},
        {"orange.fr", "orange.fr", "imap.orange.fr", "pop.orange.fr", "smtp.orange.fr", 465},
};
static struct {
    char imap[200], pop[200], smtp[200];
    int port;
} at;
static int within(const char *name, const char *domain) { /* the domain itself, or a name in it */
    size_t n = strlen(name), m = strlen(domain);
    return m && ends(name, domain) && (n == m || name[n - m - 1] == '.');
}
static const char *find(char *user) { /* NULL: found; else why not. What follows a % is taken from the user name. */
    char *own = strchr(user, '%'), *domain, mx[256] = "";
    const Provider *p = 0;
    if (own)
        *own++ = 0;
    domain = strchr(user, '@');
    at.port = 465;
    if (own && *own)
        return JOIN(at.imap, own) && JOIN(at.pop, own) && JOIN(at.smtp, own) ? 0 : "the server's name is too long";
    if (!domain || !*++domain)
        return "the user name must be the whole address, with its @";
    for (unsigned i = 0; i < sizeof known / sizeof *known && !p; i++)
        if (same(domain, known[i].domain))
            p = &known[i];
    if (!p && ask(domain, MX, 0, mx, sizeof mx)) {
        if (within(mx, "outlook.com"))
            return "Microsoft takes no password from a mail program any more";
        for (unsigned i = 0; i < sizeof known / sizeof *known && !p; i++)
            if (within(mx, known[i].mx))
                p = &known[i];
    }
    if (p) {
        at.port = p->port;
        JOIN(at.imap, p->imap), JOIN(at.pop, p->pop ? p->pop : ""), JOIN(at.smtp, p->smtp);
        return 0;
    }
    return JOIN(at.imap, "imap.", domain) && JOIN(at.pop, "pop.", domain) && JOIN(at.smtp, "smtp.", domain) ? 0 : "this address is too long";
}

/* ---- the provider, by TLS 1.2 */
static struct {
    int fd, tls;
    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    br_sslio_context io;
    unsigned char buffer[BR_SSL_BUFSIZE_BIDI];
} up;
static int socket_read(void *fd, unsigned char *b, size_t n) {
    long r = sys_wait(*(int *)fd, -1, 60) > 0 ? sys_read(*(int *)fd, b, n) : -1;
    return r <= 0 ? -1 : (int)r;
}
static int socket_write(void *fd, const unsigned char *b, size_t n) {
    long r = sys_write(*(int *)fd, b, n);
    return r <= 0 ? -1 : (int)r;
}
static int secure(const char *host) {
    unsigned char seed[32];
    uint32_t now = sys_time();
    if (!sys_random(seed, sizeof seed))
        return -1;
    br_ssl_client_init_full(&up.sc, &up.xc, TAs, TAs_NUM);
    br_ssl_engine_set_versions(&up.sc.eng, BR_TLS12, BR_TLS12);
    br_x509_minimal_set_time(&up.xc, now / 86400 + 719528, now % 86400);
    br_ssl_engine_set_buffer(&up.sc.eng, up.buffer, sizeof up.buffer, 1);
    br_ssl_engine_inject_entropy(&up.sc.eng, seed, sizeof seed);
    if (!br_ssl_client_reset(&up.sc, host, 0))
        return -1;
    br_sslio_init(&up.io, &up.sc.eng, socket_read, &up.fd, socket_write, &up.fd);
    up.tls = 1;
    return br_sslio_flush(&up.io); /* the handshake, and the certificate */
}
static long from(void *b, size_t n) { return up.tls ? br_sslio_read(&up.io, b, n) : sys_read(up.fd, b, n); }
static int to(const char *b, size_t n) {
    return up.tls ? br_sslio_write_all(&up.io, b, n) < 0 || br_sslio_flush(&up.io) < 0 ? -1 : 0 : put(up.fd, b, n);
}
static int tell(const char *s) { return to(s, strlen(s)); }
static char why[400];
static const char *reach(const char *host, int port, int tls) { /* NULL: there; else what to tell Mail */
    uint32_t ip = 0;
    up.fd = 0;
    if (!*host)
        return "this provider has no such server";
    if (!ask(host, A, &ip, 0, 0))
        return JOIN(why, host, ": no such server, or no network"), why;
    up.tls = 0;
    if ((up.fd = sys_reach(ip, port, 0)) < 0)
        return JOIN(why, host, " cannot be reached"), why;
    if (tls && secure(host)) {
        int e = br_ssl_engine_last_error(&up.sc.eng);
        sys_close(up.fd);
        return JOIN(why, host, e == BR_ERR_X509_EXPIRED ? ": its certificate is out of date. Look at this Mac's date"
                                 : e >= BR_ERR_X509_OK && e < 64 ? ": its certificate is not good; the password was not sent" : ": no secure connection"), why;
    }
    return 0;
}
static int line_from(char *l, size_t size) { /* a line of the provider's, byte by byte: before the relay alone */
    size_t n = 0;
    for (char c = 0; c != '\n';) {
        if (from(&c, 1) <= 0)
            return -1;
        if (n < size - 1)
            l[n++] = c;
    }
    l[n] = 0;
    return (int)n;
}

/* ---- Mail */
static char held[8192];
static size_t held_at, held_end;
static int byte_of_mail(void) {
    if (held_at == held_end) {
        long r = sys_read(0, held, sizeof held);
        if (r <= 0)
            return -1;
        held_at = 0, held_end = (size_t)r;
    }
    return (unsigned char)held[held_at++];
}
static int line_of_mail(char *l, size_t size) { /* without its end */
    size_t n = 0;
    for (int c;;) {
        if ((c = byte_of_mail()) < 0)
            return 0;
        if (c == '\n')
            break;
        if (c && n < size - 1)
            l[n++] = (char)c;
    }
    while (n && l[n - 1] == '\r')
        n--;
    l[n] = 0;
    return 1;
}
static void relay(void) { /* until one of the two goes away */
    static char b[16384];
    if (held_at < held_end && to(held + held_at, held_end - held_at))
        return;
    for (;;) {
        int who = up.tls && br_ssl_engine_current_state(&up.sc.eng) & BR_SSL_RECVAPP ? 2 : sys_wait(0, up.fd, 1800);
        long r;
        if (who <= 0)
            return;
        if (who & 2 && ((r = from(b, sizeof b)) <= 0 || put(1, b, (size_t)r)))
            return;
        if (who & 1 && ((r = sys_read(0, b, sizeof b)) <= 0 || to(b, (size_t)r)))
            return;
    }
}

/* IMAP: a word, "a quoted one", or a {5} literal. The rest of the line comes back in *s. 0: Mail is gone. */
static int word(char **s, char *out, size_t size, char *line, size_t line_size) {
    char *p = *s;
    size_t n = 0;
    while (*p == ' ')
        p++;
    if (*p == '{') {
        unsigned count = 0;
        for (p++; *p >= '0' && *p <= '9' && count < 10000; p++)
            count = count * 10 + (unsigned)(*p - '0');
        if (*p != '+')
            say("+ go on\r\n");
        for (int c; count--;) {
            if ((c = byte_of_mail()) < 0)
                return 0;
            if (n < size - 1)
                out[n++] = (char)c;
        }
        out[n] = 0;
        *s = line;
        return line_of_mail(line, line_size);
    }
    int quoted = *p == '"';
    for (p += quoted; *p && *p != (quoted ? '"' : ' '); p++) {
        if (quoted && *p == '\\' && p[1])
            p++;
        if (n < size - 1)
            out[n++] = *p;
    }
    out[n] = 0;
    *s = p + (quoted && *p);
    return 1;
}
static void quoted(char *out, size_t size, const char *s) {
    size_t n = 0;
    out[n++] = '"';
    for (; *s && n + 3 < size; s++) {
        if (*s == '"' || *s == '\\')
            out[n++] = '\\';
        out[n++] = *s;
    }
    out[n++] = '"', out[n] = 0;
}
static char line[4096], user[300], word_of_pass[300], reply[4096], request[2048];

static void imap(void) {
    char tag[64], command[32], u[620], p[620];
    const char *no;
    say("* OK [CAPABILITY IMAP4rev1] Secure Mail\r\n");
    while (line_of_mail(line, sizeof line)) {
        char *s = line;
        if (!word(&s, tag, sizeof tag, line, sizeof line) || !word(&s, command, sizeof command, line, sizeof line))
            return;
        if (same(command, "CAPABILITY"))
            JOIN(reply, "* CAPABILITY IMAP4rev1\r\n", tag, " OK done\r\n");
        else if (same(command, "NOOP"))
            JOIN(reply, tag, " OK done\r\n");
        else if (same(command, "LOGOUT"))
            JOIN(reply, "* BYE\r\n", tag, " OK done\r\n");
        else if (!same(command, "LOGIN"))
            JOIN(reply, tag, " NO in Mail, choose the authentication \"Password\"\r\n");
        else {
            if (!word(&s, user, sizeof user, line, sizeof line) || !word(&s, word_of_pass, sizeof word_of_pass, line, sizeof line))
                return;
            if (!(no = find(user)) && !(no = reach(at.imap, 993, 1))) {
                quoted(u, sizeof u, user), quoted(p, sizeof p, word_of_pass);
                JOIN(request, tag, " LOGIN ", u, " ", p, "\r\n");
                if (line_from(reply, sizeof reply) < 0 || tell(request)) /* its greeting */
                    return;
                for (size_t n = strlen(tag);;) {
                    if (line_from(reply, sizeof reply) < 0)
                        return;
                    say(reply);
                    if (!memcmp(reply, tag, n) && reply[n] == ' ') {
                        if (starts(reply + n + 1, "OK")) {
                            relay();
                            return;
                        }
                        break;
                    }
                }
                sys_close(up.fd);
                continue;
            }
            JOIN(reply, tag, " NO ", no, "\r\n");
        }
        say(reply);
        if (same(command, "LOGOUT"))
            return;
    }
}

static void pop(void) {
    const char *no;
    say("+OK Secure Mail\r\n");
    while (line_of_mail(line, sizeof line)) {
        if (starts(line, "USER "))
            say(JOIN(user, line + 5) ? "+OK\r\n" : "-ERR too long\r\n");
        else if (starts(line, "QUIT")) {
            say("+OK\r\n");
            return;
        } else if (starts(line, "CAPA"))
            say("+OK\r\nUSER\r\n.\r\n");
        else if (!starts(line, "PASS ") || !*user)
            say("-ERR in Mail, choose the authentication \"Password\"\r\n");
        else if ((no = find(user)) || (no = reach(at.pop, 995, 1)))
            JOIN(reply, "-ERR ", no, "\r\n"), say(reply);
        else {
            JOIN(request, "USER ", user, "\r\n");
            if (line_from(reply, sizeof reply) < 0 || tell(request) || line_from(reply, sizeof reply) < 0)
                return;
            if (*reply == '+') {
                JOIN(request, line, "\r\n");
                if (tell(request) || line_from(reply, sizeof reply) < 0)
                    return;
            }
            say(reply);
            if (*reply == '+') {
                relay();
                return;
            }
            sys_close(up.fd);
        }
    }
}

static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void to64(char *out, const uint8_t *in, size_t n) {
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        *out++ = letters[v >> 18], *out++ = letters[v >> 12 & 63], *out++ = i + 1 < n ? letters[v >> 6 & 63] : '=', *out++ = i + 2 < n ? letters[v & 63] : '=';
    }
    *out = 0;
}
static size_t of64(uint8_t *out, size_t size, const char *in) {
    uint32_t v = 0, bits = 0;
    size_t n = 0;
    for (const char *l; *in && (l = strchr(letters, *in)) && n < size - 1; in++) {
        v = v << 6 | (uint32_t)(l - letters);
        if ((bits += 6) >= 8)
            bits -= 8, out[n++] = (uint8_t)(v >> bits);
    }
    out[n] = 0;
    return n;
}
static int answer(void) { /* the whole answer of the provider's SMTP in reply; its number */
    do
        if (line_from(reply, sizeof reply) < 4)
            return 0;
    while (reply[3] == '-');
    return (reply[0] - '0') * 100 + (reply[1] - '0') * 10 + reply[2] - '0';
}
static const char HELLO[] = "EHLO localhost\r\n";
static const char *smtp_reach(void) { /* 465, TLS from the first byte; where a network lets only 587 through, STARTTLS */
    const char *no = reach(at.smtp, at.port, at.port == 465);
    return no && up.fd < 0 && at.port == 465 ? reach(at.smtp, at.port = 587, 0) : no;
}
static const char *smtp_secure(void) { /* its greeting, and never a word more in clear */
    if (answer() != 220 || tell(HELLO) || answer() != 250)
        return "the provider does not answer";
    return !up.tls && (tell("STARTTLS\r\n") || answer() != 220 || secure(at.smtp) || tell(HELLO) || answer() != 250)
                   ? "no secure connection; the password was not sent" : 0;
}
static const char *smtp_login(void) { /* NULL: done; "": its own refusal is in reply */
    const char *no = find(user);
    uint8_t both[620];
    size_t n = strlen(user), m = strlen(word_of_pass);
    char b[840];
    if (no || (no = smtp_reach()) || (no = smtp_secure()))
        return no;
    both[0] = 0, memcpy(both + 1, user, n), both[n + 1] = 0, memcpy(both + n + 2, word_of_pass, m);
    to64(b, both, n + m + 2);
    JOIN(request, "AUTH PLAIN ", b, "\r\n");
    return tell(request) ? "the provider went away" : answer() == 235 ? 0 : "";
}
static void smtp(void) {
    uint8_t both[700];
    say("220 localhost Secure Mail\r\n");
    while (line_of_mail(line, sizeof line)) {
        int login = starts(line, "AUTH LOGIN"), plain = starts(line, "AUTH PLAIN");
        if (starts(line, "EHLO"))
            say("250-localhost\r\n250-AUTH PLAIN LOGIN\r\n250-8BITMIME\r\n250 SIZE 25000000\r\n");
        else if (starts(line, "HELO") || starts(line, "NOOP") || starts(line, "RSET"))
            say("250 localhost\r\n");
        else if (starts(line, "QUIT")) {
            say("221 localhost\r\n");
            return;
        } else if (!login && !plain)
            say("530 5.7.0 In Mail, outgoing server, Server Settings, choose the authentication \"Password\"\r\n");
        else {
            char *given = line + 10;
            while (*given == ' ')
                given++;
            if (!*given) {
                say(plain ? "334 \r\n" : "334 VXNlcm5hbWU6\r\n");
                if (!line_of_mail(given = line, sizeof line))
                    return;
            }
            size_t n = of64(both, sizeof both, given);
            if (login) {
                JOIN(user, (char *)both);
                say("334 UGFzc3dvcmQ6\r\n");
                if (!line_of_mail(line, sizeof line))
                    return;
                of64(both, sizeof both, line);
                JOIN(word_of_pass, (char *)both);
            } else { /* whose mail, 0, user, 0, password */
                size_t a = strlen((char *)both) + 1, b = a < n ? a + strlen((char *)both + a) + 1 : n;
                JOIN(user, a < n ? (char *)both + a : ""), JOIN(word_of_pass, b < n ? (char *)both + b : "");
            }
            const char *no = smtp_login();
            if (!no) {
                say("235 2.7.0 good\r\n");
                relay();
                return;
            }
            if (*no)
                JOIN(reply, "535 5.7.8 ", no, "\r\n");
            say(reply);
            return; /* Mail comes again with another password */
        }
    }
}
/* secure-mail test ADDRESS: both servers of this address, reached as for Mail, without a password. One line: who they are, or why not. */
static int test(const char *who) {
    const char *no = JOIN(user, who) ? find(user) : "this address is too long";
    if (!no && !(no = reach(at.imap, 993, 1))) {
        if (line_from(reply, sizeof reply) < 0)
            no = "the provider does not answer";
        else if (!tell("1 LOGOUT\r\n"))
            line_from(reply, sizeof reply);
        sys_close(up.fd);
    }
    if (!no && !(no = smtp_reach()) && !(no = smtp_secure()) && !tell("QUIT\r\n")) /* who leaves without a word is soon taken for a robot */
        answer();
    say(no ? no : at.imap), say("\n");
    return !!no;
}
int main(int n, char **a) {
    int port = n < 2 ? sys_port(0) : same(a[1], "imap") ? 143 : same(a[1], "pop") ? 110 : same(a[1], "smtp") ? 25 : 0;
    sys_init();
    if (n == 3 && same(a[1], "test"))
        return test(a[2]);
    if (port == 143)
        imap();
    else if (port == 110)
        pop();
    else if (port == 25)
        smtp();
    else
        return 2;
    return 0;
}
