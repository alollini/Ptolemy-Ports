// SPDX-License-Identifier: GPL-2.0-or-later
// Ptolemy-Ports: the settings window. It is ShapeShiftShaver's and Basilisk II's (sss/prefs_editor_imgui.cpp, one file for
// the three programs: the look, the fields, the file picker, the buttons) with this program's panes.
#define PTOLEMY_PORTS 1
#include "history.h"
#include "settings.h"
#include "usbdisk.h"
#include "version.h"
#include <SDL.h>
#include <algorithm>
#include <map>
#include <string>
#include <sys/stat.h>

// ---- what that file asks of its program: the settings, in memory until Save or Start ---------------------------------
static const char *const all[][2] = {{"disk", ""}, {"cdrom", ""}, {"bootcd", "false"}, {"extfs", ""}, {"extfsall", "false"},
	{"extfs2", ""}, {"extfs2all", "false"}, {"extfs3", ""}, {"extfs3all", "false"}, {"extfs4", ""}, {"extfs4all", "false"},
	{"extfs5", ""}, {"extfs5all", "false"}, {"extfs6", ""}, {"extfs6all", "false"}, {"extfs7", ""}, {"extfs7all", "false"},
	{"extfs8", ""}, {"extfs8all", "false"}, {"usbdisk", ""}, {"history", "10"}, {"screen", "win/1024/768"}, {"gfxaccel", "false"}, {"nosound", "false"}, {"modkeys", ""}, {"reservewindowskey", "true"}, {"ether", "slirp"},
	{"ramsize", "1610612736"}, {"cpu", "7447a"}, {"jit", "true"}, {"jitcounters", "false"}, {"nogui", "false"}};
enum { FOLDERS = 3 }; // the first one's place in the list; 8 pairs
static std::map<std::string, std::string> now, saved;
static const char *PrefsFindString(const char *name, int i = 0) { return i || now[name].empty() ? NULL : now[name].c_str(); }
static void PrefsReplaceString(const char *name, const char *v, int = 0) { now[name] = v; }
static void PrefsAddString(const char *name, const char *v) { now[name] = v; }
static void PrefsRemoveItem(const char *name, int = 0) { now[name].clear(); }
static bool PrefsFindBool(const char *name) { return now[name] == "true"; }
static void PrefsReplaceBool(const char *name, bool v) { now[name] = v ? "true" : "false"; }
static int PrefsFindInt32(const char *name)		// memory: bytes in the file, megabytes here
{
	const long long v = atoll(now[name].c_str());
	return (int)(v > 8192 ? v >> 20 : v);
}
static void PrefsReplaceInt32(const char *name, int v) { now[name] = std::to_string((long long)v << 20); }
static void SavePrefs(void)
{
	if (now["screen"] != saved["screen"]) // another monitor for Mac OS X, which then takes this size (machine.c)
		pp_set("monitor", std::to_string(atoi(pp_setting("monitor", "0")) + 1).c_str());
	for (auto &a : all)
		if (now[a[0]] != saved[a[0]])
			pp_set(a[0], now[a[0]].c_str());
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
	struct stat st;
	*fatal = false;
	for (int i = -2; i < 8; i++) {
		std::string v = now[i < 0 ? i + 2 ? "cdrom" : "disk" : all[FOLDERS + 2 * i][0]];
		if (!v.empty() && stat(v.c_str(), &st))
			p += "Not found: " + v + "\n";
	}
	if (now["disk"].empty() && now["cdrom"].empty()) {
		*fatal = true;
		p += "Mac OS X needs a disk to start from: a disk made by Ptolemy (a .sparsebundle; work on a copy), a raw disk image, "
		     "or the image of an installation CD.\n";
	}
	return p;
}
static std::string Notice(const std::string &p, bool, const char *then) { return p + then; }
}
namespace {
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
#include "sss/prefs_editor_imgui.cpp"

// ---- the panes ---------------------------------------------------------------------------------------------------------
namespace {
void text(const char *t)
{
	ImGui::PushTextWrapPos(0);
	ImGui::TextDisabled("%s", t);
	ImGui::PopTextWrapPos();
}
void pane_of_disks(void)
{
	ImGui::SeparatorText("Disks");
	label("Startup disk:");
	path_field("##disk", "disk", 0, "A disk made by Ptolemy (a .sparsebundle) or a raw disk image. Work on a copy.");
	label("CD or DVD:");
	path_field("##cdrom", "cdrom", 0, "The image of a CD or a DVD (.iso, .cdr), in the drive at the start");
	label("");
	check("Start from this CD", "bootcd", false, "To install Mac OS X");
	label("");
	if (ImGui::Button("New Disk..."))
		picker_open("disk", "New disk", now["disk"], PICK_NEW_DISK);
	tip("An empty disk, for an installation: Disk Utility, in the installer's Utilities menu, erases it first");
#ifndef _WIN32
	static const std::vector<std::string> usb = usb_volume_names();
	label("USB disk:");
	suggest_field("##usbdisk", "usbdisk", usb, "A real disk, Mac OS Extended, that the Mac itself reads and writes, plugged in now or "
		"during a session: its name (or its UUID). \"*\" before the name: only read");
#endif
	ImGui::SeparatorText("Shared folders");
	static const Choice kinds[] = {{"false", "For Dropbox"}, {"true", "For work"}};
	bool empty = false;
	for (int i = 0; i < 8 && !empty; i++) {			// those there are, and an empty line for another one
		const char *pref = all[FOLDERS + 2 * i][0];
		char *b = field_buf(pref);
		empty = !*b;
		ImGui::PushID(i);
		ImGui::SetNextItemWidth(-em(15.5f));
		if (ImGui::InputText("##folder", b, 1024))
			store_text(pref, b);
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
void pane_of_screen(void)
{
	// upstream's display driver's own list (guest/ndrv/display.c): what Mac OS X offers too, up to this computer's screen
	static const int known[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 960}, {1360, 768}, {1440, 900},
		{1600, 900}, {1600, 1200}, {1680, 1050}, {1920, 1080}, {1920, 1200}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}};
	static std::vector<std::string> names, values;
	static std::vector<Choice> sizes;
	if (sizes.empty()) {
		SDL_Rect here = pp_largest_screen();
		std::vector<std::pair<int, int>> v = {{here.w, here.h}};
		int w, h;
		for (auto &k : known)
			if ((k[0] <= here.w && k[1] <= here.h && (k[0] != here.w || k[1] != here.h)) || (k[0] == 1024 && here.w < 1024))
				v.push_back({k[0], k[1]});
		if (sscanf(now["screen"].c_str(), "%*[^/]/%d/%d", &w, &h) == 2 && std::find(v.begin(), v.end(), std::make_pair(w, h)) == v.end())
			v.push_back({w, h}); // the one of an earlier version
		std::sort(v.begin(), v.end());
		for (auto &x : v) {
			names.push_back(std::to_string(x.first) + " x " + std::to_string(x.second));
			values.push_back("win/" + std::to_string(x.first) + "/" + std::to_string(x.second));
		}
		for (size_t i = 0; i < v.size(); i++)
			sizes.push_back({values[i].c_str(), names[i].c_str()});
	}
	ImGui::SeparatorText("Screen");
	label("The Mac's screen:");
	combo_text("##screen", "screen", sizes.data(), (int)sizes.size(), em(10), "At the next start");
	text("Mac OS X has the same list (System Preferences, Displays), and keeps what you choose there until you choose another size here. "
	     "Ctrl-Return: full screen, and back; a size with the shape of this computer's screen fills it, without black bands.");
#ifndef PP_M4 // Metal does it there, always
	check("Drawn by this computer's graphics card (on trial)", "gfxaccel", false, "At the next start");
	text("The Mac then has its own 3D card: OpenGL, Quartz Extreme, Core Image. This computer's card does the work, with OpenGL 3.3. "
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
#ifdef _WIN32
	check("Keep the Windows key from opening the Start menu", "reservewindowskey", false, "While the Mac's window has the keyboard, the "
		"Windows key goes to the Mac only. At the next start");
#endif
}
void pane_of_network(void)
{
	ImGui::SeparatorText("Network");
	bool on = now["ether"] != "none";
	if (ImGui::Checkbox("The Mac uses this computer's connection", &on))
		now["ether"] = on ? "slirp" : "none";
	text("In Mac OS X: System Preferences, Network, the Ethernet port, Configure: Using DHCP.");
}
void pane_of_machine(void)
{
	static const IChoice memory[] = {{512, "512 MB"}, {768, "768 MB"}, {1024, "1 GB"}, {1536, "1.5 GB"}, {2048, "2 GB"}};
	static const Choice cpus[] = {{"7447a", "PowerPC G4 (7447A)"}, {"7455", "PowerPC G4 (7455)"}, {"7400", "PowerPC G4 (7400)"},
		{"750", "PowerPC G3 (750)"}};
	ImGui::SeparatorText("Mac");
	label("Memory:");
	combo_int("##ramsize", "ramsize", memory, 5, em(8), "Mac OS X 10.4 is at ease with 1.5 GB", "%d MB");
	label("Processor:");
	combo_text("##cpu", "cpu", cpus, 4, em(14), NULL);
	ImGui::SeparatorText("Program");
	check("Translate the processor's code", "jit", false, "Off: one instruction after the other, 50 times slower, to compare when something goes wrong");
	check("Count what the translator does, for log.txt", "jitcounters", false, "For a measure: at the end of the session, how often it came back to "
		"the program, why, for which instructions, and what it forgot. A little slower. At the next start");
	check("Show this window at each start", "nogui", true, "Off: Mac OS X starts at once; Ctrl and the comma show the window during a session");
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
int pp_settings_window(const char *notice, int during)
{
	for (auto &a : all)
		saved[a[0]] = now[a[0]] = pp_setting(a[0], a[1]);
	number_of_states = -1;
	while_it_runs = during;
	return during ? PrefsEditorNewSession() > 0 : PrefsEditorNew(notice) != PREFS_EDITOR_QUIT;
}
