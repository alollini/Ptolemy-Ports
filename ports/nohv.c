/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the translator (epicycle/jit_x86_64.c) as ordinary code. On macOS hvf_x86_64.c can also run it inside
 * a virtual machine (Intel VT-x) and answers these questions; here there is none, on any system. */
#include "exec_backend.h"

void pt_hv_set_disabled(int off) { (void)off; }
int pt_x64_hvf_active(void) { return 0; }
int pt_x64_hvf_has_fma3(void) { return 0; }
int pt_x64_hvf_has_pcid(void) { return 0; }
int pt_x64_hvf_has_invpcid(void) { return 0; }
void pt_x64_hvf_set_flush_tramp(uint64_t gva, uint32_t len) { (void)gva, (void)len; }
void pt_x64_hvf_flush_counts(uint64_t *a, uint64_t *b, uint64_t *c) { *a = *b = *c = 0; }
void pt_x64_hvf_pool_counts(uint64_t *a, uint64_t *b, uint64_t *c) { *a = *b = *c = 0; }
uint64_t pt_x64_hvf_direct_mmio_count(void) { return 0; }
void *pt_x64_hvf_code_buf(size_t *size, int64_t *delta) { return (void)size, (void)delta, NULL; }
void *pt_x64_hvf_l2_buf(const CPU *c, uint64_t *gva) { return (void)c, (void)gva, NULL; }
void pt_x64_hvf_get_tsc_cal(uint64_t *a, uint64_t *b, uint64_t *c) { *a = *b = *c = 0; }
uint64_t pt_x64_hvf_cpu_gva(const CPU *c) { return (void)c, 0; }
uint64_t pt_x64_hvf_shared_gva(const CPU *c, void **host) { return (void)c, (void)host, 0; }
void pt_x64_hvf_notify_mmu(CPU *c, int all, int tlbie) { (void)c, (void)all, (void)tlbie; }
void pt_x64_hvf_queue_tlbie(const CPU *c, uint32_t set, int all) { (void)c, (void)set, (void)all; }
void pt_x64_hvf_tlbsync(CPU *c) { (void)c; }
int pt_x64_hvf_enter(CPU *c, uint64_t gva, int64_t budget) { return (void)c, (void)gva, (void)budget, -1; }
void pt_x64_hvf_kick(const CPU *c) { (void)c; }
