// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: the settings window. It is ShapeShiftShaver's and Basilisk II's (sss/prefs_editor_imgui.cpp, one file for
// the three programs: the look, the fields, the file picker, the buttons) with this program's panes.
#define PTOLEMY_PORTS 1
#include "history.h"
#include "room.h"
#include "disks.h"
#include "settings.h"
#include "usbdisk.h"
#include "version.h"
#include <SDL.h>
#include <algorithm>
#include <map>
#include <string>

// ---- what that file asks of its program: the settings, in memory until Save or Start ---------------------------------
static const char *const all[][2] = {{"disk", ""}, {"cdrom", ""}, {"bootcd", "false"}, {"extfs", ""}, {"extfsall", "false"},
	{"extfs2", ""}, {"extfs2all", "false"}, {"extfs3", ""}, {"extfs3all", "false"}, {"extfs4", ""}, {"extfs4all", "false"},
	{"extfs5", ""}, {"extfs5all", "false"}, {"extfs6", ""}, {"extfs6all", "false"}, {"extfs7", ""}, {"extfs7all", "false"},
	{"extfs8", ""}, {"extfs8all", "false"}, {"usbdisk", ""}, {"history", "10"}, {"mackeys", "true"}, {"screen", "win/1024/768"}, {"macsize", ""}, {"gfxaccel", "false"}, {"nosound", "false"}, {"modkeys", ""}, {"reservewindowskey", "true"}, {"ether", "slirp"}, {"webgate", "true"}, {"toolsdisc", "true"},
	{"ramsize", "1610612736"}, {"cpu", "7447a"}, {"cpus", "1"}, {"jit", "true"}, {"jitcounters", "false"}, {"settingsatstart", ""},
	{"disk2", ""}, {"disk3", ""}, {"disk4", ""}, {"disk5", ""}, {"disk6", ""}, {"disk7", ""}, {"disk8", ""}};
enum { FOLDERS = 3 }; // the first one's place in the list; 8 pairs
static std::map<std::string, std::string> now, saved;
// "disk" is a list there: here disk, disk2 to disk8 (disks.h). The others are one
static const char *PrefsFindString(const char *name, int i = 0)
{
	if (strcmp(name, "disk"))
		return i || now[name].empty() ? NULL : now[name].c_str();
	for (int k = 0; k < PP_DISKS; k++)
		if (!now[pp_disk_name(k)].empty() && !i--)
			return now[pp_disk_name(k)].c_str();
	return NULL;
}
static void PrefsReplaceString(const char *name, const char *v, int = 0) { now[name] = v; }
static void PrefsAddString(const char *name, const char *v)
{
	int k = 0;
	while (!strcmp(name, "disk") && k < PP_DISKS - 1 && !now[pp_disk_name(k)].empty())
		k++;
	now[k ? pp_disk_name(k) : name] = v;
}
static void PrefsRemoveItem(const char *name, int = 0)
{
	int k = strcmp(name, "disk") ? 0 : PP_DISKS - 1;
	while (k && now[pp_disk_name(k)].empty())
		k--;
	now[k ? pp_disk_name(k) : name].clear();
}
static bool PrefsFindBool(const char *name) { return now[name] == "true"; }
static void PrefsReplaceBool(const char *name, bool v) { now[name] = v ? "true" : "false"; }
static int PrefsFindInt32(const char *name)		// memory: bytes in the file, megabytes here
{
	const long long v = atoll(now[name].c_str());
	return (int)(v > 8192 ? v >> 20 : v);
}
static bool PrefsFirstLaunch;	// the window comes by itself this once (r80 of ShapeShiftShaver: the same for the three programs)
static void PrefsReplaceInt32(const char *name, int v) { now[name] = std::to_string((long long)v << 20); }
static void SavePrefs(void)
{
	if (now["screen"] != saved["screen"] || now["macsize"] != saved["macsize"]) // another monitor for Mac OS X, which then takes this size (host_sdl.c)
		pp_set("monitor", std::to_string(atoi(pp_setting("monitor", "0")) + 1).c_str());
	for (auto &a : all)
		if (now[a[0]] != saved[a[0]])
			pp_set(a[0], now[a[0]].c_str());
	if (now["settingsatstart"].empty())
		pp_set("settingsatstart", "false");
	saved = now;
}
static const char *PrefsFilePath(void) { return pp_settings_file(); }
static void *PrefsCopy(void) { return NULL; }
static void PrefsPutBack(void *) {}
static void ZapPRAM(void) {}
typedef Uint32 uint32;
enum { PREFS_EDITOR_QUIT, PREFS_EDITOR_START, PREFS_EDITOR_CLASSIC };
enum { STR_PREFS_TITLE };
static const char *GetString(int) { return "Ptolemy-Ports " PP_VERSION " Settings"; }
namespace prefs_check {
static std::string Problems(bool, bool *fatal, bool)
{
	std::string p;
	const char *why;
	*fatal = false;
	for (int i = -1 - PP_DISKS; i < 8; i++) {	// the disks, the CD, the folders
		const bool first = i == -1 - PP_DISKS;
		std::string v = now[i < -1 ? pp_disk_name(i + 1 + PP_DISKS) : i < 0 ? "cdrom" : all[FOLDERS + 2 * i][0]];
		if (first && v[0] == '*')
			*fatal = true, p += "Mac OS X does not start from a locked disk: " + v.substr(1) + "\n";
		if (i < -1 && v[0] == '*')
			v.erase(0, 1);
		const int kind = v.empty() ? PP_IS_LOCKED : pp_kind(v.c_str(), &why);
		if (kind == PP_IS_MISSING)
			p += "Not found: " + v + "\n";
		else if (kind != PP_IS_LOCKED && (i < 0 ? kind != PP_IS_DISK && (i < -1 || kind != PP_IS_CD) : kind != PP_IS_FOLDER)) {
			*fatal |= first;		// Mac OS X would offer to erase it
			p += (first ? "Not a startup disk: " : i < -1 ? "Not a disk: " : i < 0 ? "Not the image of a CD: " : "Not a folder: ") + v + "\n" +
				(i < 0 ? std::string("This is ") + (kind == PP_IS_CD ? "a CD: it goes in the drive, below the list." : why) + "\n" : "");
		}
	}
	if (now["disk"].empty() && now["cdrom"].empty()) {
		*fatal = true;
		p += "Mac OS X needs a disk to start from: a disk made by Ptolemy (a .sparsebundle; work on a copy), a raw disk image, "
		     "or the image of an installation CD.\n";
	}
	return p;
}
static bool never_a_disk(const char *) { return false; }	// it stays in the list, in red: what it is is said
static std::string Notice(const std::string &p, bool, const char *then) { return p + then; }
}
namespace {
void ptolemy_ports_dropped(const char *path);
long long ptolemy_ports_size(const char *bundle)	// what a .sparsebundle can hold, by its own list
{
	char text[4096] = "";
	FILE *f = fopen((std::string(bundle) + "/Info.plist").c_str(), "r");
	if (f)
		text[fread(text, 1, sizeof text - 1, f)] = 0, fclose(f);
	const char *at = strstr(text, "<key>size</key>"), *n = at ? strstr(at, "<integer>") : NULL;
	return n ? atoll(n + 9) : 0;
}
bool ptolemy_ports_disk(const char *path)
{
	const int kind = pp_kind(path, NULL);
	return kind == PP_IS_DISK || kind == PP_IS_LOCKED;
}
void pane_of_disks(void);
void pane_of_history(void);
void pane_of_screen(void);
void pane_of_keyboard(void);
void pane_of_network(void);
void pane_of_machine(void);
}
#ifdef _WIN32
#define PANE_OF_HISTORY
#else
#define PANE_OF_HISTORY { "History", pane_of_history },
#endif
#define PTOLEMY_PORTS_PANES { "Disks", pane_of_disks }, PANE_OF_HISTORY { "Screen and Sound", pane_of_screen }, \
	{ "Keyboard", pane_of_keyboard }, { "Network", pane_of_network }, { "Machine", pane_of_machine }
#define PTOLEMY_PORTS_ABOUT "Ptolemy, a PowerPC Macintosh for Mac OS X 10.2 to 10.5 (dadanobel), on Linux, " \
	"Windows and Intel Macs. The translator to Intel code: PsychoSync. Free software, GNU GPL v2 or later."
#include "sss/screen_room.h"
#include "sss/prefs_editor_imgui.cpp"

// ---- the panes ---------------------------------------------------------------------------------------------------------
namespace {
void text(const char *t)
{
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", t);
	ImGui::PopTextWrapPos();
}
// What is dropped on this window, and a new disk: to its own place, by what is in it (kind.c), or refused with the reason
// (landed, refuse: sss/). A disk is one more in the list, after the others: nothing gives its place. The CD does, on a yes only.
std::string another;
void ptolemy_ports_dropped(const char *path)
{
	const std::string p = path;
	const char *why;
	const int kind = pp_kind(path, &why);
	std::string place;
	if (kind == PP_IS_FOLDER && ends_with(p, ".app"))
		return refuse(p, " is a program, not a folder to share.");
	for (int i = 0; kind == PP_IS_FOLDER && i < 8; i++) {
		const char *one = all[FOLDERS + 2 * i][0];
		if (now[one] == p)
			return landed("Disks", one, p, "Shared already");
		if (place.empty() && now[one].empty())
			place = one;
	}
	if (kind == PP_IS_FOLDER)
		return place.empty() ? refuse(p, " is not shared: eight folders are already. Empty the line of one first.") : landed("Disks", place.c_str(), p, "Shared folder");
	if (kind != PP_IS_DISK && kind != PP_IS_CD)
		return refuse(p, (kind == PP_IS_OTHER ? " is " : " cannot be opened: ") + std::string(why));
	if (kind == PP_IS_DISK) {
		jump_tab = "Disks";
		if (vols.size() >= PP_DISKS)
			return refuse(p, " is not added: eight disks are in the list already. Remove one first; its file stays.");
		return add_volume(p, 0);
	}
	const std::string there = now["cdrom"];
	if (there.empty() || there == p || pp_kind(there.c_str(), NULL) == PP_IS_OTHER)
		landed("Disks", "cdrom", p, "CD or DVD");
	else if (another.empty())
		another = p, jump_tab = "Disks";
	else
		refuse(p, " was dropped with another CD: one at a time.");
}
void ask_for_the_place(void)
{
	if (another.empty() || !refused.empty())	// one dialog at a time
		return;
	const ImVec2 room = ImGui::GetIO().DisplaySize;
	if (!ImGui::IsPopupOpen("###another"))
		ImGui::OpenPopup("###another");
	ImGui::SetNextWindowPos(ImVec2(room.x * 0.5f, room.y * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Another CD###another", NULL,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse))
		return;
	const float bw = em(6.5f), w = std::min(em(34), room.x * 0.8f);
	ImGui::PushTextWrapPos(w);
	ImGui::TextUnformatted(("Put this one in the drive at the start?\n" + another +
		"\n\nIt takes the place of this one, which stays as it is:\n" + now["cdrom"]).c_str());
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	ImGui::SetCursorPosX(w - 2 * bw - ImGui::GetStyle().ItemSpacing.x);
	bool done = ImGui::Button("Cancel", ImVec2(bw, 0));	// what replaces is never the default button (UX guidelines, 9)
	default_ring();
	for (ImGuiKey k : {ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Escape})
		done |= ImGui::IsKeyPressed(k, false);
	ImGui::SameLine();
	if (ImGui::Button("Replace", ImVec2(bw, 0))) {
		landed("Disks", "cdrom", another, "CD or DVD");
		done = true;
	}
	if (done) {
		another.clear();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}
void pane_of_disks(void)
{
	ask_for_the_place();
	ImGui::SeparatorText("Disks");
	list_of_volumes("Disks Mac OS X sees: it starts from the first. The others are on its desktop.", 17, 2);
	label("CD or DVD:");
	path_field("##cdrom", "cdrom", 0, "The image of a CD or a DVD (.iso, .cdr), in the drive at the start");
	label("");
	check("Start from this CD", "bootcd", false, "To install Mac OS X");
#ifndef _WIN32
	static std::vector<std::string> usb;			// a disk may come while the window is there
	static Uint32 looked;
	if (!looked || SDL_GetTicks() - looked > 2000)
		usb = usb_volume_names(), usb.push_back("none"), looked = SDL_GetTicks() | 1;
	label("USB disk:");
	suggest_field("##usbdisk", "usbdisk", usb, "A real disk, Mac OS Extended, that the Mac itself reads and writes, plugged in now or "
		"during a session: its name (or its UUID). \"*\" before the name: only read. Empty: you are asked when one comes. none: never");
#endif
	ImGui::SeparatorText("Shared folders");
	static const Choice kinds[] = {{"false", "For Dropbox"}, {"true", "For work"}};
	bool empty = false;
	for (int i = 0; i < 8; i++) {				// those there are, and an empty line for another one
		const char *pref = all[FOLDERS + 2 * i][0];
		char *b = field_buf(pref);
		if (!*b && empty)
			continue;
		empty |= !*b;
		ImGui::PushID(i);
		ImGui::SetNextItemWidth(-em(15.5f));
		if (ImGui::InputText("##folder", b, 1024))
			store_text(pref, b);
		ring_if_lit(pref);
		tip("A folder of this computer. Emptied: no longer shared; what is in it stays as it is");
		ImGui::SameLine();
		combo_text("##kind", all[FOLDERS + 2 * i + 1][0], kinds, 2, em(8.5f), "For Dropbox: Mac OS's own files go in it only when "
			"something would be lost without them. For work: types, labels, resource forks and windows, all of them");
		ImGui::SameLine();
		if (ImGui::Button("Choose...", ImVec2(-FLT_MIN, 0)))
			picker_open(pref, "Choose a folder", b, PICK_FOLDER);
		ImGui::PopID();
	}
	text("Mac OS X shows each one on its desktop, under its own name: files go both ways. "
	     "It needs Ptolemy Tools in Mac OS X, and its Ethernet set to DHCP.");
	check("Bring Ptolemy Tools when the Mac has none", "toolsdisc", false, "At the next start");
	text("Their disc, ptolemytools, then comes on the Mac's desktop two and a half minutes after the start: open it, then install.command. Once, for each Mac disk.");
}
static pp_state states[100];
static int number_of_states = -1;		// looked for when the pane is first shown
static bool while_it_runs;
void pane_of_history(void)
{
	static const Choice most[] = {{"10", "10 GB"}, {"5", "5 GB"}, {"20", "20 GB"}, {"50", "50 GB"}, {"100", "100 GB"}, {"0", "No history"}};
	static std::string said;
	ImGui::SeparatorText("Earlier states of the startup disk");
	label("At most:");
	combo_text("##history", "history", most, 6, em(9), "When it takes more, or the computer's disk is nearly full, the oldest goes");
	text("One state is kept at each start, if the disk has changed, then one an hour, beside the disk. It takes a second, and only the "
	     "room of what changes afterwards. The disk must be on APFS, btrfs or XFS.");
	if (number_of_states < 0) {
		number_of_states = now["disk"].empty() ? 0 : pp_history_list(now["disk"].c_str(), states, 100);
		said.clear();
	}
	if (number_of_states && ImGui::BeginTable("##states", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter,
			ImVec2(0, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.6f))) {
		ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Its own", ImGuiTableColumnFlags_WidthFixed, em(7));
		ImGui::TableSetupColumn("##do", ImGuiTableColumnFlags_WidthFixed, em(8));
		for (int i = 0; i < number_of_states; i++) {
			ImGui::PushID(i);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(states[i].name);
			ImGui::TableNextColumn();
			ImGui::Text("%.0f MB", states[i].bytes / 1048576.0);
			tip("About: what no newer state shares with it");
			ImGui::TableNextColumn();
			ImGui::BeginDisabled(!while_it_runs);
			if (ImGui::Button("Open", ImVec2(-FLT_MIN, 0)))
				said = pp_history_show(states[i].path) ? "The Mac did not take it: eject the one it has first." :
					std::string("The state of ") + states[i].name + " is on the Mac's desktop, as a second disk.";
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	text(!said.empty() ? said.c_str() : !number_of_states ? "None yet." : while_it_runs ?
		"Open: a second disk on the Mac's desktop, to copy files from. What is written on it is not kept. Eject it as any disk." :
		"During a session (Ctrl and the comma), a state opens as a second disk of the Mac.");
}
int here[2][2]; // the room available on this computer's screen, and the whole of it; 0: to be measured
void measure(void)
{
	SDL_Window *w = NULL; // with the frame that the Mac's will have
#ifdef __linux__ // X11 knows only that of a window that is seen: this one
	for (Uint32 i = 1; i < 32 && !w; i++)
		w = SDL_GetWindowFromID(i);
#else
	w = SDL_CreateWindow("", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 480, SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
#endif
	pp_screen_size("win/0/0", w, &here[0][0], &here[0][1]);
	pp_screen_size("dga/0/0", w, &here[1][0], &here[1][1]);
#ifndef __linux__
	SDL_DestroyWindow(w);
#endif
}
void pane_of_screen(void)
{
	// upstream's display driver's own list (guest/ndrv/display.c): what Mac OS X offers too, up to this computer's screen
	static const int known[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 960}, {1360, 768}, {1440, 900},
		{1600, 900}, {1600, 1200}, {1680, 1050}, {1920, 1080}, {1920, 1200}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}};
	std::string &screen = now["screen"], &chosen = now["macsize"];
	// "1024 x 768  (4:3)", ShapeShiftShaver's rule (its size_text, shapes within 1 %; issue 14): which sizes have this screen's shape
	auto name = [](int w, int h) {
		static const int shapes[][2] = {{5, 4}, {4, 3}, {3, 2}, {16, 10}, {16, 9}, {21, 9}};
		std::string t = std::to_string(w) + " x " + std::to_string(h);
		for (auto &f : shapes)
			if (h > 0 && abs(w * f[1] - h * f[0]) * 100 <= h * f[0])
				return t + "  (" + std::to_string(f[0]) + ":" + std::to_string(f[1]) + ")";
		return t;
	};
	int w = 0, h = 0;
	bool full = !screen.compare(0, 3, "dga");
	ImGui::SeparatorText("Screen");
	label("Show the Mac in:");
	if (ImGui::RadioButton("A window", !full) && full)
		screen = "win/0/0", chosen = "", full = false;
	ImGui::SameLine();
	if (ImGui::RadioButton("Full screen", full) && !full)
		screen = "dga/0/0", chosen = "", full = true;
	if (!here[0][0])
		measure();
	if (sscanf(screen.c_str(), "%*[^/]/%d/%d", &w, &h) != 2 || w <= 0 || h <= 0)
		w = h = 0;
	std::string rule = (full ? "The whole screen: " : "Room available: ") + name(here[full][0], here[full][1]), shown = w ? name(w, h) : rule;
	if (!chosen.empty())
		shown = chosen.substr(0, chosen.find('x')) + " x " + chosen.substr(chosen.find('x') + 1) + ", chosen in Mac OS X";
	label("The Mac's screen:");
	ImGui::SetNextItemWidth(em(22));
	if (ImGui::BeginCombo("##screen", shown.c_str())) {
		SDL_Rect most = pp_largest_screen();
		auto item = [&](const std::string &t, int iw, int ih) {
			if (menu_item(t.c_str(), chosen.empty() && iw == w && ih == h))
				screen = std::string(full ? "dga/" : "win/") + std::to_string(iw) + "/" + std::to_string(ih), chosen = "";
		};
		menu_begin();
		item(rule, 0, 0);
		bool listed = !w;
		for (auto &k : known)
			if (k[0] <= most.w && k[1] <= most.h)
				item(name(k[0], k[1]), k[0], k[1]), listed |= k[0] == w && k[1] == h;
		if (!listed)
			item(name(w, h), w, h); // typed in the file, or the one of another computer
		menu_end();
		ImGui::EndCombo();
	}
	tip("At the next start");
	text(full ? "The whole screen: that of this computer, found again at each start. Another size keeps its shape: black bands if it is not this screen's." :
		w > here[0][0] || h > here[0][1] ? "Larger than the room available here: the window will be made smaller, and the picture a little less sharp." :
		"Room available: what the taskbar and the window's own frame leave of this computer's screen, found again at each start.");
	text("Mac OS X has the same sizes (System Preferences, Displays): what you choose there is kept, until you choose a size here. "
		"Ctrl-Return: full screen, and back.");
#ifndef PP_M4 // Metal does it there, always
	check("Drawn by this computer's graphics card (on trial)", "gfxaccel", false, "At the next start");
	text("The Mac then has its own 3D card: OpenGL, Quartz Extreme, Core Image. This computer's card does the work, with OpenGL 3.1 or later. "
	     "Untick it if the Mac's picture is wrong or does not come.");
#endif
	ImGui::SeparatorText("Sound");
	check("Sound", "nosound", true, NULL);
}
void pane_of_keyboard(void)
{
	static const Choice keys[] = {{"", "Automatic"}, {"com", "Ctrl is Control, Alt is Option, Windows is Command"},
		{"cmo", "Ctrl is Control, Alt is Command, Windows is Option"}, {"moc", "Ctrl is Command, Alt is Option, Windows is Control"}};
	ImGui::SeparatorText("The Mac's keys");
	label("On this keyboard:");
	combo_text("##modkeys", "modkeys", keys, 4, em(27), "Windows is the key with that sign, or the Command key of an Apple keyboard");
	for (int i = 1; i < 4 && !PrefsFindString("modkeys"); i++)
		if (!strcmp(keys[i].value, pp_modkeys()))
			text((std::string("Here: ") + keys[i].text + ".").c_str());
	text("Automatic: what is printed on an Apple keyboard. On another one, the places that the keys have on a Mac: Command is Alt, "
	     "beside the space bar.");
	text("This window during a session: Ctrl and the comma.");
	check("All shortcuts go to the Mac while its window is in front",
#ifdef _WIN32
	      "reservewindowskey", false, "The Windows key, Alt+Tab, Alt+Esc and Ctrl+Esc then do nothing in Windows. Click another window and they "
	      "are Windows' again. At the next start");
#elif defined(__APPLE__)
	      "mackeys", false, "Command-Tab, Command-Space and macOS's other shortcuts are then the Mac's. Click another window and they are macOS's again");
#else
	      "mackeys", false, "Command-W, Command-Q, Command-Tab and the desktop's other shortcuts are then the Mac's. Click another window and they "
	      "are the desktop's again");
#endif
	text("A game that holds the pointer has the mouse by itself. Ctrl, Alt and G: give it the mouse, or take it back.");
}
void pane_of_network(void)
{
	ImGui::SeparatorText("Network");
	bool on = now["ether"] != "none";
	if (ImGui::Checkbox("The Mac uses this computer's connection", &on))
		now["ether"] = on ? "slirp" : "none";
	text("In Mac OS X: System Preferences, Network, the Ethernet port, Configure: Using DHCP.");
	if (on) {
		check("This computer opens today's secure sites for Safari", "webgate", false, "At the next start");
		text("Safari 4 knows none of the keys that sites ask for today. Type the address with http:// and this computer makes the secure "
			"connection itself, and checks the site's certificate. A page of today can still look broken: it was not made for a browser of 2009. "
			"PowerFox and TenFourFox do all of this themselves: nothing changes for them.");
	}
}
void pane_of_machine(void)
{
	static const IChoice memory[] = {{512, "512 MB"}, {768, "768 MB"}, {1024, "1 GB"}, {1536, "1.5 GB"}, {2048, "2 GB"}};
	static const Choice cpus[] = {{"7447a", "PowerPC G4 (7447A)"}, {"pre-g5", "Pre-G5 (G4 7447A and more)"}, {"7455", "PowerPC G4 (7455)"},
		{"7400", "PowerPC G4 (7400)"}, {"750", "PowerPC G3 (750)"}};
	ImGui::SeparatorText("Mac");
	label("Memory:");
	combo_int("##ramsize", "ramsize", memory, 5, em(8), "Mac OS X 10.4 is at ease with 1.5 GB", "%d MB");
	label("Processor:");
	combo_text("##cpu", "cpu", cpus, 5, em(17), NULL);
	if (now["cpu"] == "pre-g5")
		text("Pre-G5: the G4, and the few instructions that a program made for the G5 alone asks for. No real Mac is like it; "
			"Mac OS X still sees a G4.");
	if (PP_ONE_G4)
		text("One: on this kind of computer the translator has one for now.");
	else if (now["cpu"] != "750") {
		static const Choice many[] = {{"1", "One"}, {"2", "Two"}, {"4", "Four"}};
		label("How many:");
		combo_text("##cpus", "cpus", many, 3, em(8), NULL);
		text("Two: two programs at once, Classic beside Mac OS X, or one of Photoshop's filters, up to twice as fast. Four: only for a program that "
			"shares its work among four. Each takes a core of this computer when it works, and a little electricity at rest.");
	}
	ImGui::SeparatorText("Program");
	check("Translate the processor's code", "jit", false, "Off: one instruction after the other, 50 times slower, to compare when something goes wrong");
	check("Count what the translator does, for log.txt", "jitcounters", false, "For a measure: at the end of the session, how often it came back to "
		"the program, why, for which instructions, and what it forgot. A little slower. At the next start");
	check("Show this window when the program starts", "settingsatstart", false, "Off: Mac OS X starts at once. This window comes at the first launch, "
		"when a setting must be fixed, and with Ctrl and the comma while Mac OS X runs");
	if (ImGui::Button("Open the settings file"))
		open_in_text_editor(PrefsFilePath());
}
}

SDL_Rect pp_largest_screen(void)
{
	SDL_Rect r, best = {0, 0, 0, 0};
	for (int i = 0; i < SDL_GetNumVideoDisplays(); i++)
		if (!SDL_GetDisplayBounds(i, &r) && (int64_t)r.w * r.h > (int64_t)best.w * best.h)
			best = r;
	best.w = std::min(best.w, 4096) & ~7; // the card counts by eight points
	best.h = std::min(best.h, 4096);
	return best;
}
int pp_settings_needed(void)			// before the start: the first launch, the box, no disk to start from, or one that is not a disk
{
	const char *disk = pp_setting("disk", "");
	const int kind = *disk ? pp_kind(disk, NULL) : PP_IS_LOCKED;
	return strcmp(pp_setting("settingsatstart", "true"), "false") || (!*disk && !*pp_setting("cdrom", "")) || kind == PP_IS_OTHER || kind == PP_IS_FOLDER;
}
int pp_settings_window(const char *notice, int during)
{
	for (auto &a : all)
		saved[a[0]] = now[a[0]] = pp_setting(a[0], a[1]);
	number_of_states = -1;
	here[0][0] = 0;
	while_it_runs = during;
	PrefsFirstLaunch = now["settingsatstart"].empty();
	another.clear();
	bool fatal;
	const std::string wrong = prefs_check::Problems(false, &fatal, during) + "Fix it here, then Start.";
	if (!during && !notice && fatal && !now["disk"].empty())
		notice = wrong.c_str();
	return during ? PrefsEditorNewSession() > 0 : PrefsEditorNew(notice) != PREFS_EDITOR_QUIT;
}
