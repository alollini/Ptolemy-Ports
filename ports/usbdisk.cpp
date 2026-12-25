// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: a real disk plugged in on USB, used by the guest itself, as a disk on its own USB: its volume (HFS+,
// journaled), read and written. ShapeShiftShaver's piece does the work (sss/usbdisk_unix.h: finding the disk, keeping the host
// away from it, the permission, the writes on the disk after two seconds at most, the messages), proven there with a 2 TB
// disk that real G4s and G5s use too. Here, once a second: did it come, did the guest eject it, was it pulled out?
#include "usbdisk.h"
#include "tools.h"
#ifndef _WIN32
#include <SDL.h>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/disk.h>
#endif
extern char **environ;
typedef uint64_t uint64;
#define media_event(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#include "sss/usbdisk_unix.h"

static usb_disk *disk;
static int held = -1;			// its descriptor, while the guest has it
static bool only_read;

static void say(void)
{
	static std::string s;				// kept until there is a window to say it in
	if (s.empty() && !usb_disk_note(disk, s))
		return;
	for (size_t at; (at = s.find("ShapeShiftShaver")) != std::string::npos;)
		s.replace(at, 16, "Ptolemy-Ports");
	for (size_t at; (at = s.find("Mac OS 9")) != std::string::npos;)
		s.replace(at, 8, "the Mac");
	if (pp_tell(s.c_str(), 1))
		s.clear();
}
static bool gone(void)			// out of the machine, which closes it in its own time
{
	pp_media(NULL, 1, 0);
	for (int i = 0; i < 50 && pp_media_state(1) != PP_MEDIA_NONE; i++)
		SDL_Delay(100);
	SDL_Delay(300);
	return pp_media_state(1) == PP_MEDIA_NONE;
}
static int follow(void *)
{
	for (;; SDL_Delay(1000)) {
		say();
		if (held < 0) {
			bool ro = false;
			uint64 size;
			if (pp_media_state(1) != PP_MEDIA_NONE || (held = usb_disk_take(disk, ro, size)) < 0)
				continue;
			char path[32];
			snprintf(path, sizeof path, "/dev/fd/%d", held);
			const int e = pp_media(path, 1, !(ro || only_read));
			if (e == EINVAL)
				usb_note(disk, "The USB disk \"%s\" is not a Mac OS disk (HFS, HFS+): it is left alone.", disk->spec.c_str());
			fprintf(stderr, "USB disk: %s\n", e ? strerror(e) : ro || only_read ? "in the Mac, only read" : "in the Mac");
			if (e) {
				usb_disk_eject(disk, held);
				held = -1;
			}
		} else if (pp_media_state(1) == PP_MEDIA_EJECTED) {
			gone();
			usb_disk_eject(disk, held);
			held = -1;
		} else if (!usb_disk_present(disk)) {
			gone();
			usb_disk_lost(disk, held);
			held = -1;
		}
	}
}
void pp_usb_start(const char *which)
{
	only_read = *which == '*';
	if (!*(which += only_read))
		return;
	disk = usb_disk_new(which);
	atexit(pp_usb_end);
	SDL_DetachThread(SDL_CreateThread(follow, "usb disk", NULL));
}
void pp_usb_wrote(void) { usb_disk_wrote(disk); }
void pp_usb_end(void)
{
	if (disk && held >= 0)
		usb_disk_close(disk, held);
}
#else
void pp_usb_start(const char *) {}
void pp_usb_wrote(void) {}
void pp_usb_end(void) {}
#endif
