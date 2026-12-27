// Replays recorded race frames of guest code on the New 3DS and times them.
// Host (system) calls are not executed: their recorded effect is applied with
// the clock stopped, so the figures are the cost of the game's own code only.
#include "psprecomp/runtime.hpp"
#include <3ds.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <exception>
#include <vector>
#include <malloc.h>
#include "../all/bench.hpp"
#ifndef COMBINED
extern "C" { u32 __stacksize__ = 1024u * 1024u; u32 __ctru_linear_heap_size = 4u * 1024u * 1024u; }
#ifdef PSPRECOMP_GUEST_RAM_FIXED
// The application heap starts at 0x08000000, where the PSP has its RAM. Keep the
// first 32 MB for the game and give the C library what follows.
extern "C" {
    extern char *fake_heap_start, *fake_heap_end; extern u32 __ctru_heap, __ctru_heap_size;
    void __real___system_allocateHeaps(void);
    void __wrap___system_allocateHeaps(void) {
        __real___system_allocateHeaps();
        if (__ctru_heap != 0x08000000u || __ctru_heap_size < 0x02200000u) svcBreak(USERBREAK_PANIC);
        fake_heap_start = (char *)0x0A000000u;
    }
}
#endif
namespace psprecomp { void register_generated_functions(Runtime &); }
#endif // COMBINED
using namespace psprecomp;
#ifndef VARIANT
#define VARIANT "?"
#endif
struct Ctx { u32 gpr[32], hi, lo, pc; float fpr[32]; u32 fcr31; float vfpu[128]; u32 vctrl[16]; };
struct Event { u32 pc; u32 pre[34]; s32 uid; Ctx post; u32 runs, bytes; };
static std::vector<u8> g_events;
static std::vector<const u8 *> g_index;
static std::vector<u32> g_seg;
static std::size_t g_at;
static u64 g_t0, g_host;
static u32 g_bad, g_order; static char g_first[96];
static std::vector<u64> g_frame; static u64 g_acc;
#ifdef PASSES
#define PASSES_DEFAULT PASSES
#else
#define PASSES_DEFAULT 3
#endif
static u32 g_hash; // every register at every call, then all memory
static void mix(const void *d, u32 n) { const u32 *w = (const u32 *)d; u32 h = g_hash; for (n /= 4; n; --n) h = (h ^ *w++) * 0x01000193u + (h >> 15); g_hash = h; }
static int g_pass, g_passes = PASSES_DEFAULT; static void (*g_sync)(); // called between frames
#ifndef COMBINED
static FILE *g_log;
#endif
#ifdef SITES // see ram.py
unsigned char g_site[SITES];
#endif
#ifdef PROF
u32 g_prof[0x180000];
#endif
#ifdef SAMPLE
volatile u32 g_block; static u32 g_samples[60000]; static volatile u32 g_ns; static volatile bool g_sampling;
static void sampler(void *) { while (g_ns < 60000) { svcSleepThread(20000); if (g_sampling) g_samples[g_ns++] = g_block; } }
#endif
#ifndef PASSES
#define PASSES 3
#endif
#ifndef COMBINED
static void say(const char *f, ...) {
    char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    printf("%s", b); if (g_log) { fputs(b, g_log); fflush(g_log); }
}
static void note(const char *, ...) {}
#endif
static Perf g_perf;
static void load(AllegrexContext &c, const Ctx &s) {
    memcpy(c.gpr.data(), s.gpr, 128); c.hi = s.hi; c.lo = s.lo; c.pc = s.pc;
    memcpy(c.fpr.data(), s.fpr, 128); c.fcr31 = s.fcr31;
    memcpy(c.vfpu.data(), s.vfpu, 512); memcpy(c.vfpu_ctrl.data(), s.vctrl, 64);
}
static void replay(Runtime &rt, AllegrexContext &c) {
    const u64 t = svcGetSystemTick(); const u64 d = t - g_t0;
    g_perf.stop();
#ifdef SAMPLE
    g_sampling = false;
#endif
    g_acc += d; g_seg.push_back((u32)d);
    const u8 *p = g_index[g_at]; const Event &e = *(const Event *)p;
    if (c.pc != (e.pc & ~1u)) {
        ++g_order; snprintf(g_first, sizeof g_first, "call %u: pc %08lX, expected %08lX", (unsigned)g_at, (unsigned long)c.pc, (unsigned long)(e.pc & ~1u));
        rt.stop("out of step"); return;
    }
#ifdef GEDUMP // guest RAM at every sceGeDrawSync, where the frame's display list is complete
    { static u32 list, frame; const u32 pc = c.pc; if (pc == 0x08A5AEFCu) list = c.gpr[4];
      if (pc == 0x08A5AF04u) { char n[64]; snprintf(n, sizeof n, "sdmc:/arctic-ge-%02lu.bin", (unsigned long)frame++); if (FILE *f = fopen(n, "wb")) { fwrite(&list, 4, 1, f); fwrite(rt.memory().raw_pointer(0x08000000u, 0x2000000u), 1, 0x2000000u, f); fclose(f); } } }
#endif
#ifdef WATCHLO
    { static FILE *w; if (!w) w = fopen("sdmc:/arctic-watch-" VARIANT ".bin", "wb"); u32 n[2] = {(u32)g_at, c.pc}; fwrite(n, 4, 2, w); fwrite(c.gpr.data(), 4, 32, w);
      fwrite(rt.memory().raw_pointer(WATCHLO, WATCHN), 1, WATCHN, w); if (g_at + 1 == g_index.size()) fclose(w); }
#endif
    mix(c.gpr.data(), 128); mix(&c.hi, 8); mix(c.fpr.data(), 128); { const u32 f = c.fcr31 & ~(1u << 23); mix(&f, 4); } /* the compare flag never outlives its block, see tidy.py */ mix(c.vfpu.data(), 512); mix(c.vfpu_ctrl.data(), 64);
#ifdef DUMP
    { static FILE *d = fopen("sdmc:/arctic-dump-" VARIANT ".bin", "wb"); fwrite(&e.pc, 4, 1, d); fwrite(c.gpr.data(), 4, 32, d); fwrite(&c.hi, 4, 2, d); fwrite(c.fpr.data(), 4, 32, d); fwrite(&c.fcr31, 4, 1, d); fwrite(c.vfpu.data(), 4, 128, d); fwrite(c.vfpu_ctrl.data(), 4, 16, d);
      const u32 save = g_hash; g_hash = 1; if (g_at % 150 == 149) mix(rt.memory().raw_pointer(0x08000000u, 0x2000000u), 0x2000000u); fwrite(&g_hash, 4, 1, d); g_hash = save; if (g_at + 1 == g_index.size()) fclose(d); }
#endif
    for (int i = 1; i < 34; ++i) {
        const u32 v = i < 32 ? c.gpr[i] : i == 32 ? c.hi : c.lo;
        if (v != e.pre[i]) { if (g_log && g_pass == 1) fprintf(g_log, "diff %u pc %08lX r%d %08lX %08lX\n", (unsigned)g_at, (unsigned long)c.pc, i, (unsigned long)v, (unsigned long)e.pre[i]); if (!g_bad++) snprintf(g_first, sizeof g_first, "call %u r%d %08lX/%08lX", (unsigned)g_at, i, (unsigned long)v, (unsigned long)e.pre[i]); }
    }
    p += sizeof(Event);
    for (u32 r = 0; r < e.runs; ++r) {
        const u32 a = *(const u32 *)p, n = *(const u32 *)(p + 4);
        rt.memory().copy_in(a, std::span<const std::uint8_t>(p + 8, n));
        p += 8 + n;
    }
    load(c, e.post); set_runtime_thread_identity(e.uid, "t");
    if (e.pc & 1u) { g_frame.push_back(g_acc); g_acc = 0; if (g_sync) g_sync(); }
    if (++g_at == g_index.size()) rt.stop("done");
#ifdef SAMPLE
    g_sampling = true;
#endif
    g_perf.start();
    g_t0 = svcGetSystemTick(); g_host += g_t0 - t;
}
static bool load_state(Runtime &rt, Ctx &c, s32 &uid) {
    FILE *f = fopen("romfs:/state.bin", "rb"); if (!f) return false;
    u32 m, n, h[2]; fread(&m, 4, 1, f); fread(&uid, 4, 1, f); fread(&c, sizeof c, 1, f); fread(&n, 4, 1, f);
    std::vector<u8> b(65536); bool ok = m == 0x50524C31u;
    for (u32 r = 0; r < n && ok; ++r) {
        fread(h, 4, 2, f);
        for (u32 o = 0; o < h[1]; ) { u32 k = h[1] - o < b.size() ? h[1] - o : b.size(); ok &= fread(b.data(), 1, k, f) == k; rt.memory().copy_in(h[0] + o, std::span<const std::uint8_t>(b.data(), k)); o += k; }
    }
    fclose(f); return ok;
}
static double ms(u64 t) { return t * 1000.0 / SYSCLOCK_ARM11; }
static u64 spin() {
    const u64 t = svcGetSystemTick();
    asm volatile("mov r0,#0x1000000\n1: subs r0,r0,#1\nbne 1b" ::: "r0", "cc");
    return svcGetSystemTick() - t;
}
static void (*g_register)(Runtime &) = register_generated_functions; static const char *g_name = VARIANT;
static void body() {
    bool n3 = false; APT_CheckNew3DS(&n3);
    // Same loop at 268 MHz and with 804 MHz + L2 cache on: proves the setting took.
#ifdef NOSPIN
    osSetSpeedupEnable(true);
#else
    osSetSpeedupEnable(false); const u64 slow = spin(); osSetSpeedupEnable(true); const u64 quick = spin();
    say("New 3DS: %s   804 MHz + L2: %s (%.1fx)\n", n3 ? "yes" : "NO", slow > quick * 2 ? "ON" : "NOT ACTIVE", (double)slow / quick);
    if (g_log) fprintf(g_log, "spin %.2f %.2f %.2f ms\n", ms(slow), ms(quick), ms(spin()));
#endif
    say("app memory %lu KB, used %lu KB\n", (unsigned long)(osGetMemRegionSize(MEMREGION_APPLICATION) >> 10), (unsigned long)(osGetMemRegionUsed(MEMREGION_APPLICATION) >> 10));
    if (!n3) { say("This test needs a New 3DS.\n"); return; }
    if (g_index.empty()) { FILE *f = fopen("romfs:/events.bin", "rb"); if (!f) { say("no recording\n"); return; }
      fseek(f, 0, SEEK_END); g_events.resize(ftell(f)); rewind(f); fread(g_events.data(), 1, g_events.size(), f); fclose(f);
      const u8 *p = g_events.data() + 4; for (u32 n = *(u32 *)g_events.data(); n; --n) { g_index.push_back(p); p += sizeof(Event) + ((const Event *)p)->bytes; } }
    if (fake_heap_end - fake_heap_start < 20 * 1024 * 1024) { say("\nERROR: the console gave this test only\n%lu MB of memory; it asked for 124 MB.\nPlease send a photo of this screen.\n", (unsigned long)(osGetMemRegionSize(MEMREGION_APPLICATION) >> 20)); return; }
    say("loading game code...\n");
    static Runtime *rt; // kept: building it a second time needs memory that the graphics have by then
    if (!rt) { rt = new Runtime(); g_register(*rt);
    for (auto *p : g_index) rt->register_function(((const Event *)p)->pc & ~1u, &replay, "host_call"); }
    set_runtime_starvation_hook(nullptr, 0);
    { const auto m = mallinfo(); say("heap: uses %lu KB, now %lu KB, room %lu KB\n", (unsigned long)(m.arena >> 10), (unsigned long)(m.uordblks >> 10), (unsigned long)((fake_heap_end - fake_heap_start) >> 10)); }
    g_seg.reserve(g_index.size() * 3 + 8); g_frame.reserve(64);
    double best = 1e9;
    for (int pass = 1; pass <= g_passes; ++pass) {
        static Ctx c; s32 uid; if (!load_state(*rt, c, uid)) { say("cannot read the recording\n"); return; }
        g_pass = pass; g_at = 0; g_acc = g_host = 0; g_bad = g_order = 0; g_hash = 0x811C9DC5u; g_first[0] = 0; g_frame.clear(); g_seg.clear();
        load(rt->cpu(), c); set_runtime_thread_identity(uid, "t");
#ifdef SAMPLE
        threadCreate(sampler, nullptr, 4096, 0x20, -2, true); g_sampling = true;
#endif
#ifdef COMBINED
        const int pair = pass == 3 && !g_sync ? kStalls : -1; // passes 1 and 2 only time
#else
        const int pair = pass - 3;
#endif
        if (g_sync) g_sync();
        if (pair >= 0) { const Result rc = g_perf.open(pair); if (R_FAILED(rc)) { say("no counters: %08lX\n", (unsigned long)rc); note("no counters: %08lX\n", (unsigned long)rc); break; } g_perf.start(); }
        g_t0 = svcGetSystemTick(); rt->run(c.pc, 4000000000ull);
#ifdef SAMPLE
        g_sampling = false; if (FILE *f = fopen("sdmc:/arctic-samp.bin", "wb")) { fwrite(g_samples, 4, g_ns, f); fclose(f); } g_ns = 60000;
#endif
        if (pair >= 0) {
            g_perf.close(); const double k = 1000.0 * g_frame.size();
            say("code %s %.1fk %s %.1fk  (%.1f ms)\n", kPairs[pair].na, g_perf.sum[0] / k, kPairs[pair].nb, g_perf.sum[1] / k, [] { u64 t = 0; for (u64 v : g_frame) t += v; return ms(t) / g_frame.size(); }());
            note("  %s %.0f %s %.0f\n", kPairs[pair].na, g_perf.sum[0] / k, kPairs[pair].nb, g_perf.sum[1] / k);
            if (g_at != g_index.size()) { say("STOPPED: %.150s\n", rt->stop_reason().c_str()); return; }
            continue;
        }
        mix(rt->memory().raw_pointer(0x08000000u, 0x2000000u), 0x2000000u);
#ifdef RAMDUMP
        if (FILE *r = fopen("sdmc:/arctic-ram-" VARIANT ".bin", "wb")) { fwrite(rt->memory().raw_pointer(0x08000000u, 0x2000000u), 1, 0x2000000u, r); fclose(r); }
#endif
        if (g_log) fprintf(g_log, "hash %08lX\n", (unsigned long)g_hash);
        u64 sum = 0; for (u64 v : g_frame) sum += v;
        say("\nrun %d: calls %u/%u, differences %lu\n", pass, (unsigned)g_at, (unsigned)g_index.size(), (unsigned long)g_bad);
        if (g_first[0]) say(" first: %s\n", g_first);
        if (g_at != g_index.size()) { say("STOPPED: %.150s\n", rt->stop_reason().c_str()); return; }
        for (std::size_t i = 0; i < g_frame.size(); ++i) say("%6.1f%s", ms(g_frame[i]), i % 5 == 4 ? "\n" : "");
        const double avg = ms(sum) / g_frame.size(); if (avg < best) best = avg;
        if (pass == 2) note("%s %.1f ms %u/%lu %08lX\n", g_name, best, (unsigned)g_at, (unsigned long)g_bad, (unsigned long)g_hash);
        say("average %.1f ms per frame\n", avg);
    }
    say("\nRESULT %s: %.1f ms per frame = %.1f fps\n(game code only; 30 fps needs under 33 ms\nin total, with graphics and sound)\n", g_name, best, 1000.0 / best);
#ifdef PROF
    if (FILE *f = fopen("sdmc:/arctic-prof.bin", "wb")) { fwrite(g_prof, 4, 0x180000, f); fclose(f); }
#endif
#ifdef SITES
    if (FILE *f = fopen("sdmc:/arctic-sites.bin", "wb")) { fwrite(g_site, 1, SITES, f); fclose(f); }
#endif
#ifndef COMBINED
    if (g_log) { fputs("segments:", g_log); for (std::size_t i = 0; i < g_seg.size(); ++i) fprintf(g_log, " %lu", (unsigned long)g_seg[i]); fputs("\n", g_log); }
#endif
}
#ifndef COMBINED
int main() {
    gfxInitDefault(); consoleInit(GFX_TOP, nullptr); romfsInit();
    g_log = fopen("sdmc:/arctic-speedtest-" VARIANT ".txt", "w");
    say("Arctic Edge speed test (%s)\n", VARIANT);
    try { body(); } catch (const std::exception &e) { say("ERROR: %.200s\n", e.what()); }
    if (g_log) fclose(g_log);
    printf("\nPress START to exit.\n");
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gfxFlushBuffers(); gfxSwapBuffers(); gspWaitForVBlank(); }
    romfsExit(); gfxExit(); return 0;
}
#endif
