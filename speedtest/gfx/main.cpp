// Draws 10 captured race frames with the PICA200 renderer of P3P3DS and times them.
#include "gpu_renderer.hpp"
#include "p3p3ds/hle/ge.hpp"
#include "psprecomp/runtime.hpp"
#include <3ds.h>
#include <citro3d.h>
#include <cstdarg>
#include <cstdio>
#include <vector>
#include "../all/bench.hpp"
#ifndef COMBINED
extern "C" {
extern char *fake_heap_start; extern u32 __ctru_heap, __ctru_heap_size;
void __real___system_allocateHeaps(void);
void __wrap___system_allocateHeaps(void) { __real___system_allocateHeaps(); if (__ctru_heap != 0x08000000u || __ctru_heap_size < 0x02200000u) svcBreak(USERBREAK_PANIC); fake_heap_start = (char *)0x0A000000u; }
u32 __ctru_linear_heap_size = 24u * 1024u * 1024u;
u32 __stacksize__ = 512u * 1024u;
}
#endif // COMBINED
#ifdef COMBINED
#define SEG ""
#else
#define SEG "segments\n"
#endif
#ifndef LOOPS
#define LOOPS 3
#endif
#ifndef COMBINED
static FILE *g_log;
static void say(const char *f, ...) { va_list a; va_start(a, f); char b[256]; vsnprintf(b, sizeof b, f, a); va_end(a); fputs(b, stdout); if (g_log) { fputs(b, g_log); fflush(g_log); } }
static void note(const char *, ...) {}
#endif
static double ms(u64 t) { return t * 1000.0 / SYSCLOCK_ARM11; }
// The GPU stopped: nothing that touches it can work any more, so report and stay here.
[[noreturn]] static void hung(const char *draw) {
    say("\nGPU STOPPED at:\n%s\n\nSend this. Hold POWER to turn off.\n", draw);
    if (g_log) fclose(g_log);
    gfxFlushBuffers();
    for (;;) svcSleepThread(100000000);
}
static u64 spin() {
    const u64 t = svcGetSystemTick();
    asm volatile("mov r0,#0x1000000\n1: subs r0,r0,#1\nbne 1b" ::: "r0", "cc");
    return svcGetSystemTick() - t;
}
static psprecomp::Runtime *g_rt; static p3p3ds::hle::GeManager *g_ge; static p3p3ds::n3ds::GpuRenderer *g_gpu;
static void run() {
#ifdef FINAL // the same loop at 268 and 804 MHz proves the setting took; takes over a minute in Azahar
    bool n3 = false; APT_CheckNew3DS(&n3);
    osSetSpeedupEnable(false); const u64 slow = spin(); osSetSpeedupEnable(true); const u64 quick = spin();
    say("New 3DS: %s   804 MHz + L2: %s (%.1fx, %.0f ms)\n", n3 ? "yes" : "NO", slow > quick * 2 ? "ON" : "NOT ACTIVE", (double)slow / quick, ms(quick));
#endif
    say("heap %lu KB, linear %lu KB, app region %lu KB\n", (unsigned long)__ctru_heap_size / 1024, (unsigned long)__ctru_linear_heap_size / 1024, (unsigned long)osGetMemRegionSize(MEMREGION_APPLICATION) / 1024);
    using namespace p3p3ds;
#ifdef COMBINED
    psprecomp::guest_ram_elsewhere = true; // the game code owns the fixed address
#endif
    auto *rt = new psprecomp::Runtime(); psprecomp::guest_ram_elsewhere = false; auto *ge = new hle::GeManager(); ge->census = false;
    auto own = std::make_unique<n3ds::GpuRenderer>(); auto *gpu = own.get();
    g_rt = rt; g_ge = ge; g_gpu = gpu;
    
#ifdef TIMING
    gpu->set_draw_timing(true);
#endif
    gpu->set_vertex_options(false, true); gpu->set_direct(true); gpu->set_native(true); gpu->set_viewport_clip(1);
    ge->set_renderer(std::move(own));
    say("linear free %lu KB, vram free %lu KB\n", (unsigned long)linearSpaceFree() / 1024, (unsigned long)vramSpaceFree() / 1024);
    u64 total = 0, wait = 0; double gpu_ms = 0; int timed = 0; Perf perf; bool counters = true; n3ds::GpuStats step0{};
    for (int loop = 0; loop < LOOPS; ++loop) {
#ifdef COMBINED // 0 checks draw by draw, 1 is timed, 2 times the steps, then the counters
        const int pair = loop - 3;
        gpu->set_draw_timing(loop == 2);
        if (loop == 2) step0 = gpu->gpu_stats();
        if (loop == 3) {
            const auto &s = gpu->gpu_stats(); const auto d = [&](auto m) { return ms(s.*m - step0.*m) / 10; };
            using G = n3ds::GpuStats;
            note("prep %.1f vert %.1f fill %.1f unif %.1f sub %.1f\n", d(&G::prep_ticks), d(&G::vertex_ticks), d(&G::fill_ticks), d(&G::uniform_ticks), d(&G::submit_ticks));
        }
        if (pair >= 0) { if (!counters) break; counters = R_SUCCEEDED(perf.open(pair)); if (!counters) break; }
#endif
        FILE *b = fopen("romfs:/base.bin", "rb"), *d = fopen("romfs:/delta.bin", "rb"); if (!b || !d) { say("cannot read the capture\n"); return; }
        fread(rt->memory().raw_pointer(0x08000000u, 0x2000000u), 1, 0x2000000u, b);
        if (loop == 0) { std::vector<u8> v(2u << 20); fread(v.data(), 1, v.size(), b); rt->memory().copy_in(0x04000000u, v); }
        fclose(b); u32 frames; fread(&frames, 4, 1, d);
        for (u32 f = 0; f < frames; ++f) {
            u32 h[2]; fread(h, 4, 2, d);
            for (u32 p = 0; p < h[1]; ++p) { u32 at; fread(&at, 4, 1, d); fread(rt->memory().raw_pointer(at, 4096), 1, 4096, d); }
            // First picture: every draw on its own, so a GPU stop names the draw.
            gpu->set_guard(loop == 0 && f == 0 ? hung : nullptr);
            if (loop == 0 && f == 0) say("step 1: one draw at a time...\n");
            const auto s0 = gpu->gpu_stats(); const u64 t0 = svcGetSystemTick();
            perf.start();
            ge->enqueue_list(*rt, h[0] & 0x0FFFFFFFu, 0u, -1, 0u);
            perf.stop();
            const u64 t1 = svcGetSystemTick();
            hle::DisplayFramebufInfo fb{}; fb.topaddr = 0x04000000u | (ge->registers().reg[0x9C] & 0x1FFFF0u); fb.bufferwidth = 512; fb.pixelformat = 3; fb.active = true;
            gpu->present(rt->memory(), fb);
            const u64 t2 = svcGetSystemTick(); const auto &s = gpu->gpu_stats();
            { char t[48]; snprintf(t, sizeof t, "whole frame %d.%lu", loop, (unsigned long)f); if (!gpu->finished(2000000000)) hung(t); }
            if (loop == 0 && f == 0) say("step 1 passed\n");
            if (rt->stopped()) { say("STOPPED: %s\n", rt->stop_reason().c_str()); return; }
            say("%d.%lu list %.1f present %.1f ms (wait %.1f hash %.1f upload %.1f)\n", loop, (unsigned long)f, ms(t1 - t0), ms(t2 - t1), ms(s.wait_ticks - s0.wait_ticks), ms(s.hash_ticks - s0.hash_ticks), ms(s.upload_ticks - s0.upload_ticks));
#ifdef TIMING
            say("   prep %.1f vertex %.1f (fill %.1f) uniform %.1f submit %.1f  cmd words %llu uniforms %llu runs %llu model verts %llu\n", ms(s.prep_ticks - s0.prep_ticks), ms(s.vertex_ticks - s0.vertex_ticks), ms(s.fill_ticks - s0.fill_ticks), ms(s.uniform_ticks - s0.uniform_ticks), ms(s.submit_ticks - s0.submit_ticks), s.cmd_words - s0.cmd_words, s.uniform_sets - s0.uniform_sets, s.model_runs - s0.model_runs, s.model_vertices - s0.model_vertices);
#endif
            if (g_log) fprintf(g_log, "   draws %llu raw %llu batches %llu tri %llu skipped %llu uploads %llu targets %lu tex %lu flushes %llu verts %llu fb %08lX\n", s.draws - s0.draws, s.raw_draws - s0.raw_draws, s.model_batches - s0.model_batches, s.triangles - s0.triangles, s.skipped_prims - s0.skipped_prims,
                s.texture_uploads - s0.texture_uploads, (unsigned long)s.targets, (unsigned long)s.textures, s.frame_flushes - s0.frame_flushes, s.pica_vertices - s0.pica_vertices, (unsigned long)fb.topaddr);
#ifdef COMBINED
            if (loop == 1) {
#else
            if (loop > 0) {
#endif
                total += t2 - t0; gpu_ms += C3D_GetDrawingTime(); wait += s.wait_ticks - s0.wait_ticks; ++timed; }
            if (loop == (LOOPS > 3 ? 1 : LOOPS - 1) && (f == 0 || f == 9)) { std::vector<u8> rgb; if (gpu->read_top_screen(rgb)) { char n[64]; snprintf(n, sizeof n, "sdmc:/arctic-top-%lu.rgb", (unsigned long)f); if (FILE *o = fopen(n, "wb")) { fwrite(rgb.data(), 1, rgb.size(), o); fclose(o); } } }
        }
        fclose(d);
#ifdef COMBINED
        if (pair >= 0) {
            perf.close();
            say("gfx %s %.1fk %s %.1fk\n", kPairs[pair].na, perf.sum[0] / 10000.0, kPairs[pair].nb, perf.sum[1] / 10000.0);
            note("%s %.1f %s %.1f%s", kPairs[pair].na, perf.sum[0] / 10000.0, kPairs[pair].nb, perf.sum[1] / 10000.0, pair % 2 ? "\n" : "  ");
        }
#endif
    }
    if (timed) note("GFX cpu %.1f gpu %.1f wait %.1f ms\n", ms(total) / timed, gpu_ms / timed, ms(wait) / timed);
    if (timed) say("RESULT CPU %.1f ms (waiting for GPU %.1f), GPU %.1f ms per frame, %d frames\n" SEG, ms(total) / timed, ms(wait) / timed, gpu_ms / timed, timed);
}
#ifndef COMBINED
int main() {
    osSetSpeedupEnable(true); gfxInitDefault(); romfsInit(); consoleInit(GFX_BOTTOM, nullptr);
    g_log = fopen("sdmc:/arctic-speedtest-" VARIANT ".txt", "w");
    try { run(); } catch (const std::exception &e) { say("ERROR %s\n", e.what()); }
    if (g_log) fclose(g_log);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    return 0;
}
#endif
