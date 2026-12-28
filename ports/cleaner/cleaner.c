/* SPDX-License-Identifier: GPL-2.0-or-later */
/* System Folder Cleaner, for Mac OS 8.1 to 9.2.2 inside an emulator: one 68k program for Basilisk II, ShapeShiftShaver and Classic.
 * It says which useful extensions are missing, off, old or damaged, then shows the extensions, control panels and startup items that are of
 * no use there, and why; those that are ticked go to "Extensions (Disabled)" and its like, as Extensions Manager puts them. Nothing is
 * deleted, and "Put Back" undoes it all. What it does not know stays where it is, and is in its report: the folder "debug" of the shared
 * folder, or the desktop.
 * Files are known by type and creator, or by the beginning of their name, English or French, without accents.
 * Made with Retro68: see make.sh. */
#include <Multiverse.h>
#include <string.h>

enum { SSS = 1, BASILISK = 2, CLASSIC = 4, ALL = 7, CHOICE = 8 /* not ticked: somebody may use it */, WHOLE = 16 /* the whole name */ };
enum { CARD, USB, ETHERNET, MODEM, DISC, SOUND, PORTABLE, SLEEP, CLOCK, PRINTER, UPDATE, INDEX, SPEECH, PLACES, USERS, TIGER, OPENGL, BROKEN };
static const char *const why[][2] = {
    {"drives a real graphics card", "pilote une vraie carte graphique"}, {"USB and FireWire: none here", "USB et FireWire : il n'y en a pas ici"},
    {"drives a real network card", "pilote une vraie carte r\216seau"}, {"modem, infrared: none here", "modem, infrarouge : il n'y en a pas ici"},
    {"disc drives: the emulator has its own", "lecteurs : l'\216mulateur a les siens"}, {"sound: the emulator has its own", "son : l'\216mulateur a le sien"},
    {"for PowerBooks only", "pour les PowerBook seulement"}, {"sleep: the host computer sees to it", "veille : l'ordinateur h\231te s'en charge"},
    {"clock: the host computer keeps it", "horloge : l'ordinateur h\231te la tient"},
    {"lends a USB or serial printer", "pr\220te une imprimante USB ou s\216rie"}, {"asks Apple's servers, gone since", "interroge Apple, qui ne r\216pond plus"},
    {"indexes the disks for Sherlock", "indexe les disques pour Sherlock"}, {"speech: your choice", "voix : \210 vous de voir"},
    {"changes of place: your choice", "mobilit\216 : \210 vous de voir"}, {"several users: your choice", "plusieurs utilisateurs : \210 vous de voir"},
    {"Tiger does it", "Tiger s'en charge"}, {"OpenGL: here it is Tiger's", "OpenGL : ici, c'est celui de Tiger"},
    {"DAMAGED: its resources are lost", "AB\353M\203 : ses ressources sont perdues"}};

/* names: beginnings, small letters, '|' between them; type and creator: 0, any (both 0: the name alone) */
static const struct {
    short where, why;
    OSType type, creator;
    const char *names;
} known[] = {
    {ALL, CARD, 0, 'NVDA', 0}, {ALL, CARD, 'shlb', 'tnsl', 0}, {ALL, CARD, 0, 'ATIM', 0},
    {ALL, CARD, 0, 0, "ati |accelerateur 3d|accelerateur graphique|accelerateur video|gestionnaire de ressources ati|gestionnaire mpp ati|mise a jour gestionnaires ati|"
                      "openglrendererati|nvidia|3dfx|voodoo|apple qd3d hw|graphics accelerator"},
    {ALL, USB, 0, 'usbd', 0}, {ALL, USB, 0, 'dvfw', 0}, {ALL, USB, 0, 'fw  ', 0},
    {ALL, USB, 0, 0, "usb |usbapple|modulemoniteurappleusb|localiseur de logiciels usb|serialshimlib|hid library|enetshimlib|firewire|activateur firewire|gestion firewire|quicktime firewire"},
    {SSS | CLASSIC, ETHERNET, 0, 0, "apple enet|airport|apple airport"}, {ALL, ETHERNET, 0, 0, "tokentalk|token ring|mactcp token|a/rose"},
    {ALL | WHOLE, MODEM, 0, 0, "modem|remote access|infrared|infrarouge"},
    {ALL, MODEM, 0, 0, "modem interne|internal v.90|internal 56k|imac modem|pc card modem|powerbook g3 modem|dialassist|remote only|remote seul|opentpt modem|opentpt remote|"
                       "irda|irlan|irtalk|apple ir |stfinit|stf |global village|geoport|express modem|apple telecom"},
    {SSS | CLASSIC, DISC, 'INIT', 'psap', 0}, {SSS | CLASSIC, DISC, 0, 0, "apple cd/dvd|gestionnaire cd/dvd|dvd "}, {BASILISK | CHOICE, DISC, 0, 0, "apple cd-rom|cd-rom apple"},
    {ALL, DISC, 0, 0, "iomega|gestionnaire iomega"},
    {SSS | CLASSIC, SOUND, 'INIT', 'aaud', 0}, {SSS | CLASSIC, SOUND, 0, 0, "apple audio extension"},
    {ALL, SLEEP, 0, 'wnkl', 0}, {ALL, SLEEP, 0, 0, "energy saver|economies d'energie"}, {ALL, PORTABLE, 0, 0, "trackpad|powerbook|pc card|password security|file synch|autoremounter|button disabler"},
    {ALL, CLOCK, 'appe', 'tims', 0}, {ALL, CLOCK, 0, 0, "time synchronizer|synchronisation d'horloge"},
    {SSS | CLASSIC, PRINTER, 'INIT', 'pbc2', 0}, {ALL, PRINTER, 0, 0, "printer share|partage d'imprimantes"},
    {ALL, UPDATE, 0, 0, "software update|mise a jour de logiciels|horaire mise a jour|moteur mise a jour"},
    {ALL | CHOICE, INDEX, 0, 0, "fbc index|find by content|indexation automatique|recherche par contenu"},
    {ALL | CHOICE, SPEECH, 0, 0, "speech|macintalk|speakable"},
    {ALL | CHOICE, PLACES, 0, 0, "location manager|reglages de mobilite|extension reglages de mobilite"},
    {ALL | CHOICE, USERS, 0, 0, "multi-user|multiple users|utilisateurs multiples|demarrage multi"},
    {CLASSIC | WHOLE, OPENGL, 0, 0, "openglengine|openglrenderer"},
    {CLASSIC, TIGER, 0, 0, "appleshare|file sharing|extension partage de fichiers|biblio. partage|partage de fichiers|appletalk|tcp|memory|memoire|startup disk|demarrage|monitors|moniteurs|"
                           "sound manager|gestionnaire audio|mouse|souris"}};

/* what ought to be in Extensions: missing, or older than "least", it is said, nothing more (Gaia's advice: this is what stops programs) */
enum { NINE = 32 /* from Mac OS 9 on */ };
static const struct {
    short where;
    const char *name;
    OSType type, creator; /* when the name changes with the language */
    unsigned short least; /* 0x0360: 3.6 */
    const char *use[2];
} wanted[] = {
    {CLASSIC, "OpenGLLibrary", 0, 0, 0, {"RAVE and OpenGL", "RAVE et OpenGL"}}, {CLASSIC, "OpenGLUtility", 0, 0, 0, {"RAVE and OpenGL", "RAVE et OpenGL"}},
    {CLASSIC, "OpenGLMemory", 0, 0, 0, {"RAVE and OpenGL", "RAVE et OpenGL"}},
    {SSS | CLASSIC | NINE, "QuickDraw 3D RAVE", 0, 0, 0, {"RAVE, the games' 3D", "RAVE, la 3D des jeux"}},
    {SSS | CLASSIC | NINE, "InputSprocket Extension", 0, 0, 0, {"games (Unreal)", "les jeux (Unreal)"}},
    {SSS | CLASSIC | NINE, "DrawSprocketLib", 0, 0, 0, {"games", "les jeux"}},
    {SSS | NINE, "Sound Manager", 'INIT', 'sad ', 0x0360, {"the sound", "le son"}},
    {SSS | CLASSIC | NINE, "CarbonLib", 0, 0, 0, {"Carbon programs", "les programmes Carbon"}},
    {SSS | CLASSIC | NINE, "LaserWriter 8", 0, 0, 0, {"printing", "l'impression"}}, {SSS | CLASSIC | NINE, "PrintingLib", 0, 0, 0, {"printing", "l'impression"}},
    {SSS | NINE, "Open Transport", 0, 0, 0, {"the network", "le r\216seau"}},
    {SSS | BASILISK, "AppleShare", 'RDEV', 'afpt', 0, {"the network's disks", "les disques du r\216seau"}}};
enum { WANTED = sizeof wanted / sizeof *wanted };

static struct { /* the three folders: on and off */
    OSType on, off;
    long dir, dir_off;
} folder[3] = {{'extn', 'extD', 0, 0}, {'ctrl', 'ctrD', 0, 0}, {'strt', 'strD', 0, 0}};
typedef struct {
    Str31 name;
    char folder, ticked /* -1: only said */, moved, text[56];
} Item;
enum { MOST = 160, ROW = 16, SHOWN = 14, WIDE = 516, TALL = 380, LIST_TOP = 74 };
static Item item[MOST];
static short items, said, machine, french, volume, top, undone;
static long system_version;
static char report[30000];
static long reported;
static WindowPtr window;
static ControlHandle bar, go, cancel, back;
static const char *say(const char *english, const char *francais) { return french ? francais : english; }

/* --- text --------------------------------------------------------------------------------------------------------------- */
static char ascii(unsigned char c) { /* MacRoman without accents; 0: nothing */
    static const char accents[] = "AACENOUaaaaaaceeeeiiiinooooouuuu"; /* 80 to 9F */
    static const unsigned char others[] = "\312 \313A\314A\315O\316O\317o\320-\321-\322\"\323\"\324'\325'\307\"\310\"\345A\346E\347A\350E\351E";
    if (c < 0x80)
        return (char)c;
    if (c < 0xA0)
        return accents[c - 0x80];
    for (const unsigned char *p = others; *p; p += 2)
        if (*p == c)
            return (char)p[1];
    return 0;
}
static char plain(unsigned char c) {
    c = (unsigned char)ascii(c);
    return (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
}
static void add(const char *s) {
    while (*s && reported < (long)sizeof report - 1)
        report[reported++] = *s++;
}
static short add_name(const unsigned char *p) { /* in ASCII (Alex): its length then */
    long before = reported;
    for (short i = 1; i <= p[0] && reported < (long)sizeof report - 1; i++)
        if (ascii(p[i]))
            report[reported++] = ascii(p[i]);
    return (short)(reported - before);
}
static void add_number(long n) {
    Str255 s;
    NumToString(n, s), add_name(s);
}
static void draw(const char *s) { DrawText((Ptr)s, 0, (short)strlen(s)); }
static void pascal_of(Str255 to, const char *s) { to[0] = (unsigned char)strlen(s), memcpy(to + 1, s, to[0]); }
static short begins(const unsigned char *name, const char *all, short whole) {
    for (const char *p = all; *p; p++) {
        short i = 0;
        for (; *p && *p != '|'; p++, i++)
            if (i >= 0 && (i >= name[0] || plain(name[i + 1]) != *p))
                i = -100;
        if (i > 0 && (!whole || i == name[0]))
            return 1;
        if (!*p)
            break;
    }
    return 0;
}

/* --- what is there ------------------------------------------------------------------------------------------------------ */
static const char *which_machine(void) {
    long v = 0;
#ifdef PRETEND /* the lab: Classic plays the part of another */
    return machine = PRETEND, "(lab) ; pretended";
#endif
    if (Gestalt('bbox', &v) == noErr)
        return machine = CLASSIC, "Classic";
    if (Gestalt('SSSi', &v) == noErr && v) {
        machine = strncmp((const char *)v, "Basilisk", 8) ? SSS : BASILISK;
        return (const char *)v; /* "name version ; host ; ..." */
    }
    return machine = 0, "unknown";
}
static unsigned short version(long parent, const unsigned char *name, Str255 to) { /* 'vers' 1: its short text, and 0x0360 for 3.6 */
    short old = CurResFile(), f;
    unsigned short number = 0;
    Handle h;
    to[0] = 0;
    SetResLoad(false), f = HOpenResFile(volume, parent, name, fsRdPerm), SetResLoad(true);
    if (f != -1) {
        UseResFile(f);
        if ((h = Get1Resource('vers', 1)) && GetHandleSize(h) > 8 && (*h)[6] < 64)
            BlockMoveData(*h + 6, to, (*h)[6] + 1), number = (unsigned short)((unsigned char)(*h)[0] << 8 | (unsigned char)(*h)[1]);
        if (f != old)
            CloseResFile(f);
        UseResFile(old);
    }
    return number;
}
static short alike(const unsigned char *name, OSType type, OSType creator, short *ticked) { /* its reason, or -1 */
    for (unsigned k = 0; k < sizeof known / sizeof *known; k++)
        if (known[k].where & machine &&
            (known[k].names ? begins(name, known[k].names, known[k].where & WHOLE)
                            : (!known[k].type || known[k].type == type) && known[k].creator == creator)) {
            *ticked = !(known[k].where & CHOICE);
            return known[k].why;
        }
    return -1;
}
static short damaged(const HFileInfo *f, long parent, const unsigned char *name) { /* a copy by a system without resources (Linux, Dropbox, a zip) */
    static const OSType its[] = {'INIT', 'cdev', 'APPC', 'appe', 'RDEV', 'PRER', 'thng', 'expt', 'shlb', 'ndrv', 'otsl', 'scri', 'fext', 'APPL'};
    static const char tigers[] = ":System:Library:CoreServices:Classic Startup.app:Contents:Resources:UniversalForks:";
    CInfoPBRec c;
    Str255 path;
    if (f->ioFlFndrInfo.fdFlags & 0x8000) /* an alias */
        return 0;
    for (unsigned i = 0; !f->ioFlRLgLen && i < sizeof its / sizeof *its; i++)
        if (its[i] == f->ioFlFndrInfo.fdType)
            return 1;
    if (!f->ioFlRLgLen)
        return 0;
    {
        short file;
        long head[4] = {0, 0, 0, 0}, n = sizeof head;
        if (HOpenRF(volume, parent, name, fsRdPerm, &file) == noErr) {
            OSErr e = FSRead(file, &n, head);
            FSClose(file);
            if (e || head[0] < 16 || head[1] < 16 || head[2] < 0 || head[3] < 28 || head[0] + head[2] > f->ioFlRLgLen || head[1] + head[3] > f->ioFlRLgLen)
                return 1; /* cut short: its data and its map (offsets, lengths) are not in it */
        }
    }
    if (machine != CLASSIC)
        return 0;
    /* Classic: Tiger's own copy, which has no texts, is as long as this one: it lost its texts, and such a PrintingLib stops Classic's start */
    memcpy(path + 1, tigers, sizeof tigers - 1), memcpy(path + sizeof tigers, name + 1, name[0]), path[0] = (unsigned char)(sizeof tigers - 1 + name[0]);
    memset(&c, 0, sizeof c), c.hFileInfo.ioNamePtr = path, c.hFileInfo.ioVRefNum = volume, c.hFileInfo.ioDirID = 2;
    return PBGetCatInfoSync(&c) == noErr && c.hFileInfo.ioFlRLgLen >= f->ioFlRLgLen;
}
static long off_folder(short k, short make) { /* the system's, or, where FindFolder does not know it, "... (Disabled)" beside the other */
    short v;
    long dir = 0;
    CInfoPBRec c;
    Str255 name;
    if (FindFolder((short)0x8000, folder[k].off, make, &v, &dir) == noErr)
        return dir;
    memset(&c, 0, sizeof c), c.dirInfo.ioNamePtr = name, c.dirInfo.ioVRefNum = volume, c.dirInfo.ioDrDirID = folder[k].dir, c.dirInfo.ioFDirIndex = -1;
    if (PBGetCatInfoSync(&c) != noErr || name[0] > 20)
        return 0;
    BlockMoveData(" (Disabled)", name + 1 + name[0], 11), name[0] += 11;
    if (make) {
        HParamBlockRec h;
        memset(&h, 0, sizeof h), h.fileParam.ioNamePtr = name, h.fileParam.ioVRefNum = volume, h.fileParam.ioDirID = c.dirInfo.ioDrParID;
        PBDirCreateSync(&h);
    }
    c.dirInfo.ioDrDirID = c.dirInfo.ioDrParID, c.dirInfo.ioFDirIndex = 0;
    return PBGetCatInfoSync(&c) == noErr && c.dirInfo.ioFlAttrib & 16 ? c.dirInfo.ioDrDirID : 0;
}
static short is_wanted(const unsigned char *name, OSType type, OSType creator) { /* which one, or -1 */
    for (short w = 0; w < WANTED; w++) {
        short i = 0, n = 0;
        const char *p = wanted[w].name;
        if (wanted[w].type && wanted[w].type == type && wanted[w].creator == creator)
            return w;
        for (i = 1; i <= name[0]; i++) /* without the "(tm)" of some versions */
            if (plain(name[i]) && (!p[n] || plain(name[i]) != plain((unsigned char)p[n++])))
                break;
        if (i > name[0] && !p[n])
            return w;
    }
    return -1;
}
static void say_first(short w, const char *english, const char *francais, const unsigned char *its) { /* above what is of no use */
    Item *it = &item[said];
    if (items >= MOST)
        return;
    BlockMoveData(it, it + 1, (items - said) * sizeof *it), items++, said++;
    memset(it, 0, sizeof *it), it->ticked = -1, it->name[0] = (unsigned char)strlen(wanted[w].name), memcpy(it->name + 1, wanted[w].name, it->name[0]);
    strcpy(it->text, say(english, francais)), strcat(it->text, wanted[w].use[french]);
    add("  ! "), add(wanted[w].name), add(english), add(wanted[w].use[0]);
    if (its)
        add(", version "), add_name(its);
    add("\r");
}
static void look(void) {
    char seen[WANTED] = {0}; /* 1 there, 2 old, 3 off */
    Str31 old[WANTED];
    for (short k = 0; k < 3; k++) {
        if (FindFolder((short)0x8000, folder[k].on, false, &volume, &folder[k].dir) != noErr)
            continue;
        add(k == 0 ? "\r\rEXTENSIONS\r" : k == 1 ? "\rCONTROL PANELS\r" : "\rSTARTUP ITEMS\r");
        for (short i = 1; i < 2000; i++) {
            CInfoPBRec c;
            Str255 name, its;
            short ticked = 0, reason = -1, is_folder;
            memset(&c, 0, sizeof c), name[0] = 0;
            c.hFileInfo.ioNamePtr = name, c.hFileInfo.ioVRefNum = volume, c.hFileInfo.ioDirID = folder[k].dir, c.hFileInfo.ioFDirIndex = i;
            if (PBGetCatInfoSync(&c) != noErr)
                break;
            is_folder = c.hFileInfo.ioFlAttrib & 16;
            if (!name[0] || name[1] == '.' || (c.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000 && !is_folder)) /* hidden */
                continue;
            if (!is_folder) {
                reason = alike(name, c.hFileInfo.ioFlFndrInfo.fdType, c.hFileInfo.ioFlFndrInfo.fdCreator, &ticked);
                if (damaged(&c.hFileInfo, folder[k].dir, name))
                    reason = BROKEN, ticked = 1;
            }
            add(reason < 0 ? "    " : ticked ? "  x " : "  ? ");
            for (short n = add_name(name); n < 33; n++)
                add(" ");
            if (is_folder)
                add("folder");
            else {
                unsigned char codes[12];
                codes[0] = 10, codes[5] = codes[10] = ' ';
                memcpy(codes + 1, &c.hFileInfo.ioFlFndrInfo.fdType, 4), memcpy(codes + 6, &c.hFileInfo.ioFlFndrInfo.fdCreator, 4);
                add_name(codes);
                unsigned short number = version(folder[k].dir, name, its);
                short w = k ? -1 : is_wanted(name, c.hFileInfo.ioFlFndrInfo.fdType, c.hFileInfo.ioFlFndrInfo.fdCreator);
                if (w >= 0)
                    seen[w] = number && number < wanted[w].least ? 2 : 1, its[0] = its[0] > 31 ? 31 : its[0], BlockMoveData(its, old[w], its[0] + 1);
                add_name(its), add("  "), add_number((c.hFileInfo.ioFlLgLen + c.hFileInfo.ioFlRLgLen + 1023) / 1024), add("K");
            }
            if (reason >= 0)
                add("  "), add(why[reason][0]);
            add("\r");
            if (reason >= 0 && items < MOST) {
                BlockMoveData(name, item[items].name, name[0] + 1);
                item[items].folder = (char)k, item[items].ticked = (char)ticked, strcpy(item[items].text, why[reason][french]), items++;
            }
        }
        folder[k].dir_off = off_folder(k, 0);
        for (short i = 1; folder[k].dir_off && i < 2000; i++) {
            CInfoPBRec c;
            Str255 name;
            memset(&c, 0, sizeof c), name[0] = 0;
            c.hFileInfo.ioNamePtr = name, c.hFileInfo.ioVRefNum = volume, c.hFileInfo.ioDirID = folder[k].dir_off, c.hFileInfo.ioFDirIndex = i;
            if (PBGetCatInfoSync(&c) != noErr)
                break;
            add(i == 1 ? "  already off: " : ", "), add_name(name);
            short w = k ? -1 : is_wanted(name, c.hFileInfo.ioFlFndrInfo.fdType, c.hFileInfo.ioFlFndrInfo.fdCreator);
            if (w >= 0 && !seen[w])
                seen[w] = 3;
        }
        if (folder[k].dir_off)
            add("\r");
        for (short w = 0; !k && w < WANTED; w++)
            if (seen[w] != 1 && wanted[w].where & machine && (!(wanted[w].where & NINE) || system_version >= 0x0900))
                say_first(w, seen[w] == 2 ? " OLD: for " : seen[w] ? " OFF: for " : " MISSING: for ", seen[w] == 2 ? "ANCIEN : pour " : seen[w] ? "COUP\203 : pour " : "MANQUE : pour ",
                          seen[w] == 2 ? old[w] : NULL);
    }
}

/* --- aside and back; what was moved is noted in Preferences ---------------------------------------------------------------- */
static short note(short permission, long *dir) {
    short v, f;
    if (FindFolder((short)0x8000, 'pref', true, &v, dir) != noErr)
        return -1;
    if (permission == fsWrPerm)
        HCreate(v, *dir, "\pSystem Folder Cleaner Notes", 'ttxt', 'TEXT');
    return HOpenDF(v, *dir, "\pSystem Folder Cleaner Notes", permission, &f) == noErr ? f : -1;
}
static OSErr move(const unsigned char *name, long from, long to) {
    CMovePBRec m;
    memset(&m, 0, sizeof m);
    m.ioNamePtr = (StringPtr)name, m.ioVRefNum = volume, m.ioDirID = from, m.ioNewDirID = to;
    return PBCatMoveSync(&m);
}
static short aside(void) {
    long dir, n;
    short f = note(fsWrPerm, &dir), moved = 0;
    if (f < 0)
        return -1;
    SetFPos(f, fsFromLEOF, 0);
    add("\r\rSET ASIDE\r");
    for (short i = 0; i < items; i++) {
        Item *it = &item[i];
        short k = it->folder;
        OSErr e;
        if (it->ticked <= 0 || it->moved)
            continue;
        if (!folder[k].dir_off)
            folder[k].dir_off = off_folder(k, 1);
        e = folder[k].dir_off ? move(it->name, folder[k].dir, folder[k].dir_off) : dirNFErr;
        add("  "), add_name(it->name);
        if (e == noErr) {
            char where = (char)('0' + k);
            n = 1, FSWrite(f, &n, &where), n = it->name[0], FSWrite(f, &n, it->name + 1), n = 1, FSWrite(f, &n, "\r");
            it->moved = 1, moved++;
        } else
            add(": NOT MOVED, error "), add_number(e);
        add("\r");
    }
    FSClose(f), FlushVol(NULL, volume);
    return moved;
}
static short bring_back(void) { /* all that the notes say, the last one first is of no use: names are unique */
    static char text[8000];
    long dir, n = sizeof text - 1, v_dir;
    short f = note(fsRdPerm, &dir), moved = 0, left = 0, v;
    if (f < 0)
        return -1;
    if (FSRead(f, &n, text) == noErr)
        n = sizeof text - 1;
    FSClose(f), text[n] = 0;
    add("\r\rPUT BACK\r");
    for (char *p = text; *p;) {
        Str255 name;
        short k = *p - '0';
        char *end = p;
        while (*end && *end != '\r')
            end++;
        name[0] = (unsigned char)(end > p ? end - p - 1 : 0), BlockMoveData(p + 1, name + 1, name[0]);
        if (k >= 0 && k < 3 && !folder[k].dir_off)
            folder[k].dir_off = off_folder(k, 0);
        if (k >= 0 && k < 3 && name[0] && name[0] < 32 && folder[k].dir && folder[k].dir_off) {
            OSErr e = move(name, folder[k].dir_off, folder[k].dir);
            add("  "), add_name(name);
            if (e == noErr)
                moved++;
            else if (e != fnfErr) /* not found: Extensions Manager has already done it */
                left++, add(": NOT MOVED, error "), add_number(e);
            add("\r");
        }
        p = *end ? end + 1 : end;
    }
    if (!left && FindFolder((short)0x8000, 'pref', false, &v, &v_dir) == noErr)
        HDelete(v, v_dir, "\pSystem Folder Cleaner Notes");
    FlushVol(NULL, volume);
    return moved;
}
static void write_report(void) { /* in "debug" of the shared folder if there is one, else on the desktop */
    short v = 0, f, i;
    long dir = 0, n = reported;
    unsigned long now;
    DateTimeRec d;
    Str255 name;
    for (i = 1; i < 30 && !dir; i++) {
        HParamBlockRec h;
        CInfoPBRec c;
        Str255 s;
        memset(&h, 0, sizeof h), s[0] = 0, h.volumeParam.ioNamePtr = s, h.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&h) != noErr)
            break;
        memset(&c, 0, sizeof c), pascal_of(s, "debug");
        c.dirInfo.ioNamePtr = s, c.dirInfo.ioVRefNum = h.volumeParam.ioVRefNum, c.dirInfo.ioDrDirID = 2;
        if (PBGetCatInfoSync(&c) == noErr && c.dirInfo.ioFlAttrib & 16)
            v = h.volumeParam.ioVRefNum, dir = c.dirInfo.ioDrDirID;
    }
    if (!dir && FindFolder((short)0x8000, 'desk', false, &v, &dir) != noErr)
        return;
    GetDateTime(&now), SecondsToDate(now, &d);
    pascal_of(name, "Cleaner-MMDDHHMM.txt"); /* 31 characters at most */
    short parts[4] = {d.month, d.day, d.hour, d.minute};
    for (i = 0; i < 4; i++)
        name[9 + 2 * i] = (unsigned char)('0' + parts[i] / 10), name[10 + 2 * i] = (unsigned char)('0' + parts[i] % 10);
    HDelete(v, dir, name), HCreate(v, dir, name, 'ttxt', 'TEXT');
    if (HOpenDF(v, dir, name, fsWrPerm, &f) == noErr)
        FSWrite(f, &n, report), FSClose(f), FlushVol(NULL, v);
}

/* --- the window --------------------------------------------------------------------------------------------------------- */
static void line(short i) {
    Rect r = {(short)(LIST_TOP + (i - top) * ROW), 13, (short)(LIST_TOP + (i - top + 1) * ROW), WIDE - 29}, box;
    EraseRect(&r);
    if (i >= items)
        return;
    SetRect(&box, 18, (short)(r.top + 2), 30, (short)(r.top + 14));
    if (item[i].ticked < 0)
        TextFace(bold), MoveTo(22, (short)(r.top + 12)), draw("!");
    else
        FrameRect(&box);
    if (item[i].ticked > 0) {
        MoveTo(box.left, box.top), LineTo((short)(box.right - 1), (short)(box.bottom - 1));
        MoveTo((short)(box.right - 1), box.top), LineTo(box.left, (short)(box.bottom - 1));
    }
    MoveTo(37, (short)(r.top + 12)), DrawString(item[i].name), TextFace(0);
    MoveTo(238, (short)(r.top + 12)), draw(item[i].text + (item[i].text[0] == ' '));
}
static short ticked_items(void) {
    short n = 0;
    for (short i = 0; i < items; i++)
        n += item[i].ticked > 0 && !item[i].moved;
    return n;
}
static void count(void) {
    Rect r = {305, 13, 325, WIDE - 13};
    Str255 s;
    EraseRect(&r), MoveTo(13, 319), draw(say("Ticked: ", "Coch\216s : ")), NumToString(ticked_items(), s), DrawString(s);
    draw(say(". Nothing is deleted: \"Put Back\" undoes it all.", ". Rien n'est effac\216 : \307 Remettre \310 d\216fait tout."));
    HiliteControl(go, ticked_items() ? 0 : 255);
}
static void draw_window(const char *where) {
    Rect list = {LIST_TOP - 1, 12, LIST_TOP + SHOWN * ROW + 1, WIDE - 28}, ring;
    TextFont(1), TextSize(0), TextFace(bold);
    MoveTo(13, 24), DrawText((Ptr)where, 0, (short)strcspn(where, ";"));
    TextFace(0); /* up to the first ';' */
    MoveTo(13, 44);
    draw(!items ? say("This System Folder is clean: nothing here is known to be useless.", "Ce Dossier Syst\217me est propre : rien d'inutile n'y est connu.")
         : items == said ? say("Nothing useless here. But these are useful, and not at work:", "Rien d'inutile ici. Mais ceux-ci sont utiles, et ne sont pas en service :")
         : said ? say("! : useful, and not at work. The others are of no use here: those ticked go to", "! : utile, et pas en service. Les autres ne servent \210 rien ici : ceux qui sont")
         : say("These parts of the System Folder are of no use here. Those ticked go to", "Ces \216l\216ments du Dossier Syst\217me ne servent \210 rien ici. Ceux qui sont"));
    MoveTo(13, 60);
    if (items > said)
        draw(say("the folders \"(Disabled)\"; the next start of the Mac does without them.", "coch\216s iront dans les dossiers \307 d\216sactiv\216s \310 ; effet au prochain d\216marrage."));
    else if (items)
        draw(say("OFF: turn it on in Extensions Manager. MISSING: on your Mac OS CD.", "COUP\203 : \210 cocher dans le Gestionnaire d'extensions. MANQUE : sur votre CD de Mac OS."));
    FrameRect(&list);
    for (short i = top; i < top + SHOWN; i++)
        line(i);
    count();
    DrawControls(window);
    ring = (**go).contrlRect, InsetRect(&ring, -4, -4), PenSize(3, 3), FrameRoundRect(&ring, 16, 16), PenNormal();
}
static void scroll_to(short to) {
    short most = (short)(items > SHOWN ? items - SHOWN : 0);
    to = to < 0 ? 0 : to > most ? most : to;
    if (to == top)
        return;
    top = to, SetControlValue(bar, top);
    for (short i = top; i < top + SHOWN; i++)
        line(i);
}
static pascal void scrolls(ControlHandle c, short part) {
    (void)c;
    scroll_to((short)(top + (part == 20 ? -1 : part == 21 ? 1 : part == 22 ? 1 - SHOWN : part == 23 ? SHOWN - 1 : 0)));
}
static void tell(const char *english, const char *francais, short n) { /* one sentence, OK */
    Str255 text, number;
    pascal_of(text, say(english, francais)), NumToString(n, number);
    if (n < 0)
        number[0] = 0;
    ParamText(number, text, "\p", "\p");
    InitCursor(), Alert(128, NULL);
}
static void ask(short what) { /* 1 set aside, 2 put back, 0 leave */
    short n = what == 1 ? aside() : what == 2 ? bring_back() : 0;
    if (n < 0)
        tell("Its notes cannot be written in Preferences: nothing has been moved.", "Ses notes ne peuvent pas \220tre \216crites dans Pr\216f\216rences : rien n'a \216t\216 d\216plac\216.", -1);
    else if (what == 1)
        tell(" set aside: the next start does without them. If something is missing then, open this program again: Put Back.",
             " mis de c\231t\216 : le prochain d\216marrage s'en passe. S'il vous manque quelque chose alors, rouvrez ce programme : Remettre.", n);
    else if (what == 2)
        tell(" put back, for the next start.", " remis en place, pour le prochain d\216marrage.", n);
}

int main(void) {
    const char *where;
    Rect r;
    Str255 s;
    long dir, v = 0;
    short f, done = 0;
    InitGraf(&qd.thePort), InitFonts(), InitWindows(), InitMenus(), TEInit(), InitDialogs(NULL), InitCursor();
    FlushEvents(everyEvent, 0);
    f = (short)GetScriptManagerVariable(40 /* smRegionCode */);
    french = f == 1 || f == 6 || f == 11 || f == 18 || f == 98; /* France, Belgium, Canada, Switzerland */
#ifdef FRENCH
    french = 1;
#endif
    where = which_machine();
    add("SYSTEM FOLDER CLEANER 1, "), add(where), add(", Mac OS "), Gestalt('sysv', &v), system_version = v;
    add_number((v >> 8 & 15) + (v >> 12 & 15) * 10), add("."), add_number(v >> 4 & 15), add("."), add_number(v & 15);
    add("\rx: ticked at first, ?: shown, your choice, nothing: left alone, unknown or useful; !: useful, and not as it should be");
    if (!machine) {
        tell("This is neither ShapeShiftShaver, nor Basilisk II of ShapeShiftShaver, nor Classic: I do not know what this Mac has, and touch nothing.",
             "Ce n'est ni ShapeShiftShaver, ni son Basilisk II, ni Classic : je ne sais pas ce que ce Mac contient, et je ne touche \210 rien.", -1);
        return 0;
    }
    look();
    f = note(fsRdPerm, &dir), undone = f >= 0;
    if (undone)
        FSClose(f);
    SetRect(&r, 0, 0, WIDE, TALL);
    OffsetRect(&r, (short)((qd.screenBits.bounds.right - WIDE) / 2), (short)((qd.screenBits.bounds.bottom - TALL) / 3 + 20));
    window = NewWindow(NULL, &r, "\pSystem Folder Cleaner", true, 4 /* noGrowDocProc */, (WindowPtr)-1, true, 0);
    SetPort(window);
    SetRect(&r, WIDE - 28, LIST_TOP - 1, WIDE - 12, LIST_TOP + SHOWN * ROW + 1);
    bar = NewControl(window, &r, "\p", true, 0, 0, (short)(items > SHOWN ? items - SHOWN : 0), 16, 0);
    SetRect(&r, WIDE - 133, TALL - 36, WIDE - 17, TALL - 16), pascal_of(s, say("Set Aside", "Mettre de c\231t\216"));
    go = NewControl(window, &r, s, true, 0, 0, 1, 0, 0);
    SetRect(&r, WIDE - 233, TALL - 36, WIDE - 147, TALL - 16), pascal_of(s, say("Cancel", "Annuler"));
    cancel = NewControl(window, &r, s, true, 0, 0, 1, 0, 0);
    SetRect(&r, 13, TALL - 36, 133, TALL - 16), pascal_of(s, say("Put Back", "Remettre"));
    back = NewControl(window, &r, s, true, 0, 0, 1, 0, 0);
    HiliteControl(back, undone ? 0 : 255);
    while (!done) {
        EventRecord e;
        WindowPtr w;
        ControlHandle c;
        if (!WaitNextEvent(everyEvent, &e, 30, NULL))
            continue;
        if (e.what == updateEvt && (WindowPtr)e.message == window)
            BeginUpdate(window), draw_window(where), EndUpdate(window);
        else if (e.what == keyDown || e.what == autoKey) {
            char k = (char)(e.message & 255);
            if ((k == 13 || k == 3) && ticked_items())
                done = 2;
            else if (k == 27 || (e.modifiers & cmdKey && (k == '.' || k == 'q' || k == 'w')))
                done = 1;
            else if (k == 30 || k == 31)
                scroll_to((short)(top + (k == 30 ? -1 : 1)));
        } else if (e.what == mouseDown) {
            short part = FindWindow(e.where, &w);
            if (part == inDrag)
                r = qd.screenBits.bounds, InsetRect(&r, 4, 4), DragWindow(w, e.where, &r);
            else if (part == inGoAway && TrackGoAway(w, e.where))
                done = 1;
            else if (part == inContent && w == window) {
                Point p = e.where;
                GlobalToLocal(&p);
                part = FindControl(p, window, &c);
                if (part && c == bar) {
                    if (part == 129)
                        TrackControl(c, p, NULL), f = GetControlValue(bar), top = (short)(f - 1000), scroll_to(f);
                    else
                        TrackControl(c, p, (ControlActionUPP)NewControlActionProc(scrolls));
                } else if (part && TrackControl(c, p, NULL))
                    done = c == go ? 2 : c == back ? 3 : 1;
                else if (!part && p.h > 12 && p.h < WIDE - 28 && p.v >= LIST_TOP && p.v < LIST_TOP + SHOWN * ROW) {
                    f = (short)(top + (p.v - LIST_TOP) / ROW);
                    if (f < items && item[f].ticked >= 0)
                        item[f].ticked ^= 1, line(f), count();
                }
            }
        }
    }
    if (done > 1)
        SetCursor(*GetCursor(4)), ask((short)(done - 1));
    write_report();
    return 0;
}
