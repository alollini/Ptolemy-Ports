/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the engine's events (platform.h, pt_event_...) for Windows, in place of those of src/platform.c. There a wait with a limit
 * ends at a whole millisecond of the system's clock, or one later: the G4's alarms came late, by up to two milliseconds, and Mac OS X
 * prepares its sound with less than that in hand. Here the limit is a timer of high resolution (Windows 10 1803; else an ordinary one),
 * and the thread waits for both. One thread waits for an event, any may signal it. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "../../../include/platform.h"
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif
_Static_assert(sizeof(pthread_cond_t) >= sizeof(HANDLE), "the event's place");
#define BELL(e) (*(HANDLE *)(void *)&(e)->cond)
static uint64_t now_ns(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart)
        QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (uint64_t)(t.QuadPart / f.QuadPart) * 1000000000 + (uint64_t)(t.QuadPart % f.QuadPart) * 1000000000 / (uint64_t)f.QuadPart;
}
/* Windows 11 gives a program whose window is hidden its slow clock back, whatever it has asked for: not to one that keeps a Mac's time. */
__attribute__((constructor)) static void keep_the_clock(void) {
    struct { ULONG version, control, state; } how = {1, 4, 0}; /* PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION: no */
    BOOL (WINAPI *set)(HANDLE, int, void *, DWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32"), "SetProcessInformation");
    if (set)
        set(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &how, sizeof how);
}
void pt_event_init(PtEvent *e) {
    memset(e, 0, sizeof *e);
    if (!(BELL(e) = CreateEventW(NULL, FALSE, FALSE, NULL)))
        abort();
}
void pt_event_destroy(PtEvent *e) { CloseHandle(BELL(e)); }
uint64_t pt_event_generation(PtEvent *e) { return atomic_load(&e->generation); }
void pt_event_signal(PtEvent *e) {
    atomic_fetch_add(&e->generation, 1);
    SetEvent(BELL(e));
}
void pt_event_poll(PtEvent *e, uint64_t max_ns) { e->poll_max = max_ns, e->poll_ns = 0; }
int pt_event_wait(PtEvent *e, uint64_t observed, uint64_t ns) {
    static _Thread_local HANDLE timer;
    uint64_t began = now_ns(), until = ns > UINT64_MAX - began ? UINT64_MAX : began + ns;
    int slept = 0;
    while (e->poll_ns && now_ns() - began < e->poll_ns) {
        if (atomic_load(&e->generation) != observed)
            return 1;
        YieldProcessor();
    }
    if (until != UINT64_MAX && !timer && !(timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) &&
        !(timer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS)))
        abort();
    HANDLE both[2] = {BELL(e), timer};
    while (atomic_load(&e->generation) == observed) {
        if (until != UINT64_MAX) {
            uint64_t now = now_ns();
            if (now >= until)
                break;
            LARGE_INTEGER left = {.QuadPart = -(LONGLONG)((until - now + 99) / 100)};
            SetWaitableTimer(timer, &left, 0, NULL, NULL, FALSE);
        }
        slept = 1;
        WaitForMultipleObjects(until == UINT64_MAX ? 1 : 2, both, FALSE, INFINITE);
    }
    int changed = atomic_load(&e->generation) != observed;
    if (e->poll_max && slept) { /* as in src/platform.c */
        if (changed && now_ns() - began <= e->poll_max)
            e->poll_ns = !e->poll_ns ? e->poll_max / 32 : e->poll_ns * 2 > e->poll_max ? e->poll_max : e->poll_ns * 2;
        else
            e->poll_ns = 0;
    }
    return changed;
}
