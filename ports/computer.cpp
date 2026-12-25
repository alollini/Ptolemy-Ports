/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: what this computer is, in ShapeShiftShaver's words, taken from it as they are: for log.txt, and for the programs of
 * the Mac that ask who runs them: a line in a file at the root of each shared folder (nfs.c), of the form of SSS's Gestalt 'SSSi'. */
#include "nfs.h"
#include "version.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#if defined __APPLE__
#include <sys/sysctl.h>
#elif defined _WIN32
#define WIN32_LEAN_AND_MEAN // wincrypt.h has a PP_VERSION
#define NOMINMAX
#include <windows.h>
#else
#include <sys/utsname.h>
#endif
#include "sss/host_names.h"

void pp_computer(char line[201], const char *settings) /* ASCII, 200 characters at most: of what is too long, the description */
{
	std::string rest = std::string(" ; ") + prof_os_arch() + " ; " + settings + " ; machine " + prof_machine_label(), about = prof_host_desc();
	about.resize(std::min(about.size(), 180 - std::min<size_t>(rest.size(), 180)));
	std::string all = "Ptolemy-Ports " PP_VERSION " ; " + about + rest;
	for (char &c : all)
		if ((unsigned char)c < 32 || (unsigned char)c > 126)
			c = '?';
	snprintf(line, 201, "%s", all.c_str());
}
