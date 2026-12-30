// Guest ("lifted-like") functions for the kernel stall unit test (tests/kernel_stall_test.py).
//
// This file is compiled into its own object file and linked FIRST, before runtime/kernel.c and the other runtime
// objects, so the guest functions occupy one contiguous host code range [guest_first .. guest_sentinel] that lies
// strictly below the runtime's own host functions (kern_ap_stub, kern_checkpoint, rt_svc, rt_dispatch, rt_call).
// kernel.c's ap_init computes that range from rt_linked_modules and uses it to interrupt owners that spin inside it.
//
// The functions are ordinary C functions invoked only through rt_call / rt_call_top / rt_dispatch, which resolve
// their fake guest addresses (the ksg_addrs table) to these host pointers. They never run as plain C calls.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "cpu.h"
#include "dispatch.h"
#include "host.h"
#include "kernel.h"
#include "platform/platform.h"

// Shared test state, defined in tests/kernel_stall_test.c.
extern int spin_flag;
extern int owner_ready, owner_done, waiter_done;
extern int owner_core_seen, owner_after_core, waiter_core;
extern uint64_t g_obs_addr;

// Fake guest addresses (below 2^39), 4-byte aligned and strictly ascending. The module table below maps each to its
// host function; rt_dispatch resolves the guest address to the host pointer.
#define G_BASE 0x7000000000ull
#define GA_FIRST    (G_BASE + 0x0000)
#define GA_TOP      (G_BASE + 0x0010)
#define GA_NESTED   (G_BASE + 0x0020)
#define GA_WRAPPED  (G_BASE + 0x0030)
#define GA_OWNER    (G_BASE + 0x0040)
#define GA_WAITER   (G_BASE + 0x0050)
#define GA_SENTINEL (G_BASE + 0x0060)

// A failed guest assertion ends the whole test process with a clear line and a non-zero exit code.
static void guest_fail(const char *msg) {
    fprintf(stderr, "FAIL: %s\n", msg);
    fflush(stderr);
    _Exit(1);
}

static void guest_check(int ok, const char *msg) {
    if (!ok) guest_fail(msg);
}

static int host_depth_of(Cpu *c) {
    return __atomic_load_n(kern_host_depth(c->thread), __ATOMIC_RELAXED);
}

// Marker: the first guest function, at the lowest host address (the range low bound).
void guest_first(Cpu *c) { (void)c; }

// Case 1: host_depth accounting, run as a top-level guest thread (thread_main -> rt_call_top).
void guest_top(Cpu *c) {
    guest_check(host_depth_of(c) == 0, "case1 top entry: depth 0");

    // Nested host -> guest call: rt_call raises the depth to 1 for the guest call, then restores it to 0.
    uint64_t r = rt_call(c, GA_NESTED, 0);
    guest_check(host_depth_of(c) == 0, "case1 after nested: depth 0");
    guest_check(r == 0x55, "case1 nested return value");

    // Host observer: dispatch to the observer's synthetic address. The observer runs host code and, inside it,
    // rt_original(c) enters the wrapped guest function with no depth raise.
    c->pc = __atomic_load_n(&g_obs_addr, __ATOMIC_RELAXED);
    rt_dispatch(c);
    guest_check(host_depth_of(c) == 0, "case1 after observer: depth 0");

    // setjmp arm / land: arm a site at depth 0, bump the depth to 1, dispatch to the armed return address (no
    // function starts there), and verify the landing restores depth 0.
    RtSetjmp sj;
    uint64_t ret = G_BASE + 0x1000;
    if (!plat_jmp_save((PlatJmp *)(void *)sj.jmp)) {
        rt_sj_arm(c, &sj, ret);
        __atomic_store_n(kern_host_depth(c->thread), 1, __ATOMIC_RELAXED);
        c->pc = ret;
        rt_dispatch(c);   // rt_sj_land matches ret and c->sp, then plat_jmp_go back to the save above
        guest_check(0, "case1 setjmp: did not land");
    }
    guest_check(host_depth_of(c) == 0, "case1 setjmp: depth restored");

    kern_svc(c, 0x0A);   // ExitThread
}

// Case 1 nested function, entered through rt_call (host depth is 1 while it runs).
void guest_nested(Cpu *c) {
    guest_check(host_depth_of(c) == 1, "case1 nested: depth 1");
    c->x[0] = 0x55;
}

// Case 1 wrapped guest function, entered through rt_original (host depth stays 0).
void guest_wrapped(Cpu *c) {
    guest_check(host_depth_of(c) == 0, "case1 wrapped: depth 0");
    c->x[0] = 0;
}

// Owner thread: verify it landed on the requested core, widen its core mask to 0x7 while holding that core, then spin
// with zero SVCs and zero rt_dispatch so it never reaches a preemption checkpoint.
void guest_owner(Cpu *c) {
    kern_svc(c, 0x10);   // GetCurrentProcessorNumber
    __atomic_store_n(&owner_core_seen, (int)c->x[0], __ATOMIC_RELAXED);

    c->x[0] = KERN_H_CURRENT_THREAD;
    c->x[1] = 0;         // ideal core
    c->x[2] = 0x7;       // mask
    kern_svc(c, 0x0F);   // SetThreadCoreMask

    __atomic_store_n(&owner_ready, 1, __ATOMIC_RELEASE);
    while (__atomic_load_n(&spin_flag, __ATOMIC_ACQUIRE) != 0) rt_poll_barrier();

    kern_svc(c, 0x10);   // GetCurrentProcessorNumber: the core it now holds
    __atomic_store_n(&owner_after_core, (int)c->x[0], __ATOMIC_RELAXED);
    guest_check(host_depth_of(c) == 0, "owner exit: depth 0");
    __atomic_store_n(&owner_done, 1, __ATOMIC_RELEASE);
    kern_svc(c, 0x0A);   // ExitThread
}

// Waiter thread: runs only once it holds its requested core, then releases the owner's spin.
void guest_waiter(Cpu *c) {
    kern_svc(c, 0x10);   // GetCurrentProcessorNumber
    __atomic_store_n(&waiter_core, (int)c->x[0], __ATOMIC_RELAXED);
    guest_check(host_depth_of(c) == 0, "waiter entry: depth 0");
    __atomic_store_n(&spin_flag, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&waiter_done, 1, __ATOMIC_RELEASE);
    kern_svc(c, 0x0A);   // ExitThread
}

// Marker: the sentinel guest function, at the highest host address (the range high bound).
void guest_sentinel(Cpu *c) { (void)c; }

// The guest module table: fake guest addresses in one module, their host functions in source order, so the host code
// range [guest_first .. guest_sentinel] contains every guest function in between (the owner and waiter spin bodies).
const uint64_t ksg_addrs[] = { GA_FIRST, GA_TOP, GA_NESTED, GA_WRAPPED, GA_OWNER, GA_WAITER, GA_SENTINEL };
const GuestFn ksg_fns[] = { guest_first, guest_top, guest_nested, guest_wrapped, guest_owner, guest_waiter,
                            guest_sentinel };
const uint64_t ksg_count = sizeof ksg_addrs / sizeof ksg_addrs[0];

int rt_linked_modules(RtModule *out, int max) {
    if (max >= 1)
        out[0] = (RtModule){ "test_guest", G_BASE, 0x1000, ksg_addrs, ksg_fns, ksg_count };
    return 1;
}
