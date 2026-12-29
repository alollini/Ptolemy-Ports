// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: a real disk plugged in on USB, used by the guest itself, as a disk on its own USB: its volume (HFS+,
// journaled), read and written. ShapeShiftShaver's piece does the work (sss/usbdisk_unix.h: finding the disk, keeping the host
// away from it, the permission, the writes on the disk after two seconds at most, the messages), proven there with a 2 TB
// disk that real G4s and G5s use too. Here, once a second: did it come, did the guest eject it, was it pulled out?
#include "usbdisk.h"
#include "settings.h"
#include "tools.h"
#ifndef _WIN32
#include <SDL.h>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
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

static usb_disk *disk;			// the one that is awaited, or in the Mac
static int held = -1;			// its descriptor, while the guest has it
static bool only_read, looking;	// looking: nothing is set, any disk of a Mac that comes
static std::mutex choosing;
static std::string chosen, plugged;	// the setting; the disk that the user is asked about
static std::atomic<bool> changed{false};

static void say(void)
{
	static std::string s;				// kept until there is a window to say it in
	if (s.empty() && !(disk && usb_disk_note(disk, s)))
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
static void leave(void)			// flushed and closed
{
	if (held < 0)
		return;
	gone();
	usb_disk_eject(disk, held);
	held = -1;
}

// With no disk in the settings: one of a Mac (HFS, HFS+) that is plugged in on USB. udev has looked at it already, and anyone may read
// what it found. macOS has such disks of its own: there, only the setting.
#ifdef __linux__
struct mac_disk { std::string dev, id, name; };
static bool is_there(const std::string &which) { return !usb_find(which).empty(); }
static mac_disk find_mac_disk(void)
{
	mac_disk m;
	static const std::string root = getenv("PP_USB_ROOT") ? getenv("PP_USB_ROOT") : "";	// the lab's
	DIR *d = opendir((root + "/sys/class/block").c_str());
	while (struct dirent *e = d ? readdir(d) : NULL) {
		char real[PATH_MAX], line[512];
		const std::string at = root + "/sys/class/block/" + e->d_name;
		if (e->d_name[0] == '.' || !realpath(at.c_str(), real) || !strstr(real, "/usb"))
			continue;
		int major, minor;
		FILE *f = fopen((at + "/dev").c_str(), "r");
		const bool numbered = f && fscanf(f, "%d:%d", &major, &minor) == 2;
		if (f)
			fclose(f);
		snprintf(line, sizeof line, "%s/run/udev/data/b%d:%d", root.c_str(), major, minor);
		if (!numbered || !(f = fopen(line, "r")))
			continue;
		mac_disk n;
		bool mac = false;
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\n")] = 0;
			mac |= !strcmp(line, "E:ID_FS_TYPE=hfsplus") || !strcmp(line, "E:ID_FS_TYPE=hfs");
			if (!strncmp(line, "E:ID_FS_UUID=", 13))
				n.id = line + 13;
			if (!strncmp(line, "E:ID_FS_LABEL_ENC=", 18))
				n.name = usb_udev_decode(line + 18);
		}
		fclose(f);
		if (!mac)
			continue;
		n.dev = root + "/dev/" + e->d_name;
		if (n.id.empty() || !root.empty())
			n.id = n.dev;
		m = n;
		break;
	}
	if (d)
		closedir(d);
	return m;
}
static void look(void)
{
	static std::string seen;
	const mac_disk m = find_mac_disk();
	if (m.dev == seen)
		return;
	seen = m.dev;
	if (seen.empty())
		return;
	const int fd = open(m.dev.c_str(), O_RDWR | O_CLOEXEC);
	if (fd >= 0) {						// it was given to this account already, for ShapeShiftShaver or for us
		close(fd);
		disk = usb_disk_new(m.id.c_str());
		return;
	}
	const std::string text = "A Mac's disk is plugged in on USB: " + (m.name.empty() ? m.dev : "\"" + m.name + "\"") + ".\n\n"
		"Give it to the Mac? The Mac then reads and writes it itself, now and each time that it is plugged in; this computer "
		"does not use it meanwhile. Eject it in the Mac before you unplug it.";
	std::lock_guard<std::mutex> g(choosing);
	plugged = m.name.empty() || !is_there(m.name) ? m.id : m.name;
	if (!pp_tell(text.c_str(), 2))
		seen.clear();					// no window yet
}
#else
static bool is_there(const std::string &) { return true; }
static void look(void) {}
#endif
void pp_usb_answer(int answer)			// host_sdl.c: 1 it goes to the Mac, 2 never ask again
{
	std::unique_lock<std::mutex> g(choosing);
	const std::string which = answer == 2 ? "none" : plugged;
	g.unlock();
	if (answer)
		pp_set("usbdisk", which.c_str()), pp_usb_use(which.c_str());
}
static int follow(void *)
{
	for (;; SDL_Delay(1000)) {
		say();
		if (changed.exchange(false)) {
			leave();
			std::lock_guard<std::mutex> g(choosing);
			only_read = chosen[0] == '*';
			looking = chosen.empty();
			disk = looking || chosen == "none" ? NULL : usb_disk_new(chosen.c_str() + only_read, only_read);
		}
		if (looking && disk && held < 0 && !is_there(disk->spec))
			disk = NULL;				// unplugged: any other may come
		if (looking && !disk)
			look();
		if (!disk)
			continue;
		if (held < 0) {
			bool ro = false;
			uint64 size;
			if (pp_media_state(1) != PP_MEDIA_NONE || (held = usb_disk_take(disk, ro, size)) < 0)
				continue;
			char path[32];
			snprintf(path, sizeof path, "/dev/fd/%d", held);
			static std::string told;			// once for a disk: it comes back here when the Mac shuts down
			if ((ro || only_read) && told != disk->spec && pp_journal_dirty(path) && !(told = disk->spec).empty())
				// Mac OS X will not show it, and would not say why
				usb_note(disk, "The USB disk \"%s\" was not ejected the last time: its journal must be finished first, which needs "
					"writing. Mac OS X does not show such a disk when it may only read it.\n\nGive it once without the \"*\", or to "
					"another Mac, and eject it there.", disk->spec.c_str());
			const int e = pp_media(path, 1, !(ro || only_read));
			if (e == EINVAL)
				usb_note(disk, "The USB disk \"%s\" is not a Mac OS disk (HFS, HFS+): it is left alone.", disk->spec.c_str());
			fprintf(stderr, "USB disk: %s\n", e ? strerror(e) : ro || only_read ? "in the Mac, only read" : "in the Mac");
			if (e) {
				usb_disk_eject(disk, held);
				held = -1;
			}
		} else if (pp_media_state(1) == PP_MEDIA_EJECTED)
			leave();
		else if (!usb_disk_present(disk)) {
			gone();
			usb_disk_lost(disk, held);
			held = -1;
		}
	}
}
void pp_usb_use(const char *which)
{
	std::lock_guard<std::mutex> g(choosing);
	if (chosen == which)
		return;
	chosen = which;
	changed = true;
}
void pp_usb_start(const char *which)
{
	pp_usb_use(which);
	changed = true;
	pp_on_write = [] { if (disk) usb_disk_wrote(disk); };
	atexit(pp_usb_end);
	SDL_DetachThread(SDL_CreateThread(follow, "usb disk", NULL));
}
void pp_usb_end(void)
{
	if (disk && held >= 0)
		usb_disk_close(disk, held);
}
#else
void pp_usb_start(const char *) {}
void pp_usb_use(const char *) {}
void pp_usb_answer(int) {}
void pp_usb_end(void) {}
#endif
