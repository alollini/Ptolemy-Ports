/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* What it is, by what is in it (kind.c). why it is neither a disk nor a CD: the end of a line that begins "This is "; for the first
 * two, not there and not to be opened now (Windows opens a disk for one program only), the system's word. */
enum { PP_IS_MISSING, PP_IS_LOCKED, PP_IS_OTHER, PP_IS_DISK, PP_IS_CD, PP_IS_FOLDER };
int pp_kind(const char *path, const char **why);
/* A Mac OS Extended volume (a file, a device) that was not ejected: its journal is still to be replayed, which needs writing. */
int pp_journal_dirty(const char *path);
#ifdef __cplusplus
}
#endif
