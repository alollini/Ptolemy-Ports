// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: "._" files whose file is gone, looked for in the shared folders at each start. SSS's file does it, taken as it is: one folder
// serves both programs (sss/extfs_alone.h: its rules, at its head; asked by Coordination, 27 Dec 2026).
#include "companion.h"
#include "sss/extfs_alone.h"
#include "nfs.h"

static ad_alone looks[PP_NFS_VOLUMES];

void pp_alone_start(int volume, const char *folder, const char *settings)
{
	std::string f(folder);
	while (!f.empty() && (f[f.size() - 1] == '/' || f[f.size() - 1] == '\\'))
		f.erase(f.size() - 1);
	if (f.size() > 2 || (f.size() == 2 && f[1] != ':'))	// never a whole disk
		ad_alone_start(looks[volume], f, std::string(settings) + "alone " + std::to_string(volume + 1) + ".txt");
}
void pp_alone_end(void)
{
	for (ad_alone &a : looks) {
		char line[512];
		ad_alone_stop(a);
		ad_alone_line(a, line, sizeof line);
		if (a.found || a.aside || a.back || a.erased || a.kept || a.failed)
			fprintf(stderr, "folder %d: %s\n", (int)(&a - looks) + 1, line);
	}
}
