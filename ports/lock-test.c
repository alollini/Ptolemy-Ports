/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A disk is in one emulator at a time (block.c): this program, started a second time, is the other emulator. Who writes is alone,
 * who only reads shares with readers; what is refused comes when the other one has ended. */
#include "block.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int opens(const char *path, int writable) {
    PtEvent done = {0};
    PtBlock *b = pt_block_open(path, writable, &done);
    const int e = b ? 0 : errno;
    pt_block_close(b);
    return !b && e != EWOULDBLOCK ? printf("%s: %s\n", path, strerror(e)), -1 : !!b;
}
static FILE *makes(const char *name, const char *text) {
    FILE *f = fopen(name, "wb");
    return !f || fputs(text, f) < 0 ? exit(1), f : f;
}
int main(int n, char **arg) {
    if (n > 3) { /* the other one: has it until its input ends */
        PtEvent done = {0};
        PtBlock *b = pt_block_open(arg[1], atoi(arg[2]), &done);
        fclose(fopen(b ? "held" : "not", "w"));
        while (getchar() != EOF)
            ;
        return !b;
    }
    int bad = 0, seen = 0;
    FILE *f = makes("raw.dsk", "");
    fseek(f, (1 << 20) - 1, SEEK_SET), fputc(0, f), fclose(f);
    mkdir("b.sparsebundle", 0700), mkdir("b.sparsebundle/bands", 0700);
    fclose(makes("b.sparsebundle/token", ""));
    fclose(makes("b.sparsebundle/Info.plist", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\">\n<dict>\n\t<key>band-size</key>\n"
                                              "\t<integer>1048576</integer>\n\t<key>bundle-backingstore-version</key>\n\t<integer>1</integer>\n"
                                              "\t<key>diskimage-bundle-type</key>\n\t<string>com.apple.diskimage.sparsebundle</string>\n"
                                              "\t<key>size</key>\n\t<integer>4194304</integer>\n</dict>\n</plist>\n"));
    for (int i = 0; i < 8; i++) {
        const char *disk = i & 4 ? "b.sparsebundle" : "raw.dsk";
        const int his = i >> 1 & 1, mine = i & 1;
        char line[1200];
        snprintf(line, sizeof line, "\"%s\" %s %d other", arg[0], disk, his);
        remove("held"), remove("not");
        FILE *other = popen(line, "w");
        for (int t = 0; t < 200 && access("held", 0) && access("not", 0); t++)
            usleep(50000);
        const int now = opens(disk, mine);
        pclose(other);
        const int after = opens(disk, mine);
        seen += 2;
        if (access("held", 0) || now != !(his | mine) || after != 1)
            printf("%s: he %s, I %s: %d, then %d\n", disk, his ? "writes" : "reads", mine ? "write" : "read", now, after), bad++;
    }
    printf("%d seen, %d bad\n", seen, bad);
    return bad != 0;
}
