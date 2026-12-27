// Both speed tests in one program, then the counters and memory speeds of the console.
#include "gpu_renderer.hpp"
#include "p3p3ds/hle/ge.hpp"
#include "psprecomp/runtime.hpp"
#include <3ds.h>
#include <citro3d.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <exception>
#include <malloc.h>
#include <string>
#include <vector>
#include "bench.hpp"
#define COMBINED 1
extern "C" {
extern char *fake_heap_start, *fake_heap_end; extern u32 __ctru_heap, __ctru_heap_size;
u32 __stacksize__ = 1024u * 1024u; u32 __ctru_linear_heap_size = 22u * 1024u * 1024u;
void __real___system_allocateHeaps(void);
void __wrap___system_allocateHeaps(void) {
    // The console sometimes gives 64 MB. Then ask for little, so that main can start and say so.
    if (osGetMemRegionSize(MEMREGION_APPLICATION) < (120u << 20)) __ctru_linear_heap_size = 8u << 20;
    __real___system_allocateHeaps();
    if (__ctru_heap != 0x08000000u || __ctru_heap_size < 0x02200000u) return; // too little memory: main says so
    fake_heap_start = (char *)0x0A000000u;
}
}
#ifdef QUICK // no counters
#define LOOPS 2
#define TOGETHER 2
#else
#define LOOPS (3 + kPairCount)
#endif
#define PASSES 3
#ifndef TOGETHER
#define TOGETHER 5
#endif
#define NOSPIN 1
static FILE *g_log; static std::string g_note;
static void say(const char *f, ...) {
    char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    fputs(b, stdout); if (g_log) { fputs(b, g_log); fflush(g_log); }
}
static void note(const char *f, ...) { char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_note += b; }
// The same game code built in different ways (vary.sh renames the symbols of each build).
namespace psprecomp { class Runtime; void register_v8(Runtime &); inline void register_generated_functions(Runtime &r) { register_v8(r); } }
namespace code {
#include "../st/main.cpp"
}
namespace draw {
#include "../gfx/main.cpp"
}
#include "together.hpp"
#include "fault.hpp"
static bool copies_right() {
    static u8 a[256], b[256];
    for (u32 n = 0; n < 100; ++n) for (u32 x = 0; x < 4; ++x) for (u32 y = 0; y < 4; ++y) {
        for (u32 i = 0; i < 256; ++i) { a[i] = (u8)(i * 7 + n); b[i] = 0xEE; }
        void *(*volatile copy)(void *, const void *, size_t) = memcpy;
        if (copy(b + 32 + x, a + 16 + y, n) != b + 32 + x) return false;
        for (u32 i = 0; i < 256; ++i) if (b[i] != (i >= 32 + x && i < 32 + x + n ? a[i - 32 - x + 16 + y] : 0xEE)) return false;
    }
    return true;
}
int main() {
    osSetSpeedupEnable(true); gfxInitDefault(); romfsInit(); consoleInit(GFX_BOTTOM, nullptr);
    g_log = fopen("sdmc:/arctic-test.txt", "w");
    say("Arctic Edge test 5 - about 3 minutes\n");
    const u32 total = osGetMemRegionSize(MEMREGION_APPLICATION) >> 20;
    if (total < 120) say("\nERROR: only %lu MB of memory.\nTurn the console fully off and on, then\nstart this first.\n", (unsigned long)total);
    else {
        note("copy check %s\n", copies_right() ? "ok" : "WRONG");
        static const struct { const char *name; void (*add)(psprecomp::Runtime &); } builds[] = {
            {"no checks", psprecomp::register_v8}};
        for (const auto &b : builds) {
            say("\nGame code, build %s\n", b.name); code::g_register = b.add; code::g_name = b.name;
            try { code::body(); } catch (const std::exception &e) { say("ERROR %s\n", e.what()); note("CODE ERROR %.60s\n", e.what()); }
        }
        try { draw::run(); } catch (const std::exception &e) { say("ERROR %s\n", e.what()); note("GFX ERROR %.60s\n", e.what()); }
        try { if (draw::g_gpu) together::run(TOGETHER); } catch (const std::exception &e) { say("ERROR %s\n", e.what()); note("TOGETHER ERROR %.60s\n", e.what()); }
        consoleClear(); say("Arctic Edge test 5 (thousands per frame)\n"); g_note += "\n"; fputs(g_note.c_str(), stdout); if (g_log) { fputs(g_note.c_str(), g_log); fputs("measured\n", g_log); fflush(g_log); } gfxFlushBuffers();
#ifndef QUICK
        say("PHOTO NOW, please. Then press A for a\nshort last test (it may crash; that is fine)\n"); gfxFlushBuffers();
        while (aptMainLoop()) { gspWaitForVBlank(); hidScanInput(); if (hidKeysDown() & (KEY_A | KEY_START)) break; }
#endif
        fault_probe();
        say("SEND BOTH PHOTOS. START exits.\n");
        if (g_log) fputs("segments\n", g_log);
    }
    if (g_log) fclose(g_log);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    romfsExit(); gfxExit(); return 0;
}
