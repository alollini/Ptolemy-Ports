/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's machine, src/firmware.c, whole and untouched, compiled from here with its main() renamed
 * and one thing added: a card that only shows a picture.
 *
 * Mac OS X's ATI drivers know the card by its PCI number, and then have it draw everything, the desktop included.
 * Where the ports have no renderer yet, that is a grey screen for ever. So, unless PP_CARD is "radeon": the firmware
 * finds the Radeon it knows and gives it Ptolemy's display driver; then the card takes a number that no ATI driver
 * has, in the device tree (two Forth words before the boot command) and in its registers (once the last byte of the
 * driver is read). Mac OS X then draws with the processor. */
#include "nvram.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t pp_fw_read(PtFwCfg *f);
static int pp_nvram_set_of(PtNvram *n, const char *name, const char *value);
#define pt_fw_read pp_fw_read
#define pt_nvram_set_of pp_nvram_set_of
#define main pt_engine_main
#include "../src/firmware.c"
#undef main
#undef pt_fw_read
#undef pt_nvram_set_of

static int picture_only(void) {
    const char *card = getenv("PP_CARD");
    return RADEON_ON_BUS && (!card || strcmp(card, "radeon"));
}
static uint8_t pp_fw_read(PtFwCfg *f) {
    uint8_t v = pt_fw_read(f);
    if (f->selector == PT_FW_BLOB && f->offset == f->blob_len + 4 && picture_only()) {
        pt_write_le(config[14], 4, 0x00021002); /* ATI, and a device 2 that never was */
        pt_write_le(config[14] + 0x2c, 4, 0x00021002);
    }
    return v;
}
static int pp_nvram_set_of(PtNvram *n, const char *name, const char *value) {
    static const char number[] = ": pp2 \" screen\" find-package if >r 2 encode-int \" device-id\" r@ encode-property "
                                 "2 encode-int \" subsystem-id\" r> encode-property then ; pp2 ";
    static char with[4096];
    if (strcmp(name, "boot-command") || !picture_only() ||
        (size_t)snprintf(with, sizeof with, "%s%s", number, value) >= sizeof with)
        return pt_nvram_set_of(n, name, value);
    return pt_nvram_set_of(n, name, with);
}
