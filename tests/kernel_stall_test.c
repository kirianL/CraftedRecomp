// Deterministic P0 unit test for the kernel stall watchdog (runtime/kernel.c).
//
// Run with tests/kernel_stall_test.py, which compiles tests/kernel_stall_guest.c first, links it ahead of the runtime
// objects, and runs this executable twice with different CRAFTED_CORE_STALL_MS so the per-process cached value takes
// effect (core_stall_ns() reads it once):
//   - default run (CRAFTED_CORE_STALL_MS=16): Cases 1, 2, 3 and 5.
//   - "case4" run (CRAFTED_CORE_STALL_MS=0):  Case 4, which disables the core_take fallback and proves the deadlock.
//
// This file also supplies the minimal clean stubs for the runtime symbols that the copied runtime units reference but
// that live in runtime files this test does not link (logging, guest memory, the loader, IPC close, fs flush, rt_svc).
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "cpu.h"
#include "dispatch.h"
#include "host.h"
#include "kernel.h"
#include "platform/platform.h"

// ---- shared state with the guest functions (kernel_stall_guest.c)
int spin_flag;
int owner_ready, owner_done, waiter_done;
int owner_core_seen, owner_after_core, waiter_core;
uint64_t g_obs_addr;

// Guest addresses, exported by the guest object's module table (kernel_stall_guest.c).
extern const uint64_t ksg_addrs[];
#define GA_TOP     (ksg_addrs[1])
#define GA_WRAPPED (ksg_addrs[3])
#define GA_OWNER   (ksg_addrs[4])
#define GA_WAITER  (ksg_addrs[5])

// hostfn_register_observer lives in hostfn.c but is not in host.h (loader.c declares it); declare it here.
uint64_t hostfn_register_observer(const char *name, GuestFn fn, uint64_t original);

// ---- helpers
static void fail(const char *msg) {
    fprintf(stderr, "FAIL: %s\n", msg);
    fflush(stderr);
    _Exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail(msg); } while (0)

static void check_or_fail(int ok, const char *msg) {
    if (!ok) fail(msg);
}

static uint64_t now_ms(void) { return kern_now_ns() / 1000000u; }

// Wait up to timeout_ms for *flag to reach value; 1 on success.
static int wait_flag(int *flag, int value, uint64_t timeout_ms) {
    uint64_t t0 = now_ms();
    while (__atomic_load_n(flag, __ATOMIC_ACQUIRE) != value) {
        if (now_ms() - t0 > timeout_ms) return 0;
        plat_sleep_ms(1);
    }
    return 1;
}

// Wait up to timeout_ms for the guest thread h to exit (thread_main -> ExitThread -> thread_finish); 1 on success.
static int wait_thread(uint32_t h, uint64_t timeout_ms) {
    uint64_t t0 = now_ms();
    while (kern_thread_state(h) != KERN_THREAD_EXITED) {
        if (now_ms() - t0 > timeout_ms) return 0;
        plat_sleep_ms(1);
    }
    return 1;
}

static void reset_state(void) {
    __atomic_store_n(&spin_flag, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&owner_ready, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&owner_done, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&waiter_done, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&owner_core_seen, -1, __ATOMIC_RELEASE);
    __atomic_store_n(&owner_after_core, -1, __ATOMIC_RELEASE);
    __atomic_store_n(&waiter_core, -1, __ATOMIC_RELEASE);
}

// Create a guest thread with entry as its guest function address, then start it. Returns the handle.
static uint32_t make_thread(Cpu *c, uint64_t entry, int prio, int core, uint8_t *stack, size_t stack_size) {
    c->x[1] = entry;
    c->x[2] = 0;
    c->x[3] = (uint64_t)(uintptr_t)(stack + stack_size);
    c->x[4] = (uint64_t)prio;
    c->x[5] = (uint64_t)core;
    kern_svc(c, 0x08);
    uint32_t h = (uint32_t)c->x[1];
    c->x[0] = (uint64_t)h;
    kern_svc(c, 0x09);
    return h;
}

// ---- runtime stubs (symbols defined in runtime files this test does not link)
unsigned rt_trace;

void rt_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("[host] ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

void rt_vlogf(const char *fmt, va_list ap) { vfprintf(stderr, fmt, ap); }

void rt_logf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

void rt_log_raw(const char *p, size_t n) { fwrite(p, 1, n, stderr); }

const char *rt_log_path(void) { return NULL; }

uint64_t rt_ticks(void) { return 0; }

void rt_fpcr_rmode(uint64_t fpcr, uint64_t lr) { (void)fpcr; (void)lr; }

// The SVC entry of lifted code. The guest functions call kern_svc directly; this definition exists because kernel.c's
// ap_init takes rt_svc's address for its host-code range check.
void rt_svc(Cpu *c, uint32_t imm, uint64_t pc) {
    (void)pc;
    kern_checkpoint();
    kern_svc(c, imm);
}

void *mem_kernel_alloc(uint64_t size, uint64_t align) {
    void *p = plat_aligned_alloc((size_t)size, (size_t)align);
    if (p) memset(p, 0, (size_t)size);
    return p;
}

void mem_kernel_free(void *p, uint64_t size) {
    (void)size;
    plat_aligned_free(p);
}

const RtGuestLayout *mem_layout(void) {
    static RtGuestLayout L = { .stack = { .base = 0x6000000000ull, .size = 0x1000000ull } };
    static int reserved;
    if (!reserved) {
        reserved = 1;
        plat_mem_reserve(L.stack.base, L.stack.size, 0);   // mirror memory.c: reserve, then kern_main_thread commits
    }
    return &L;
}

const char *ldr_describe(uint64_t a, char *buf, int n) {
    snprintf(buf, (size_t)n, "%#llx", (unsigned long long)a);
    return buf;
}

int ldr_count(void) { return 0; }

uint64_t ldr_symbol(const char *name) {
    (void)name;
    return 0;
}

void ipc_handle_closed(int kind, void *obj) {
    (void)kind;
    (void)obj;
}

void fs_save_flush_ms(int ms) { (void)ms; }

// ---- the host observer that wraps a guest function (Case 1)
static void observer_fn(Cpu *c) {
    uint64_t r = rt_original(c);
    (void)r;
    check_or_fail(__atomic_load_n(kern_host_depth(c->thread), __ATOMIC_RELAXED) == 0,
                  "case1 observer after rt_original: depth 0");
}

// ---- the five cases
static void case1(Cpu *c) {
    static uint8_t stack[1u << 20];
    CHECK(kern_host_track == 1, "case1: kern_host_track == 1");
    // Register the observer before any rt_call seals the dispatch table.
    g_obs_addr = hostfn_register_observer("test_observer", observer_fn, GA_WRAPPED);
    CHECK(g_obs_addr != 0, "case1: observer registered");
    uint32_t h = make_thread(c, GA_TOP, 44, 1, stack, sizeof stack);   // core 1 is free (the driver holds core 0)
    CHECK(wait_thread(h, 1000), "case1: guest thread did not finish");
    puts("PASS case 1: host_depth accounting");
    fflush(stdout);
}

// Common body of Cases 2 and 3: the Level 2 freeze and its recovery via the stall watchdog.
static void spin_case(Cpu *c, int owner_prio, int waiter_prio, const char *name) {
    static uint8_t ostk[1u << 20], wstk[1u << 20];
    reset_state();
    make_thread(c, GA_OWNER, owner_prio, 1, ostk, sizeof ostk);
    CHECK(wait_flag(&owner_ready, 1, 2000), "owner not ready");
    CHECK(__atomic_load_n(&owner_core_seen, __ATOMIC_ACQUIRE) == 1, "owner did not land on core 1");
    kern_core_away();   // free the driver's own virtual core: cores 0 and 2 are genuinely free
    make_thread(c, GA_WAITER, waiter_prio, 1, wstk, sizeof wstk);
    CHECK(wait_flag(&waiter_done, 1, 1000), "waiter did not finish");
    CHECK(wait_flag(&owner_done, 1, 1000), "owner did not finish");
    CHECK(__atomic_load_n(&waiter_core, __ATOMIC_ACQUIRE) == 1, "waiter did not run on core 1");
    CHECK(__atomic_load_n(&owner_after_core, __ATOMIC_ACQUIRE) != 1, "owner stayed on core 1");
    printf("PASS case %s\n", name);
    fflush(stdout);
}

static void case2(Cpu *c) { spin_case(c, 46, 44, "2: Level 2 freeze recovers"); }

static void case3(Cpu *c) { spin_case(c, 44, 44, "3: equal-priority free-core migration"); }

static void case4(Cpu *c) {
    static uint8_t ostk[1u << 20], wstk[1u << 20];
    reset_state();
    make_thread(c, GA_OWNER, 46, 1, ostk, sizeof ostk);
    CHECK(wait_flag(&owner_ready, 1, 2000), "case4: owner not ready");
    CHECK(__atomic_load_n(&owner_core_seen, __ATOMIC_ACQUIRE) == 1, "case4: owner did not land on core 1");
    kern_core_away();
    make_thread(c, GA_WAITER, 44, 1, wstk, sizeof wstk);
    plat_sleep_ms(50);
    CHECK(__atomic_load_n(&waiter_done, __ATOMIC_ACQUIRE) == 0,
          "case4: waiter ran with CRAFTED_CORE_STALL_MS=0 (core_take fallback not disabled)");
    int nudged = kern_stall_nudge();
    CHECK(nudged == 1, "case4: kern_stall_nudge did not recover the stall");
    CHECK(wait_flag(&waiter_done, 1, 1000), "case4: waiter did not finish after nudge");
    CHECK(wait_flag(&owner_done, 1, 1000), "case4: owner did not finish after nudge");
    CHECK(__atomic_load_n(&waiter_core, __ATOMIC_ACQUIRE) == 1, "case4: waiter did not run on core 1");
    puts("PASS case 4: direct kern_stall_nudge recovery");
    fflush(stdout);
}

static void case5(Cpu *c) {
    static uint8_t ostk[1u << 20], wstk[1u << 20];
    reset_state();
    make_thread(c, GA_OWNER, 46, 1, ostk, sizeof ostk);
    CHECK(wait_flag(&owner_ready, 1, 2000), "case5: owner not ready");
    CHECK(__atomic_load_n(&owner_core_seen, __ATOMIC_ACQUIRE) == 1, "case5: owner did not land on core 1");
    kern_core_away();
    kern_focus_pause(1);
    make_thread(c, GA_WAITER, 44, 1, wstk, sizeof wstk);
    plat_sleep_ms(60);
    CHECK(__atomic_load_n(&waiter_done, __ATOMIC_ACQUIRE) == 0, "case5: waiter ran while focus was paused");
    kern_focus_pause(0);
    CHECK(wait_flag(&waiter_done, 1, 1000), "case5: waiter did not finish after focus resume");
    CHECK(wait_flag(&owner_done, 1, 1000), "case5: owner did not finish after focus resume");
    CHECK(__atomic_load_n(&waiter_core, __ATOMIC_ACQUIRE) == 1, "case5: waiter did not run on core 1");
    puts("PASS case 5: focus_paused guard");
    fflush(stdout);
}

// ---- watchdog: abort after 5 seconds if a case deadlocks
static volatile int test_done;

static void watchdog_fn(void *arg) {
    (void)arg;
    for (int i = 0; i < 500; i++) {
        plat_sleep_ms(10);
        if (__atomic_load_n(&test_done, __ATOMIC_ACQUIRE)) return;
    }
    fputs("FAIL: watchdog timeout: a test case deadlocked\n", stderr);
    fflush(stderr);
    _Exit(70);
}

int main(int argc, char **argv) {
    int case4_only = argc > 1 && strcmp(argv[1], "case4") == 0;
    if (!plat_thread_spawn(watchdog_fn, NULL, "watchdog", PLAT_STACK_DEFAULT)) {
        fputs("FAIL: cannot start the watchdog thread\n", stderr);
        return 1;
    }
    Cpu *c;
    kern_main_thread(&c);
    if (case4_only)
        case4(c);
    else {
        case1(c);
        case2(c);
        case3(c);
        case5(c);
    }
    __atomic_store_n(&test_done, 1, __ATOMIC_RELEASE);
    puts(case4_only ? "kernel_stall_test: case 4 passed" : "kernel_stall_test: cases 1, 2, 3, 5 passed");
    fflush(stdout);
    return 0;
}
