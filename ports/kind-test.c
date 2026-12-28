/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a dropped file is (kind.c): what is a disk is taken, what is not is refused with its reason (28 Dec: a WAV, a ROM and a
 * keyboard map took the place of the startup disk). */
#include "kind.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int bad, seen;
static void file(const char *name, long long size, int at, const char *bytes, int n) {
    FILE *f = fopen(name, "wb");
    if (n && at >= 0)
        fseek(f, at, SEEK_SET), fwrite(bytes, 1, n, f);
    else if (n)
        fseeko(f, size + at, SEEK_SET), fwrite(bytes, 1, n, f);
    fflush(f);
    if (ftruncate(fileno(f), size))
        exit(1);
    fclose(f);
}
static void is(const char *name, int kind, const char *word) {
    const char *why = "";
    int k = pp_kind(name, &why);
    seen++;
    if (k != kind || !strstr(why, word) || (k <= PP_IS_OTHER) != (*why && k != PP_IS_FOLDER))
        printf("%s: %d \"%s\", not %d \"%s\"\n", name, k, why, kind, word), bad++;
}
int main(void) {
    const long long M = 1 << 20;
    char map[1024] = "ER";
    file("mac.img", 4 * M, 0, (memcpy(map + 512, "PM", 2), map), 1024), is("mac.img", PP_IS_DISK, "");
    file("other.img", 4 * M, 512, "PM", 2), is("other.img", PP_IS_DISK, "");
    file("plain.dsk", 4 * M, 1024, "H+", 2), is("plain.dsk", PP_IS_DISK, "");
    file("old.hfv", 4 * M, 1024, "BD", 2), is("old.hfv", PP_IS_DISK, "");
    file("new.dsk", 64 * M, 0, "", 0), is("new.dsk", PP_IS_DISK, "");
    file("pc.img", 8 * M, 510, "\x55\xaa", 2), is("pc.img", PP_IS_DISK, "");
    file("cut.img", 4 * M - 100, 1024, "H+", 2), is("cut.img", PP_IS_OTHER, "cut");
    file("cd.img", 4 * M, 32769, "CD001", 5), is("cd.img", PP_IS_DISK, "");
    file("cd.iso", 4 * M, 32769, "CD001", 5), is("cd.iso", PP_IS_CD, "");
    file("startup.wav", 300000, 0, "RIFF\0\0\0\0WAVE", 12), is("startup.wav", PP_IS_OTHER, "sound");
    file("four.wav", 4 * M, 0, "RIFF\0\0\0\0WAVE", 12), is("four.wav", PP_IS_OTHER, "sound");
    file("Mac OS ROM", 1900000, 0, "<CHRP-BOOT>", 11), is("Mac OS ROM", PP_IS_OTHER, "ROM");
    file("gossamer.rom", 4 * M, 0, "\x78\xf5\x7e\x18", 4), is("gossamer.rom", PP_IS_OTHER, "ROM");
    file("keycodes", 12000, 0, "# map\n\nsdl cocoa\n0 0\n", 20), is("keycodes", PP_IS_OTHER, "keyboard map");
    file("vm.qcow2", 4 * M, 0, "QFI\xfb", 4), is("vm.qcow2", PP_IS_OTHER, "qemu-img");
    file("app.dmg", 4 * M, -512, "koly", 4), is("app.dmg", PP_IS_OTHER, "dmg2img");
    file("small", 12000, 0, "", 0), is("small", PP_IS_OTHER, "not a disk");
    file("nothing", 0, 0, "", 0), is("nothing", PP_IS_OTHER, "not a disk");
    file("linux.img", 64 * M, 1080, "\x53\xef", 2), is("linux.img", PP_IS_OTHER, "not a disk");
    mkdir("a folder", 0755), is("a folder", PP_IS_FOLDER, "folder");
    mkdir("b.sparsebundle", 0755), mkdir("b.sparsebundle/bands", 0755), is("b.sparsebundle", PP_IS_DISK, "");
    file("b.sparsebundle/bands/0", 4096, 0, map, 1024), is("b.sparsebundle", PP_IS_DISK, "");
    file("b.sparsebundle/bands/0", 4096, 0, "", 0), is("b.sparsebundle", PP_IS_DISK, "");
    file("b.sparsebundle/bands/0", 8 * M, 0, "encrypted", 9), is("b.sparsebundle", PP_IS_OTHER, "not a disk");
    file("b.sparsebundle/token", 100, 0, "x", 1), is("b.sparsebundle", PP_IS_OTHER, "encrypted");
    is("not there", PP_IS_MISSING, "");
    /* a volume with a journal: its header at 1024 (journaled, the journal's place in block 2 of 4096), the journal's own header at 16384 */
    unsigned char vol[4096] = {0}, jib[52] = {0}, jh[24] = "xLNJ";
    memcpy(vol, "H+", 2), vol[6] = 0x20, vol[15] = 2, vol[42] = 0x10, jib[3] = 1, jib[42] = 0x40;
    FILE *d = fopen("journal.img", "wb");
    fseek(d, 1024, SEEK_SET), fwrite(vol, 1, 512, d), fseek(d, 8192, SEEK_SET), fwrite(jib, 1, 52, d);
    jh[8] = jh[16] = 7, fseek(d, 16384, SEEK_SET), fwrite(jh, 1, 24, d), fclose(d);
    bad += pp_journal_dirty("journal.img") != 0, seen++; /* start = end: clean */
    d = fopen("journal.img", "rb+"), jh[16] = 9, fseek(d, 16384, SEEK_SET), fwrite(jh, 1, 24, d), fclose(d);
    bad += pp_journal_dirty("journal.img") != 1, seen++; /* something to replay */
    d = fopen("journal.img", "rb+"), fseek(d, 1024 + 6, SEEK_SET), fputc(0, d), fclose(d);
    bad += pp_journal_dirty("journal.img") != 0, seen++; /* no journal in this volume */
    bad += pp_journal_dirty("plain.dsk") != 0 || pp_journal_dirty("startup.wav") != 0 || pp_journal_dirty("not there") != 0, seen++;
    printf("%d kinds, %d wrong\n", seen, bad);
    return bad;
}
