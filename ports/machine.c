/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's machine, src/firmware.c, whole and untouched, compiled from here with its main() renamed
 * and four things added.
 *
 * The page of a machine without a system says what to do here, not in Ptolemy's own menus.
 *
 * A card that only shows a picture. Mac OS X's ATI drivers know the card by its PCI number, and then have it draw everything, the desktop included.
 * Without a renderer, that is a grey screen for ever. So, unless gl/ has one (pp_card_draws): the firmware
 * finds the Radeon it knows and gives it Ptolemy's display driver; then the card takes a number that no ATI driver
 * has, in the device tree (two Forth words before the boot command) and in its registers (once the last byte of the
 * driver is read). Mac OS X then draws with the processor.
 *
 * A network card that loses nothing. It keeps ten packets or so until the guest takes them, and of what came faster half
 * was lost and sent again. The others now wait in the network's queue: the card asks for them as soon as it has room.
 *
 * A USB disk that can be written: a real disk of this computer (usbdisk.cpp). Upstream only reads those it is given.
 *
 * "Restart" in Mac OS X reads the settings again: the program starts anew by itself, as main.c does, not with its old options.
 *
 * A picture that nobody copies, and an alarm that wakes no other thread: see plain_map() and rings(). */
#include "cores.h"
#include "threads.h"
#include "devices.h"
#include "machine.h"
#ifndef PP_M4
#include "gl/context.h"
#include "optics/executor.h"
#endif
#include "net_user.h"
#include "nfs.h"
#include "nvram.h"
#include "platform.h"
#include "radeon.h"
#include "usbdisk.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#include <time.h>
#include <unistd.h>

#ifdef __x86_64__
extern int pp_no_accelerator; /* special.h */
#else
static int pp_no_accelerator;
#endif
static uint8_t pp_fw_read(PtFwCfg *f);
static int pp_nvram_set_of(PtNvram *n, const char *name, const char *value);
static PtNetIo pp_user_net_io(PtUserNet *h);
static int start_anew(const char *path, char *const *options) {
    char *alone[] = {(char *)path, NULL};
    pp_cores_free();
#ifndef PP_M4
    pp_keep_size(); /* host_sdl.c */
#endif
    return execv(path, getenv("PP_SETTINGS") ? alone : options);
}
#define pt_fw_read pp_fw_read
#define pt_nvram_set_of pp_nvram_set_of
#define pt_user_net_io pp_user_net_io
#undef execv
#define execv start_anew
static int pp_to_write;      /* the USB disk being put in is one to be written */
static PtBlock *pp_written;
static PtBlock *pp_block_open(const char *path, int writable, PtEvent *done) {
    int real = !writable && pp_to_write && !strncmp(path, "/dev/fd/", 8);
    PtBlock *b = pt_block_open(path, real ? 1 : writable, done);
    pp_written = real ? b : pp_written;
    return b;
}
static void pp_service(PtDevices *d, uint64_t now);
#define pt_devices_service pp_service
static int pp_devices_close(PtDevices *d);
#define pt_devices_close pp_devices_close
static int pp_nap(PtEvent *e, uint64_t seen, uint64_t ns);
#define pt_event_wait pp_nap
#ifndef PP_M4 /* its picture is always the card's */
static int pp_radeon_create(PtRadeon **out, const PtRadeonConfig *theirs);
#define pt_radeon_create pp_radeon_create
#define pt_radeon_frame_acquire pp_picture
#endif
#ifndef PP_M4 /* its window is upstream's */
static uint64_t pp_radeon_service(PtRadeon *d, uint64_t now);
#define pt_radeon_service pp_radeon_service
#endif
static int pp_display_mode(PtRadeon *d, unsigned w, unsigned h, unsigned depth, uint32_t *offset);
#define pt_radeon_display_mode pp_display_mode
#ifdef __linux__
static void pp_signal(PtEvent *e);
#define pt_event_signal pp_signal
#endif
#ifdef MADV_HUGEPAGE /* the Mac's memory by pages of 2 MB, also where Linux gives them only when asked (Ubuntu) */
#define pt_nvram_init(n) (madvise(ram, guest_ram_bytes, MADV_HUGEPAGE), pt_nvram_init(n))
#endif
struct CPU;
static void pp_released(struct CPU *c);
#define PP_RELEASED pp_released
#define pt_block_open pp_block_open
#define pt_devices_storage(d, block, read_only, old) pt_devices_storage(d, block, (read_only) && !((block) && (block) == pp_written), old)
#define main pt_engine_main
#include "../src/firmware.c"
#undef main
#undef pt_fw_read
#undef pt_nvram_set_of
#undef pt_user_net_io
#undef pt_radeon_create
#undef pt_radeon_service
#undef pt_radeon_frame_acquire
#undef pt_radeon_display_mode
#undef pt_event_signal
#undef pt_event_wait

#ifdef __linux__
/* The G4's alarm: the next time that it, or a device, needs its attention. Upstream has a thread that sleeps until then and
 * wakes the G4's; and it is itself woken each time the alarm is set. That is three wake-ups for one, on two cores, a thousand
 * times a second with a Mac at rest. Here the G4's thread sleeps until its own alarm; while it works, the system's timer
 * interrupts it, where it is. That thread stays, asleep, for the end. Each G4 has its own; one may set another's. */
static int own_alarm(void) { /* PP_ALARM=0: upstream's, to compare */
    static int on = -1;
    return on < 0 ? on = !getenv("PP_ALARM") || atoi(getenv("PP_ALARM")) : on;
}
static struct {
    timer_t timer;
    _Atomic int there, rung, asleep; /* rung: since it was set */
    _Atomic uint64_t set_for;        /* what the timer, or the sleeper, waits for; UINT64_MAX: nothing; 0: it has rung, and must be set
                                        even for the same time */
} own[PT_SMP_MAX];
static void rings(int k, int signal) {
    own[k].rung = signal;
    own[k].set_for = 0;
    atomic_store(&alarm_of[k], UINT64_MAX);
    atomic_store_explicit(&cpu_of[k]->irq, 1, memory_order_release);
}
static void on_ring(int signal, siginfo_t *i, void *x) {
    (void)signal, (void)x;
    rings(i->si_value.sival_int, 1);
}
static void set_timer(int k, uint64_t at) { /* UINT64_MAX: none */
    if (at == own[k].set_for)
        return;
    own[k].set_for = at; /* before: it may ring at once */
    timer_settime(own[k].timer, TIMER_ABSTIME, &(struct itimerspec){.it_value = {.tv_sec = at == UINT64_MAX ? 0 : (time_t)(at / 1000000000), .tv_nsec = at == UINT64_MAX ? 0 : (long)(at % 1000000000)}}, NULL);
}
static void timer_here(int k) { /* by the thread that it interrupts */
    if (own[k].there)
        return;
    struct sigevent e = {.sigev_notify = SIGEV_THREAD_ID, .sigev_signo = SIGRTMIN + 4, .sigev_value.sival_int = k};
    e._sigev_un._tid = (pid_t)syscall(SYS_gettid);
    struct sigaction ring = {.sa_sigaction = on_ring, .sa_flags = SA_RESTART | SA_SIGINFO};
    sigaddset(&ring.sa_mask, SIGRTMIN + 6); /* threads.c looks after it, where the thread was */
    sigaction(SIGRTMIN + 4, &ring, NULL);
    if (timer_create(CLOCK_MONOTONIC, &e, &own[k].timer))
        fatal("the G4's timer");
    own[k].there = 1;
}
static void pp_signal(PtEvent *e) {
    if (e != &alarm_event || !own_alarm()) {
        pt_event_signal(e);
        return;
    }
    int me = pt_smp_self(), end = atomic_load(&stop_timer);
    timer_here(me);
    for (int k = 0; k < PT_SMP_MAX; k++)
        if (own[k].there) {
            uint64_t at = end ? UINT64_MAX : atomic_load(&alarm_of[k]);
            if (k == me)
                own[k].rung = 0;
            if (!own[k].asleep)
                set_timer(k, at);
            else if (at < own[k].set_for) /* its sleep is too long now */
                pt_event_signal(&wake_of[k]);
        }
    if (end)
        pt_event_signal(e);
}
static int pp_wait(PtEvent *e, uint64_t seen, uint64_t ns) {
    int k = (int)(e - wake_of);
    if (e < wake_of || e >= wake_of + PT_SMP_MAX || !own_alarm())
        return pt_event_wait(e, seen, ns);
    timer_here(k);
    if (ns == UINT64_MAX)
        set_timer(k, UINT64_MAX);
    own[k].asleep = ns == UINT64_MAX; /* before the look at the alarm: who changes it looks here after */
    uint64_t at = atomic_load(&alarm_of[k]), now = host_ns(), left = at == UINT64_MAX ? at : at > now ? at - now : 0;
    if (ns != UINT64_MAX) /* slowed down, or in pause */
        return pt_event_wait(e, seen, left < ns ? left : ns);
    own[k].set_for = at;
    /* it has rung after idle() looked, maybe just before "at" was read, which is then "never": in this order, or it sleeps for ever */
    int woken = own[k].rung || atomic_load(&alarm_of[k]) < at ? 1 : pt_event_wait(e, seen, left);
    own[k].asleep = 0;
    rings(k, 0); /* whatever woke it, the alarm is set anew */
    return woken;
}
#else
#define pp_wait pt_event_wait
#endif

/* Two faults of Mac OS X 10.4.11's kernel that two real G4s hardly ever meet, and ours do; mended in memory when a G4 starts, and only in a kernel
 * that is that one to the letter. PP_MEND=0: as Apple left it. */
static uint32_t word(CPU *c, uint32_t at) {
    const uint8_t *p = pmem(c, at, 4);
    return p ? be32(p) : 0;
}
/* A thread that closes a file which another one watches in select() wakes that one, if it sleeps: but it may be just about to, and nobody will tell it
 * again. Both then wait for ever, and the shutdown for them, 100 s: mDNSResponder, one time in six. fileproc_drain() asks once more whenever its
 * msleep() ends; the time it gives, none, becomes two words of the kernel that say 0.57 ms. */
static int mend_close(CPU *c) {
    enum { DRAIN = 0x2608c4, WORDS = 30, HOW_LONG = DRAIN + 4 * 25, TIME = 0x334c48 };
    uint64_t sum = UINT64_C(14695981039346656037);
    for (uint32_t i = 0; i < WORDS; i++)
        sum = (sum ^ word(c, DRAIN + 4 * i)) * UINT64_C(1099511628211);
    if (sum != UINT64_C(0xfb88880c095c8e56) || word(c, TIME) || word(c, TIME + 4) != 567216)
        return 0;
    wbe32(pmem(c, HOW_LONG, 4), 0x38fa0000 | (TIME & 0xffff)); /* li r7,0: addi r7,r26,..., which holds 0x330000 */
    c->icbi_ea[0] = DRAIN, c->icbi_n = 1, c->cgen++;
    return 1;
}
/* A G4 that has just started has no next tick (sysclk_init comes last): the kernel reads 0, "sooner than any alarm", and does not set the alarm of a
 * thread that wants to sleep for a millisecond there. It sleeps until the G4's decrementer has gone all the way round, 86 s, and Tiger's start with
 * it: one time in ten with four G4s. Its next tick becomes "never", as cpu_start() has just written of its next alarm. */
static int mend_start(CPU *c) {
    uint32_t entry = word(c, 0xf8), own = word(c, 0xf0) == 1 && word(c, 0xf4) == 0x92160 && !word(c, entry) ? word(c, entry + 4) : 0; /* ResetHandler; PerProcTable */
    if (!own || ~word(c, own + 88) || ~word(c, own + 92) || word(c, own + 328) || word(c, own + 332))
        return 0;
    memset(pmem(c, own + 328, 8), 0xff, 8);
    return 1;
}
static void pp_released(CPU *c) {
    const char *no = getenv("PP_MEND");
    if (no && !atoi(no))
        return;
    int start = mend_start(c), close = mend_close(c);
    if (start || close)
        fprintf(stderr, "machine: Tiger's kernel, mended in memory:%s%s\n", start ? " this G4 has its alarms from its first moment" : "",
            close ? "; who closes a file wakes who watches it" : "");
}

/* The setting "jitcounters": also how long the G4 slept, and a line every ten seconds (translator.c). */
#ifdef __x86_64__
void pp_counters(uint64_t services, uint64_t naps, uint64_t asleep_ns, uint64_t gap_ns);
#else
static void pp_counters(uint64_t services, uint64_t naps, uint64_t asleep_ns, uint64_t gap_ns) { /* since the start; the longest time without us */
    fprintf(stderr, "G4: %llu services, %llu sleeps, %.1f s asleep; at most %.1f ms alone\n", (unsigned long long)services, (unsigned long long)naps,
            asleep_ns / 1e9, gap_ns / 1e6);
}
#endif
static uint64_t services, naps, asleep_ns;
static int counted(void) {
    static int on = -1;
    return on < 0 ? on = env_on("PT_PROFILE") : on;
}
static int pp_nap(PtEvent *e, uint64_t seen, uint64_t ns) {
    static _Thread_local int named;
    if (!named && e >= wake_of && e < wake_of + PT_SMP_MAX)
        named = 1, pp_thread((const char *[]){"G4 1", "G4 2", "G4 3", "G4 4"}[e - wake_of]);
    uint64_t began = e == &wake_of[0] && counted() ? host_ns() : 0;
    int woken = pp_wait(e, seen, ns);
    if (began)
        naps++, asleep_ns += host_ns() - began;
    return woken;
}

static PtNetIo from_network;
static int receive_with_room(void *opaque, uint8_t *frame, unsigned n) { /* the RTL8139's registers: RCR 0x44, CAPR 0x38 */
    uint32_t size = 8192u << (pt_read_le(network.reg + 0x44, 4) >> 11 & 3);
    uint32_t taken = (uint32_t)pt_read_le(network.reg + 0x38, 2) + 16;
    return ((taken - network.producer - 1) & (size - 1)) < 1600 ? 0 : from_network.receive(opaque, frame, n);
}
static PtNetIo pp_user_net_io(PtUserNet *h) {
    PtNetIo io = from_network = pt_user_net_io(h);
    if (!network_gmac)
        io.receive = receive_with_room;
    return io;
}

#ifdef PP_M4 /* upstream's renderer for Metal is there */
int pp_card_draws = 1;
#else
int pp_card_draws; /* host_sdl.c: gl/ found an OpenGL that can */
#endif
static int picture_only(void) { return RADEON_ON_BUS && !pp_card_draws; }
/* The picture that the processor draws, in millions of colours: its memory is the guest's for good, and the window reads it in
 * place. Upstream lends this memory 16 KB at a time and takes it back at each picture, since a card may draw there too: two
 * copies, a third for the window, and all that the translator knew of its pages forgotten, 60 times a second; a sixth of the
 * G4's time when a window moves. 256 colours and thousands have another address in the same memory. */
#ifndef PP_M4
static uint8_t *_Atomic plain;
static PtRadeonConfig its;
static PRegion plain_region; /* the interpreter's way to it, that upstream leaves to the card, which then answers 0 */
static void plain_known(CPU *c) {
    for (int k = 0; k < PT_SMP_MAX; k++) {
        CPU *o = k ? cpu_of[k] : c;
        if (o)
            o->preg[3] = plain_region, o->npreg = plain_region.host ? 4 : 3;
    }
}
static void plain_map(void *cpu, uint8_t *memory, size_t n, int enable) {
    its.direct_map(cpu, memory, n, enable);
    plain_region = enable ? (PRegion){vram_mapped, n, memory, 0} : (PRegion){0};
    plain_known(cpu);
    atomic_store(&plain, enable ? memory : NULL);
}
static int plain_protect(void *cpu, uint64_t at, uint64_t n, unsigned rights) {
    return atomic_load(&plain) ? 0 : its.vram_protect(cpu, at, n, rights);
}
static int in_place(void *x, PtRadeon *d, uint64_t at, uint32_t w, uint32_t h, uint32_t line, void **handle, void **texture) {
    (void)x, (void)d, (void)at, (void)w, (void)h, (void)line, (void)handle;
    return (*texture = atomic_load(&plain)) ? OPTICS_FRAME_READY : OPTICS_FRAME_NONE;
}
static int pp_radeon_create(PtRadeon **out, const PtRadeonConfig *theirs) {
    PtRadeonConfig c = its = *theirs;
    if (picture_only() && c.direct_map) {
        c.direct_map = plain_map, c.vram_protect = plain_protect;
        c.cp_thread = 0; /* the card has no orders to follow */
        optics_frontend_set_executor(&(OpticsExecutor){.frame = in_place});
    }
    return pt_radeon_create(out, &c);
}
int pp_picture(PtRadeon *d, PtRadeonFrame *f) { /* machine.h */
    int there = pt_radeon_frame_acquire(d, f);
    uint8_t *memory = there ? atomic_load(&plain) : NULL;
    uint32_t at = memory ? optics_frontend_register(d, 0x224) : 0; /* CRTC_OFFSET */
    if (memory && !voodoo_enabled && !vsa_enabled && at + (uint64_t)f->line * f->height <= radeon_memory.vram)
        f->pixels = memory + at, f->metal_texture = NULL, f->big_endian = 1;
    return there;
}
#endif
#ifndef PP_M4
/* The window looks when there is something to see: at the card's vertical blank, and when a picture comes after it. */
static uint64_t pp_radeon_service(PtRadeon *d, uint64_t now) {
    static uint64_t blank, pictures;
    uint64_t next = pt_radeon_service(d, now), n = optics_frontend_pictures(d);
    if (n != pictures || now / 16666667 != blank)
        pictures = n, blank = now / 16666667, pp_look();
    return next;
}
#endif
/* The size of the screen set in our settings holds (issue 8 of Ptolemy-Ports). Mac OS X keeps the size chosen in it for each
 * monitor, and went back to it at the desktop. It knows a monitor without a name by a number, that the display's driver is asked
 * for (cscGetConnection) and upstream's does not tell: 717 then, "unknown". Here a size has its own number, and another each time
 * it is chosen in the settings (PP_MONITOR): a new monitor, that starts with that size, whatever Mac OS X remembers of the
 * others. The first 1024x768 stays 717. These words go after the driver's code, which begins by a branch to them; the branch
 * back is to its second instruction. */
static const uint8_t *with_monitor(const uint8_t *old, uint32_t *length) {
    static const uint32_t number[] = {
        0x2c060005, 0x40820038, 0xa125001a, 0x2c09000c, 0x4082002c, /* cmpwi 6,5; bne; lhz 9,26(5); cmpwi 9,12; bne: another call */
        0x8125001c, 0x38600000, 0x90690008, 0x9069000c,             /* lwz 9,28(5): the answer; li 3,0; stw 3,8(9); stw 3,12(9) */
        0x3c000001, 0x60000700, 0x90090000,                         /* lis 0,1; ori 0,0,0x700 + the number; stw 0,0(9) */
        0x38000007, 0x90090004, 0x4e800020,                         /* li 0,7: all sizes good, a number as Apple gives them; stw 0,4(9); blr */
        0x7c481378, 0};                                             /* mr 8,2: the driver's first one; b */
    static uint8_t made[8192];
    const PtBootMode *m = pt_boot_mode(getenv("PT_EDID_MODE"));
    const char *chosen = getenv("PP_MONITOR");
    uint32_t times = chosen ? (uint32_t)atoi(chosen) : 0, code = 128, size = *length > 68 ? be32(old + 40 + 8) : 0, add = (sizeof number + 15) & ~15u;
    if (!m || (m->width == 1024 && m->height == 768 && !times) || !size || code + size + 4 > *length || *length + add > sizeof made ||
        be32(old + 40 + 20) != code || be32(old + code) != number[15])
        return old;
    memcpy(made, old, code + size);
    memcpy(made + code + size + add, old + code + size, *length - code - size);
#define WORD(at, v) for (uint32_t w = (v), b = 0; b < 4; b++) made[(at) + b] = (uint8_t)(w >> (24 - 8 * b))
    for (unsigned i = 0; i < 3; i++)
        WORD(40 + 8 + 4 * i, size + sizeof number); /* the container's list of parts: the code is longer, the two others further */
    for (unsigned i = 1; i < 3; i++)
        WORD(40 + 28 * i + 20, be32(old + 40 + 28 * i + 20) + add);
    WORD(code, 0x48000000 | size);
    for (unsigned i = 0; i < 17; i++)
        WORD(code + size + 4 * i, i == 10 ? number[i] | (0x80 + (m->width / 8 * 3 + m->height / 2 + times * 29) % 127) :
                                  i == 16 ? 0x48000000 | ((4 - size - 64) & 0x3fffffc) : number[i]);
#undef WORD
    *length += add;
    return made;
}
static uint8_t pp_fw_read(PtFwCfg *f) {
    static int known;
    if (f->selector == PT_FW_BLOB && f->blob && !known++)
        f->blob = with_monitor(f->blob, &f->blob_len);
    uint8_t v = pt_fw_read(f);
    if (f->selector == PT_FW_BLOB && f->offset == f->blob_len + 4 && picture_only()) {
        pt_write_le(config[14], 4, 0x00021002); /* ATI, and a device 2 that never was */
        pt_write_le(config[14] + 0x2c, 4, 0x00021002);
        pp_no_accelerator = 1;
    }
    return v;
}
/* The first mode's rows are of whole 64 pixels, as those of the others: Tiger's ATI driver draws so, and with rows as long as a
 * picture of 1360 or 1440 pixels the whole screen came out slanted. (Upstream rounds the picture's width to 64 instead.) The
 * firmware is told just before it starts the system, by the interface that upstream's set-colors uses (ptolemy-radeon.fs). */
static int pp_display_mode(PtRadeon *d, unsigned w, unsigned h, unsigned depth, uint32_t *offset) {
    int e = pt_radeon_display_mode(d, w, h, depth, offset);
    uint8_t row[4];
    pt_write_le(row, 4, (w + 63) / 64 * 8);
    return e || (depth & 255) != 32 ? e : pt_radeon_mmio(d, 0x22c, row, 4, 1); /* CRTC_PITCH */
}
static int pp_nvram_set_of(PtNvram *n, const char *name, const char *value) {
    static const char number[] = ": pp2 \" screen\" find-package if >r 2 encode-int \" device-id\" r@ encode-property "
                                 "2 encode-int \" subsystem-id\" r> encode-property then ; pp2 ";
    /* Apple's platform driver counts batteries in the power manager's "prim-info", its own looks for a node of that name (battery.c). */
    static const char battery[] = ": pp4 \" /pci/mac-io/via-pmu\" find-package if active-package! new-device \" battery\" device-name finish-device then "
                                  "\" /pci/mac-io/via-pmu/power-mgt\" find-package if \" prim-info\" rot get-package-property 0= if drop h# 19 + 1 swap c! then then "
                                  "device-end ; pp4 ";
    static const char theirs[] = "Shut down, then make a new machine with a bootable CD image (File > New Machine Without a System).",
                      ours[] = "Drop a Mac OS X disk made by Ptolemy (a copy), or a CD image, on this window.";
    static char with[4096], rows[512];
    const PtBootMode *m = pt_boot_mode(getenv("PT_EDID_MODE"));
    if (m && m->width % 64 && RADEON_ON_BUS)
        snprintf(rows, sizeof rows, ": pp3 d# %u dup to line-bytes encode-int \" screen\" find-package if >r \" linebytes\" r> encode-property else 2drop then ; "
                                    ": ppv h# 1ce iow! h# 1d0 iow! ; pp3 d# %u 6 ppv d# %u 1 ppv d# %u 2 ppv d# 32 3 ppv 1 4 ppv ",
                 (m->width + 63) / 64 * 256, (m->width + 63) / 64 * 64, m->width, m->height);
    if (strcmp(name, "boot-command") || (size_t)snprintf(with, sizeof with, "%s%s%s%s", rows, picture_only() ? number : "",
                                                         pp_battery_look() ? battery : "", value) >= sizeof with)
        return pt_nvram_set_of(n, name, value);
    char *text = strstr(with, theirs);
    if (text) {
        memcpy(text, ours, sizeof ours - 1);
        memmove(text + sizeof ours - 1, text + sizeof theirs - 1, strlen(text + sizeof theirs - 1) + 1);
    }
    return pt_nvram_set_of(n, name, with);
}
uint8_t *pp_guest_ram(uint64_t *size) { /* nfs.c */
    *size = guest_ram_bytes;
    return cpu0 ? cpu0->preg[0].host : NULL;
}
#undef pt_devices_service
#undef pt_devices_close
/* More USB disks than upstream's one, on ports of their own: slot 2, a state of the history or the Tools' disc, on the port that
 * upstream keeps for a camera; slots 3 to 9, the other disks of the list (disks.c), on ports that it does not have. */
void pp_block_hold(PtBlock *b, int on); /* block.c */
int pp_block_writable(const PtBlock *b);
static struct {
    PtUsbMsc usb;
    _Atomic(PtMedia *) wanted;
    PtMedia *here;
} pp_more[PP_MEDIA_SLOTS - 2];
_Static_assert(PT_OHCI_PORTS >= PP_MEDIA_SLOTS + 2, "a port for each slot: ports/Makefile");
static unsigned pp_ports = 5;
void pp_media_room(int slots) { pp_ports = (unsigned)slots + 2; } /* usbdisk.h */
static void pp_more_service(PtDevices *d, unsigned i) {
    PtOhci *o = &d->usb;
    const unsigned port = 4 + i;
    PtScsi *s = &pp_more[i].usb.scsi;
    PtBlock *old = NULL;
    if (pt_usb_msc_service(&pp_more[i].usb))
        d->service_requested = 1;
    PtMedia *m = atomic_load(&pp_more[i].wanted);
    if (!m || !pt_usb_msc_quiescent(&pp_more[i].usb) || pt_scsi_media(s, m->block, m->block && !pp_block_writable(m->block), &old))
        return;
    if (m->block)
        pt_block_set_kick(m->block, &cpu0->irq);
    o->device[port] = m->block ? pt_usb_msc_device(&pp_more[i].usb) : (PtUsbDevice){0};
    o->ports[port] = 0x10100 | (m->block != NULL);
    o->reset_ticks[port] = 0;
    o->default_port = o->default_port == (int)port ? -1 : o->default_port;
    o->reg[3] |= 0x40;
    o->irq(o->opaque, !!(o->reg[4] & 0x80000000u && o->reg[3] & o->reg[4] & 0x7fffffffu));
    media_release_later(pp_more[i].here);
    pp_more[i].here = m;
    atomic_store(&pp_more[i].wanted, NULL); /* last: the slot is free for pp_media() */
    d->service_requested = 1;
}
static int pp_devices_close(PtDevices *d) { /* the machine has stopped: what it wrote is in the files, and they are let go */
    for (unsigned i = 0; i < PP_MEDIA_SLOTS - 2; i++) {
        media_release(atomic_exchange(&pp_more[i].wanted, NULL));
        media_release(pp_more[i].here), pp_more[i].here = NULL;
    }
    return pt_devices_close(d);
}
static void pp_service(PtDevices *d, uint64_t now) {
    static int ready;
    static uint64_t line, last, gap; /* the longest time without us: more than a few ms, and the Mac's clock stands still */
    gap = last && now - last > gap ? now - last : gap, last = now;
    services++;
    pp_battery_tell(&d->pmu);
    if (!cpu_of[1]) /* several G4s: Linux's affair */
        pp_cores();
#ifndef PP_M4
    if (d->audio && !atomic_load_explicit(&d->pcm.stopped, memory_order_relaxed))
        pp_sound_wanted(d->audio_max_gap_ns);
#endif
    if (counted()) {
        pp_seen();
        if (now - line >= 10000000000) {
            line = now, pp_counters(services, naps, asleep_ns, gap), pp_threads(), gap = 0;
#ifndef PP_M4
            pp_gl_spent();
#endif
        }
    }
    PtOhci *o = &d->usb;
    if (!ready) {
        ready = 1, pt_ohci_camera(o, &(PtUsbDevice){0});
        for (o->nports = pp_ports, o->reg[18] += pp_ports - 5; pp_ports > 5; pp_ports--)
            o->ports[pp_ports - 1] = 0x100;
        for (unsigned i = 0; i < PP_MEDIA_SLOTS - 2; i++)
            pt_usb_msc_init(&pp_more[i].usb);
#ifndef PP_M4
        plain_known(cpu0); /* main() has told the processors of the memory alone, after the card was made */
#endif
    }
    for (unsigned i = 0; i + 4 < o->nports; i++)
        pp_more_service(d, i);
    pt_devices_service(d, now);
}
int pp_media(const char *path, int slot, int write) { /* usbdisk.h. Mac OS X offers to erase a disk that it cannot read */
    if (slot >= 2) {
        PtMedia *m = calloc(1, sizeof *m), *none = NULL;
        if (!m || (path && !(m->block = pt_block_open(path, write, &wake_of[0])))) {
            free(m);
            return errno ? errno : EIO;
        }
        if (atomic_compare_exchange_strong(&pp_more[slot - 2].wanted, &none, m))
            return 0;
        media_release(m);
        return EBUSY;
    }
    if (path && pt_block_media(path) != PT_MEDIA_DISK)
        return EINVAL;
    pp_to_write = write;
    int e = media_change(path, slot);
    pp_to_write = 0;
    return e;
}
int pp_media_state(int slot) {
    if (slot >= 2 && atomic_load(&pp_more[slot - 2].wanted))
        return PP_MEDIA_THERE; /* on its way */
    PtMedia *m = slot >= 2 ? pp_more[slot - 2].here : media_now[slot];
    PtScsi *s = slot >= 2 ? &pp_more[slot - 2].usb.scsi : &peripherals.storage.scsi;
    return !m || !m->block ? PP_MEDIA_NONE : !s->present ? PP_MEDIA_EJECTED : PP_MEDIA_THERE;
}
void pp_disk_hold(int on) { /* history.h */
    static PtBlock *held;
    if (on)
        held = peripherals.block;
    if (held)
        pp_block_hold(held, on);
}
void pp_pause(int on) { /* usbdisk.h */
    atomic_store(&pause_request, on);
    if (cpu0)
        atomic_store(&cpu0->irq, 1);
    pt_event_signal(&wake_of[0]);
}
int pp_stopping(void) { return atomic_load(&stand_stop); }
