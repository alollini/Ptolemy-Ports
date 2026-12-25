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
 * "Restart" in Mac OS X reads the settings again: the program starts anew by itself, as main.c does, not with its old options. */
#include "devices.h"
#ifndef PP_M4
#include "gl/context.h"
#endif
#include "net_user.h"
#include "nfs.h"
#include "nvram.h"
#include "platform.h"
#include "usbdisk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
static int pp_nap(PtEvent *e, uint64_t seen, uint64_t ns);
#define pt_event_wait pp_nap
#define pt_block_open pp_block_open
#define pt_devices_storage(d, block, read_only, old) pt_devices_storage(d, block, (read_only) && !((block) && (block) == pp_written), old)
#define main pt_engine_main
#include "../src/firmware.c"
#undef main
#undef pt_fw_read
#undef pt_nvram_set_of
#undef pt_user_net_io
#undef pt_event_wait

/* The setting "jitcounters": also how long the G4 slept, and a line every ten seconds (translator.c). */
#ifdef __x86_64__
void pp_counters(uint64_t naps, uint64_t asleep_ns);
#else
#define pp_counters(naps, asleep_ns) (void)0
#endif
static uint64_t naps, asleep_ns;
static int counted(void) {
    static int on = -1;
    return on < 0 ? on = env_on("PT_PROFILE") : on;
}
static int pp_nap(PtEvent *e, uint64_t seen, uint64_t ns) {
    uint64_t began = e == &wake && counted() ? host_ns() : 0;
    int woken = pt_event_wait(e, seen, ns);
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
static int pp_nvram_set_of(PtNvram *n, const char *name, const char *value) {
    static const char number[] = ": pp2 \" screen\" find-package if >r 2 encode-int \" device-id\" r@ encode-property "
                                 "2 encode-int \" subsystem-id\" r> encode-property then ; pp2 ";
    static const char theirs[] = "Shut down, then make a new machine with a bootable CD image (File > New Machine Without a System).",
                      ours[] = "Drop a Mac OS X disk made by Ptolemy (a copy), or a CD image, on this window.";
    static char with[4096];
    if (strcmp(name, "boot-command") ||
        (size_t)snprintf(with, sizeof with, "%s%s", picture_only() ? number : "", value) >= sizeof with)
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
/* A second USB disk, for a state of the history: a real one may be there too, and upstream has one. On the port that it keeps
 * for a camera. */
static PtUsbMsc pp_usb;
static _Atomic(PtMedia *) pp_wanted;
static PtMedia *pp_here;
static void pp_service(PtDevices *d, uint64_t now) {
    static int ready;
    static uint64_t line;
    if (counted() && now - line >= 10000000000)
        line = now, pp_counters(naps, asleep_ns);
    PtOhci *o = &d->usb;
    PtBlock *old = NULL;
    if (!ready)
        ready = 1, pt_usb_msc_init(&pp_usb), pt_ohci_camera(o, &(PtUsbDevice){0});
    if (pt_usb_msc_service(&pp_usb))
        d->service_requested = 1;
    PtMedia *m = atomic_load(&pp_wanted);
    if (m && pt_usb_msc_quiescent(&pp_usb) && !pt_scsi_media(&pp_usb.scsi, m->block, 0, &old)) {
        atomic_store(&pp_wanted, NULL);
        if (m->block)
            pt_block_set_kick(m->block, &cpu0->irq);
        o->device[4] = m->block ? pt_usb_msc_device(&pp_usb) : (PtUsbDevice){0};
        o->ports[4] = 0x10100 | (m->block != NULL);
        o->reset_ticks[4] = 0;
        o->default_port = o->default_port == 4 ? -1 : o->default_port;
        o->reg[3] |= 0x40;
        o->irq(o->opaque, !!(o->reg[4] & 0x80000000u && o->reg[3] & o->reg[4] & 0x7fffffffu));
        media_release_later(pp_here);
        pp_here = m;
        d->service_requested = 1;
    }
    pt_devices_service(d, now);
}
int pp_media(const char *path, int slot, int write) { /* usbdisk.h. Mac OS X offers to erase a disk that it cannot read */
    if (slot == 2) {
        PtMedia *m = calloc(1, sizeof *m), *none = NULL;
        if (!m || (path && !(m->block = pt_block_open(path, write, &wake)))) {
            free(m);
            return errno ? errno : EIO;
        }
        if (atomic_compare_exchange_strong(&pp_wanted, &none, m))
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
    PtMedia *m = slot == 2 ? pp_here : media_now[slot];
    PtScsi *s = slot == 2 ? &pp_usb.scsi : &peripherals.storage.scsi;
    return !m || !m->block ? PP_MEDIA_NONE : !s->present ? PP_MEDIA_EJECTED : PP_MEDIA_THERE;
}
void pp_block_hold(PtBlock *b, int on); /* block.c */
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
    pt_event_signal(&wake);
}
int pp_stopping(void) { return atomic_load(&stand_stop); }
