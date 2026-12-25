// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: "._" files, as ShapeShiftShaver sees them (sss/extfs_ad_core.h, its own; here is ad_sidecar_spare of its
// extfs_ad.h): the same folder serves both programs.
#include "nfs.h"
#include <cstdint>
#include <cstdio>
#include <sys/stat.h>
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
#ifndef FOURCC
#define FOURCC(a, b, c, d) ((uint32)(a) << 24 | (uint32)(b) << 16 | (uint32)(c) << 8 | (uint32)(d))
#endif
enum { fdType = 0, fdCreator = 4, fdFlags = 8, fdLocation = 10, kIsAlias = 0x8000, kIsInvisible = 0x4000, kHasBundle = 0x2000,
	kNameLocked = 0x1000, kIsStationery = 0x0800, kHasCustomIcon = 0x0400, kHasBeenInited = 0x0100 }; // Finder.h
#include "sss/extfs_ad_core.h"

static bool at(FILE *f, void *to, uint32 n, uint32 from) { return !fseek(f, (long)from, SEEK_SET) && fread(to, 1, n, f) == n; }
static bool fork_spare(FILE *f, uint32 base, uint32 len, int plain)
{
	uint8 h[16];
	static uint8 map[65536];
	if (!plain || len < 46 || !at(f, h, 16, base))
		return false;
	const uint32 off = ad_get32(h + 4), n = ad_get32(h + 12);
	return off <= len && n <= len - off && n <= 0xffff && at(f, map, n, base + off) && ad_map_spare(map, n, plain);
}
int pp_companion_matters(const char *file, const char *its)
{
	uint8 h[26 + 15 * 12] = {0}, fi[32], a[6];
	char tag[sizeof ad_empty_tag];
	struct stat s, me;
	FILE *f = fopen(file, "rb");
	if (!f || stat(file, &me))
		return f ? fclose(f), 0 : 0;
	int x, y, matters = 0;
	ad_info i;
	const int n = fread(h, 1, sizeof h, f) >= 26 ? ad_header_count(h) : 0;
	if (me.st_size >= 26 && !n)
		matters = 1;							// not one of Mac OS's: who knows
	else if (n && ad_parse_entries(h, n, (uint32)me.st_size, i, x, y)) {	// otherwise it is still being written
		const bool dir = !stat(its, &s) && S_ISDIR(s.st_mode), info = i.fi_len >= 32 && at(f, fi, 32, i.fi_off);
		if (i.rf_len == AD_EMPTY_RSRC && at(f, tag, sizeof tag, i.rf_off + 16) && !memcmp(tag, ad_empty_tag, sizeof tag))
			i.rf_len = 0;
		matters = (i.fi_len >= 0x78 - AD_FINFO_OFF && at(f, a, 4, i.fi_off + 34) && at(f, a + 4, 2, i.fi_off + 68) &&
			ad_get32(a) == 0x41545452 && ad_get16(a + 4)) ||		// extended attributes
			(info && ad_finfo_meaningful(fi, dir, its)) ||
			(i.rf_len && (dir || !info || !fork_spare(f, i.rf_off, i.rf_len, ad_plain(fi, its))));
	}
	fclose(f);
	return matters;
}
int pp_companion_whole(const char *file)
{
	uint8 h[26 + 15 * 12] = {0};
	struct stat me;
	int x, y;
	ad_info i;
	FILE *f = fopen(file, "rb");
	const int n = f && !stat(file, &me) && fread(h, 1, sizeof h, f) >= 26 ? ad_header_count(h) : 0;
	if (f)
		fclose(f);
	return n && ad_parse_entries(h, n, (uint32)me.st_size, i, x, y);
}
void pp_companion_make(const char *file, int hidden)
{
	uint8 b[AD_FILE_MIN], fi[32] = {0};
	struct stat s;
	if (hidden)
		ad_put32(fi, FOURCC('T','E','X','T')), ad_put32(fi + fdCreator, FOURCC('t','t','x','t'));
	ad_put16(fi + fdFlags, hidden ? kIsInvisible : kHasCustomIcon);
	ad_header_init(b, fi);
	FILE *f = stat(file, &s) ? fopen(file, "wb") : NULL;
	if (f)
		fwrite(b, 1, sizeof b, f), fclose(f);
}
