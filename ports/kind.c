/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a file or a folder is to this program, by what is in it: upstream's pt_block_media(), then what it leaves aside, and
 * why the rest is not taken. Mac OS X offers to erase a disk that it cannot read: a sound or a ROM must never be given to
 * it as one. One place for the settings window, the Mac's window, the program's icon and the start. */
#include "block.h"
#include "kind.h"
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

int pp_kind(const char *path, const char **why) {
    static const struct {
        const char *first, *is;
    } others[] = {
            {"QFI\xfb", "a disk in QEMU's own format (qcow2). Make a raw copy of it once, with QEMU's tool, and choose the copy:\n"
                        "qemu-img convert -O raw disk.qcow2 disk.img"},
            {"RIFF", "a sound, not a disk."},
            {"FORM", "a sound, not a disk."},
            {"<CHRP-BOOT>", "a Mac's ROM. Ptolemy-Ports has its own and needs none."},
            {"sprs", "a .sparseimage, which this version does not read. A .sparsebundle, yes."},
            {"encrcdsa", "an encrypted disk image, which this version does not read."},
            {"PK\3\4", "an archive: open it first, the disk may be in it."},
            {"SIT", "an archive: open it first, the disk may be in it."},
            {"StuffIt", "an archive: open it first, the disk may be in it."},
            {"\x1f\x8b", "an archive: open it first, the disk may be in it."}};
    static char head[131073];
    char file[PATH_MAX + 16];
    const char *unused, *dot = strrchr(path, '.');
    struct stat st;
    int bundle = 0;
    if (!why)
        why = &unused;
    *why = "";
    if (stat(path, &st))
        return *why = strerror(errno), PP_IS_MISSING;
    snprintf(file, sizeof file, "%s", path);
    if (S_ISDIR(st.st_mode)) { /* a .sparsebundle is a folder too, with its bands in it */
        snprintf(file, sizeof file, "%s/bands", path);
        if (stat(file, &st))
            return *why = "a folder, not a disk.", PP_IS_FOLDER;
        bundle = 1;
        snprintf(file, sizeof file, "%s/token", path);
        if (!stat(file, &st) && st.st_size)
            return *why = "an encrypted .sparsebundle, which this version does not read.", PP_IS_OTHER;
        snprintf(file, sizeof file, "%s/bands/0", path);
        if (stat(file, &st))
            return PP_IS_DISK; /* empty */
    } else if (!S_ISREG(st.st_mode))
        return *why = "not a file.", PP_IS_OTHER;
    else {
        int media = pt_block_media(path);
        if (media != PT_MEDIA_ATTACH)
            return media == PT_MEDIA_DISK ? PP_IS_DISK : PP_IS_CD;
    }
    const long long bytes = st.st_size;
    FILE *f = fopen(file, "rb");
    if (!f)
        return *why = strerror(errno), PP_IS_LOCKED;
    size_t n = fread(head, 1, sizeof head - 1, f), zeros = 0;
    char last[4] = "";
    if (!fseeko(f, -512, SEEK_END))
        (void)!fread(last, 1, sizeof last, f);
    fclose(f);
    memset(head + n, 0, sizeof head - n);
    while (zeros < n && !head[zeros])
        zeros++;
    int mac = !memcmp(head + 512, "PM", 2) || !memcmp(head + 2048, "PM", 2) || !memcmp(head + 1024, "BD", 2) || !memcmp(head + 1024, "H+", 2) ||
              !memcmp(head + 1024, "HX", 2) || !memcmp(head + 32769, "CD001", 5) || !memcmp(head + 32769, "BEA01", 5);
    int pc = !memcmp(head + 510, "\x55\xaa", 2) && !((head[446] | head[462] | head[478] | head[494]) & 0x7f); /* its map, or a recent Mac's */
    if (!memcmp(last, "koly", 4))
        *why = "a compressed disk image (.dmg). Convert it first: Disk Utility on a Mac (Convert, DVD/CD master), or dmg2img.";
    else if ((mac || pc) && !bundle && bytes & 511)
        *why = "a disk image that was cut: its length is not a disk's.";
    else if (mac || pc || (zeros == n && (bundle || n == sizeof head - 1))) /* zeros: a new disk, for an installation */
        return PP_IS_DISK;
    for (unsigned i = 0; !**why && i < sizeof others / sizeof *others; i++)
        if (!memcmp(head, others[i].first, strlen(others[i].first)))
            *why = others[i].is;
    if (!**why && strstr(head, "\nsdl "))
        *why = "ShapeShiftShaver's keyboard map. Here the keys are in the settings, under Keyboard.";
    if (!**why && (bytes == 1 << 19 || bytes == 1 << 20 || bytes == 2 << 20 || bytes == 4 << 20) && (!dot || strcasecmp(dot, ".dsk")))
        *why = "not a disk; by its size, a Mac's ROM. Ptolemy-Ports has its own and needs none.";
    if (!**why)
        *why = "not a disk that this version reads. It reads a .sparsebundle folder, a raw disk image, and the image of a CD or a DVD (.iso, .cdr).";
    return PP_IS_OTHER;
}

/* Mac OS X does not mount such a volume from a disk that it may only read, and says nothing (Tiger's kernel: "volume on disk1 is
 * read-only and journal is dirty. Can not mount volume"): the user is told instead. The volume's header says where the journal's
 * own header is; there, "start" and "end" are equal once all is replayed, in the byte order of whoever wrote them. */
int pp_journal_dirty(const char *path) {
    unsigned char v[512], j[52], h[24];
    FILE *f = fopen(path, "rb");
    int dirty = 0;
#define BE32(p) ((uint32_t)(p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3])
    if (f && !fseeko(f, 1024, SEEK_SET) && fread(v, 1, sizeof v, f) == sizeof v && v[0] == 'H' && (v[1] == '+' || v[1] == 'X') && BE32(v + 4) & 0x2000 &&
        !fseeko(f, (off_t)BE32(v + 12) * BE32(v + 40), SEEK_SET) && fread(j, 1, sizeof j, f) == sizeof j && !(BE32(j) & 6) && /* in this volume, and made */
        !fseeko(f, (off_t)((uint64_t)BE32(j + 36) << 32 | BE32(j + 40)), SEEK_SET) && fread(h, 1, sizeof h, f) == sizeof h &&
        (!memcmp(h, "JNLx", 4) || !memcmp(h, "xLNJ", 4)))
        dirty = memcmp(h + 8, h + 16, 8) != 0;
    if (f)
        fclose(f);
    return dirty;
}
