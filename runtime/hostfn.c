// Adapted from TotK Recomp runtime/hostfn.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh).
// Adapted from LAS Recomp runtime/hle.h and runtime/dispatch.c @ da35b83 (MIT, Copyright (c) 2026 Peiikai).
// Host functions at synthetic guest addresses: the HOST_OVERRIDE / HOST_OBSERVER
// linker tables, the registry behind them, and the calls between host and guest (rt_call, rt_original).
//
// Every registered function dispatches through hostfn_entry, which counts the call (only while hostfn_count is on or
// under CRAFTED_TRACE=host), traces the first one (CRAFTED_TRACE=host) and tail-calls the real function. The registry is
// fixed by hostfn_seal, which builds the dispatch table; guest threads start after that, so lookups need no lock.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "nvn_api.h"

#define MAX_HOSTFN 4096   // dispatch.c holds HOST_CAP / 2 host functions
#define MAX_ADDED 64

#ifdef _WIN32
// PE/COFF: the linker sorts .ovr$a < .ovr$m (entries, host.h) < .ovr$z by the text after '$'.
__attribute__((section(".ovr$a"), used)) static const RtHostEntry ovr_start[1];
__attribute__((section(".ovr$z"), used)) static const RtHostEntry ovr_stop[1];
__attribute__((section(".obs$a"), used)) static const RtHostEntry obs_start[1];
__attribute__((section(".obs$z"), used)) static const RtHostEntry obs_stop[1];
#else
// ELF: the linker defines __start_<section> and __stop_<section> around a section named like a C identifier. Weak: a
// build without observers has no such section, and both bounds are then NULL.
extern const RtHostEntry __start_craftedrecomp_ovr[] __attribute__((weak)), __stop_craftedrecomp_ovr[] __attribute__((weak));
extern const RtHostEntry __start_craftedrecomp_obs[] __attribute__((weak)), __stop_craftedrecomp_obs[] __attribute__((weak));
#define ovr_start __start_craftedrecomp_ovr
#define ovr_stop __stop_craftedrecomp_ovr
#define obs_start __start_craftedrecomp_obs
#define obs_stop __stop_craftedrecomp_obs
#endif

typedef struct {
    const char *name;
    GuestFn fn;
    uint64_t original;   // observers: the guest definition rt_original calls
    uint64_t calls;      // with CRAFTED_TRACE=host only (hostfn_report)
    int blocking;        // runs with the virtual core given up (hostfn_blocking)
} Slot;
static Slot slots[MAX_HOSTFN];
static int nslots;
static RtHostEntry added[MAX_ADDED];
static int nadded;
static RtHostEntry added_obs[MAX_ADDED];
static int nadded_obs;
static int sealed;

// The call count (hostfn_calls): one counter per calling thread, each on its own cache line, written only by that
// thread. A locked add on a per-function counter beside the read-mostly slot fields made the game threads share and
// bounce those lines on every host call (1.4.3 town: about 1% of the game threads' time in hostfn_entry). Only the
// probes and CRAFTED_TRACE=host read it, so a game run does not count: hostfn_entry tests one rt_trace word for both.
#define MAX_COUNTERS 4096
typedef struct { _Alignas(64) uint64_t n; } Counter;
static Counter counters[MAX_COUNTERS];
static uint32_t ncounters;
static uint64_t shared_calls;   // the threads past MAX_COUNTERS, counted with an atomic add
static __thread uint64_t *thread_calls;

__attribute__((noinline)) static uint64_t *counter_new(void) {
    uint32_t i = __atomic_fetch_add(&ncounters, 1, __ATOMIC_RELAXED);
    return thread_calls = i < MAX_COUNTERS ? &counters[i].n : &shared_calls;
}

static GuestFn table_find(const RtHostEntry *start, const RtHostEntry *stop, const char *name) {
    __asm__("" : "+r"(start), "+r"(stop));   // separate objects: keep the compiler from reasoning about them
    for (const RtHostEntry *p = start; p < stop; p++)
        if (p->name && !strcmp(p->name, name)) return p->fn;
    return NULL;
}

GuestFn hostfn_override(const char *name) {
    for (int i = 0; i < nadded; i++)
        if (!strcmp(added[i].name, name)) return added[i].fn;
    return table_find(ovr_start, ovr_stop, name);
}

GuestFn hostfn_observer(const char *name) {
    for (int i = 0; i < nadded_obs; i++)
        if (!strcmp(added_obs[i].name, name)) return added_obs[i].fn;
    return table_find(obs_start, obs_stop, name);
}

// Linked HOST_OVERRIDE / HOST_OBSERVER entries (the loader reports how many it installed).
int hostfn_table_size(int observers) {
    const RtHostEntry *p = observers ? obs_start : ovr_start, *e = observers ? obs_stop : ovr_stop;
    __asm__("" : "+r"(p), "+r"(e));
    int n = 0;
    for (; p < e; p++) n += p->name != NULL;
    return n;
}

const char *hostfn_table_name(int observers, int i) {
    const RtHostEntry *p = observers ? obs_start : ovr_start, *e = observers ? obs_stop : ovr_stop;
    __asm__("" : "+r"(p), "+r"(e));
    for (; p < e; p++)
        if (p->name && i-- == 0) return p->name;
    return NULL;
}

void hostfn_add_override(const char *name, GuestFn fn) {
    if (ldr_count()) rt_fatal("hostfn_add_override(%s) after ldr_load", name);
    if (nadded == MAX_ADDED) rt_fatal("hostfn_add_override: more than %d", MAX_ADDED);
    added[nadded++] = (RtHostEntry){name, fn};
}

void hostfn_add_observer(const char *name, GuestFn fn) {
    if (ldr_count()) rt_fatal("hostfn_add_observer(%s) after ldr_load", name);
    if (nadded_obs == MAX_ADDED) rt_fatal("hostfn_add_observer: more than %d", MAX_ADDED);
    added_obs[nadded_obs++] = (RtHostEntry){name, fn};
}

static void hostfn_entry(Cpu *c);

static uint64_t slot_addr(int i) { return RT_HOSTFN_BASE + 16ull * (uint64_t)i; }

// nn::fs calls that wait for storage (the S_* overrides of fs_host.c, plus their variants such as
// MountSaveDataReadOnly and DeleteDirectoryRecursively): only these give the virtual core up. The mangled name after
// "_ZN2nn2fs" is "<length><function>E..."; a heavy name has to start the function name, so the light
// QueryMountRomCacheSize does not match MountRom. Metadata queries and no-op overrides stay on the calling core
// (GetFileSize, GetEntryType, GetDirectoryEntryCount, IsSaveDataExisting, SetPriorityOnCurrentThread,
// EnableGlobalFileDataCache, SetAllocator, InitializeForApplication, QueryMountRomCacheSize, EnsureSaveData,
// ExtendSaveData, QueryMountAddOnContentCacheSize, ...).
static int fs_blocking_name(const char *name) {
    static const char *const heavy[] = {
        "OpenFile", "ReadFile", "WriteFile", "CloseFile", "FlushFile", "CreateFile", "DeleteFile", "RenameFile",
        "SetFileSize", "OpenDirectory", "ReadDirectory", "CloseDirectory", "CreateDirectory", "DeleteDirectory",
        "MountSaveData", "MountTemporaryStorage", "MountCacheStorage", "MountRom", "Unmount", "Commit",
        "CommitSaveData", "CreateCacheStorage", "DeleteCacheStorage", "OpenCacheStorageList", "ReadCacheStorageList",
        "CloseCacheStorageList",
    };
    if (!name || strncmp(name, "_ZN2nn2fs", 9)) return 0;
    const char *p = name + 9;
    size_t n = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        n = n * 10 + (size_t)(*p - '0');
        p++;
        digits = 1;
    }
    size_t rest = strlen(p);
    if (!digits || !n || n >= rest || p[n] != 'E') return 0;
    for (size_t i = 0; i < sizeof heavy / sizeof *heavy; i++) {
        size_t k = strlen(heavy[i]);
        if (k <= n && !memcmp(p, heavy[i], k)) return 1;
    }
    return 0;
}

uint64_t hostfn_register(const char *name, GuestFn fn) {
    if (sealed) rt_fatal("hostfn_register(%s) after hostfn_seal", name);
    if (!name || !fn) rt_fatal("hostfn_register: empty entry");
    for (int i = 0; i < nslots; i++)
        if (slots[i].fn == fn && !strcmp(slots[i].name, name)) return slot_addr(i);
    if (nslots == MAX_HOSTFN) rt_fatal("hostfn_register: more than %d host functions", MAX_HOSTFN);
    uint64_t a = slot_addr(nslots);
    if (a >= RT_RET_HOST) rt_fatal("hostfn_register: host-function window full");
    slots[nslots] = (Slot){.name = name, .fn = fn, .blocking = fs_blocking_name(name)};
    rt_register_host(a, hostfn_entry);
    nslots++;
    return a;
}

// Loader: an observer slot and the guest definition it wraps.
uint64_t hostfn_register_observer(const char *name, GuestFn fn, uint64_t original) {
    uint64_t a = hostfn_register(name, fn);
    slots[(a - RT_HOSTFN_BASE) >> 4].original = original;
    return a;
}

const char *hostfn_name(uint64_t addr) {
    if (addr == RT_RET_HOST) return "<return to host>";
    uint64_t i = (addr - RT_HOSTFN_BASE) >> 4;
    if ((addr & 15) || i >= (uint64_t)nslots) return NULL;
    return slots[i].name;
}

__attribute__((noinline, noreturn, cold)) static void bad_entry(Cpu *c) {
    char lr[96];
    rt_fatal("host function call at %#llx: no host function registered there (lr %s)", (unsigned long long)c->pc,
             ldr_describe(c->x[30], lr, sizeof lr));
}

// kern_host_track: the call counted in the thread's host depth.
static void *host_depth_enter(Cpu *c) {
    if (!kern_host_track || !c->thread) return NULL;
    void *t = c->thread;
    int *d = kern_host_depth(t);
    __atomic_store_n(d, *d + 1, __ATOMIC_RELAXED);
    return t;
}

static void host_depth_leave(void *t) {
    if (!t) return;
    int *d = kern_host_depth(t);
    int n = *d - 1;
    __atomic_store_n(d, n, __ATOMIC_RELAXED);
    if (!n && kern_preempt_pending(t)) kern_host_left(t);
}

nvn_blocking_t nvn_blocking_begin(Cpu *c) {
    nvn_blocking_t b = {.away = kern_core_away(), .thread = c ? c->thread : NULL, .tracked = 0};
    if (kern_host_track && b.thread) {
        int *d = kern_host_depth(b.thread);
        __atomic_store_n(d, *d + 1, __ATOMIC_RELAXED);
        b.tracked = 1;
    }
    return b;
}

void nvn_blocking_end(nvn_blocking_t *b) {
    if (b->tracked) {
        int *d = kern_host_depth(b->thread);
        int n = *d - 1;
        __atomic_store_n(d, n, __ATOMIC_RELAXED);
        if (!n && kern_preempt_pending(b->thread)) kern_host_left(b->thread);
    }
    kern_core_back(&b->away);
}

// nn::fs heavy calls (fs_blocking_name): the call waits for the disk and the OS, and on the Switch it is an IPC
// request that blocks its thread, so the thread gives its virtual core up for it. Only the heavy file, directory,
// mount, commit and cache-storage calls do; metadata queries and no-op overrides return at once and keep the core.
// CRAFTED_CORE_DIAG found the game's loader threads (priority 58) holding a core through CloseFile and
// CreateCacheStorage while job workers and better threads waited 2-6 ms for it.
__attribute__((noinline)) static void hostfn_blocking(Cpu *c, GuestFn fn) {
    nvn_blocking_t b = nvn_blocking_begin(c);
    fn(c);
    nvn_blocking_end(&b);
}

void hostfn_count(int on) {
    if (on) __atomic_fetch_or(&rt_trace, RT_TRACE_HOSTCOUNT, __ATOMIC_RELAXED);
    else __atomic_fetch_and(&rt_trace, ~(unsigned)RT_TRACE_HOSTCOUNT, __ATOMIC_RELAXED);
}

// The counted path of hostfn_entry: the call count, and under CRAFTED_TRACE=host the first call of each function.
__attribute__((noinline, cold)) static void hostfn_watch(Cpu *c, Slot *s) {
    uint64_t *k = thread_calls;
    if (__builtin_expect(!k, 0)) k = counter_new();
    if (__builtin_expect(k == &shared_calls, 0)) __atomic_fetch_add(k, 1, __ATOMIC_RELAXED);
    else __atomic_store_n(k, *k + 1, __ATOMIC_RELAXED);
    if ((rt_trace & RT_TRACE_HOSTCALL) && !__atomic_fetch_add(&s->calls, 1, __ATOMIC_RELAXED)) {
        char lr[96];
        rt_log("host call %s from %s", s->name, ldr_describe(c->x[30] - 4, lr, sizeof lr));
    }
}

static void hostfn_entry(Cpu *c) {
    uint64_t i = (c->pc - RT_HOSTFN_BASE) >> 4;
    if (__builtin_expect((c->pc & 15) || i >= (uint64_t)nslots, 0)) bad_entry(c);
    Slot *s = &slots[i];
    if (__builtin_expect(rt_trace & (RT_TRACE_HOSTCALL | RT_TRACE_HOSTCOUNT), 0)) hostfn_watch(c, s);
    if (s->blocking) {
        hostfn_blocking(c, s->fn);
        return;
    }
    __attribute__((musttail)) return s->fn(c);
}

// A guest jump to the rt_call return sentinel: guest code used x30 as data, which a lifted RET never does.
static void return_sentinel(Cpu *c) {
    rt_fatal("guest code jumped to the host return address %#llx (x0 %#llx)", (unsigned long long)RT_RET_HOST,
             (unsigned long long)c->x[0]);
}

void hostfn_seal(void) {
    static RtModule mods[16];   // kept by the dispatcher
    if (sealed) return;
    rt_register_host(RT_RET_HOST, return_sentinel);
    sealed = 1;
    int n = rt_linked_modules(mods, 16);
    rt_dispatch_init(mods, n);
}

uint64_t hostfn_calls(void) {
    uint32_t m = __atomic_load_n(&ncounters, __ATOMIC_RELAXED);
    uint64_t n = __atomic_load_n(&shared_calls, __ATOMIC_RELAXED);
    for (uint32_t i = 0; i < m && i < MAX_COUNTERS; i++) n += __atomic_load_n(&counters[i].n, __ATOMIC_RELAXED);
    return n;
}

static int by_calls(const void *a, const void *b) {
    uint64_t x = (*(const Slot *const *)a)->calls, y = (*(const Slot *const *)b)->calls;
    return x < y ? 1 : x > y ? -1 : 0;
}

void hostfn_report(void) {
    static const Slot *order[MAX_HOSTFN];
    int n = 0;
    for (int i = 0; i < nslots; i++)
        if (__atomic_load_n(&slots[i].calls, __ATOMIC_RELAXED)) order[n++] = &slots[i];
    qsort(order, n, sizeof *order, by_calls);
    rt_log("host calls: %llu in %d of %d host functions", (unsigned long long)hostfn_calls(), n, nslots);
    for (int i = 0; i < n; i++) rt_log("  %10llu  %s", (unsigned long long)order[i]->calls, order[i]->name);
}

static uint64_t rt_call_v(Cpu *c, uint64_t fn, int track_host, int n, va_list ap) {
    if (n < 0 || n > 8) rt_fatal("rt_call: %d arguments", n);
    if (!sealed) hostfn_seal();
    for (int i = 0; i < n; i++) c->x[i] = va_arg(ap, uint64_t);
    uint64_t lr = c->x[30], pc = c->pc;
    c->x[30] = RT_RET_HOST;
    c->pc = fn;
    rt_fpcr_sync(c);   // guest code may start here on a host thread or fiber that has not run it
    void *ht = track_host ? host_depth_enter(c) : NULL;
    rt_dispatch(c);
    if (ht) host_depth_leave(ht);
    c->x[30] = lr;
    c->pc = pc;
    return c->x[0];
}

uint64_t rt_call(Cpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    uint64_t r = rt_call_v(c, fn, 1, n, ap);
    va_end(ap);
    return r;
}

uint64_t rt_call_top(Cpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    uint64_t r = rt_call_v(c, fn, 0, n, ap);
    va_end(ap);
    return r;
}

uint64_t rt_original(Cpu *c) {
    uint64_t i = (c->pc - RT_HOSTFN_BASE) >> 4;
    if ((c->pc & 15) || i >= (uint64_t)nslots || !slots[i].original)
        rt_fatal("rt_original at %#llx: not inside an observer with a guest definition", (unsigned long long)c->pc);
    uint64_t lr = c->x[30], pc = c->pc;
    c->x[30] = RT_RET_HOST;
    c->pc = slots[i].original;
    rt_dispatch(c);   // observers hold no host lock across the wrapped call (obs_main wraps nnMain for the process lifetime)
    c->x[30] = lr;
    c->pc = pc;
    return c->x[0];
}
