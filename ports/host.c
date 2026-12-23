/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the host services every port answers the same way. What macOS alone offers is "not here": the machine
 * already copes with each of them missing. */
#include "camera_macos.h"
#include "net.h"
#include "pt_video.h"
#include "pt_vsa100_gpu.h"
#include "web.h"
#include <errno.h>

/* The Voodoo 5's triangles: drawn by the CPU's reference path until there is a renderer for them. */
int pt_vsa100_metal(PtVsaGpuBackend *b) {
    (void)b;
    return 0;
}
/* The gateway that fetches HTTPS pages for old browsers: port 0, none. */
uint16_t pt_web_start(void) { return 0; }
/* The Mac's camera. */
PtUvcSource pt_camera_macos_source(void) {
    PtUvcSource none = {0};
    return none;
}
/* The host's H.264 decoder for the guest's QuickTime (asked for on macOS alone): without it the guest decodes. */
const PtVideoBackend *pt_video_macos(void) { return NULL; }
/* vmnet (--network-shared, --network-socket): use --network-user, the engine's own network, on every system. */
PtNetHost *pt_net_host_open(PtEvent *wake, _Atomic uint32_t *kick, uint8_t mac[6], int *status) {
    (void)wake, (void)kick, (void)mac;
    *status = ENOTSUP;
    return NULL;
}
PtNetHost *pt_net_host_socket(const char *path, PtEvent *wake, _Atomic uint32_t *kick, uint8_t mac[6], int *status) {
    (void)path;
    return pt_net_host_open(wake, kick, mac, status);
}
PtNetIo pt_net_host_io(PtNetHost *h) {
    (void)h;
    PtNetIo none = {0};
    return none;
}
int pt_net_host_close(PtNetHost *h) {
    (void)h;
    return 0;
}
#ifdef PT_INTERP_ONLY
/* No translator in this build: nothing to turn off. */
void pt_hv_set_disabled(int disabled) { (void)disabled; }
#endif
