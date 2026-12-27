#include "psprecomp/runtime.hpp"
#include <3ds.h>
#include <cstdio>
using namespace psprecomp;
extern "C" { extern char *fake_heap_start; extern u32 __ctru_heap, __ctru_heap_size; void __real___system_allocateHeaps(void);
void __wrap___system_allocateHeaps(void) { __real___system_allocateHeaps(); fake_heap_start = (char *)0x0A000000u; } u32 __ctru_linear_heap_size = 4u * 1024u * 1024u; }
static u32 seed = 1; static u32 rnd() { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
int main() {
    gfxInitDefault(); FILE *f = fopen("sdmc:/arctic-speedtest-slow.txt", "w"); u32 bad = 0, runs = 0;
    setvbuf(f, 0, _IONBF, 0); fprintf(f, "start\n"); try {
    static GuestMemory m; fprintf(f, "made %p\n", m.raw_pointer(0x08000000u, 4u)); auto v = m.aot_fast_view();
    const u32 bases[] = {0x08800000, 0x48800000, 0x04000000, 0x44000000, 0x00010000};
    for (int k = 0; k < 20000; ++k) {
        const u32 b = bases[rnd() % 5] + (rnd() % 0x3000 & ~15u); u32 x = rnd(), y = rnd(); const float q[4] = {(float)x, (float)y, 1.5f, -2.0f};
        float keep = (float)(int)(x >> 8); // must survive the calls in a register
        ++runs; if (k % 250 == 0) fprintf(f, "%d ", k);
#define P(t) (void)0;
        P("direct") m.aot_store32(b + 8, x); P("m.load") m.load32(b + 8); P("s32") v.aot_store32(b, 8u, x); P("ok") bad += v.aot_load32(b, 8u) != x || m.load32(b + 8) != x;
        v.aot_store32(b + 32, (u32)-16, y); bad += v.aot_load32(b + 32, (u32)-16) != y || m.load32(b + 16) != y;
        v.aot_store32(b + 0x200, (u32)-0x1F4, y + 1); bad += m.load32(b + 12) != y + 1 || v.aot_load32(b + 0x200, (u32)-0x1F4) != y + 1;
        P("s16") v.aot_store16(b, 2u, (u16)x); bad += v.aot_load16(b, 2u) != (u16)x || m.load16(b + 2) != (u16)x;
        v.aot_store8(b, 5u, (u8)y); bad += v.aot_load8(b, 5u) != (u8)y || m.load8(b + 5) != (u8)y;
        P("q") float r[4]; v.aot_storeq(b + 0x20, q); P("stored") v.aot_loadq(b + 0x20, r); P("loaded")
        for (int i = 0; i < 4; ++i) bad += r[i] != q[i] || std::bit_cast<float>(m.load32(b + 0x20 + 4 * i)) != q[i];
        bad += keep != (float)(int)(x >> 8);
        if ((b >> 28) == 4 && (b & 0x08000000)) bad += v.aot_load32(b & 0x0FFFFFFF, 8u) != x;
    }
    fprintf(f, "RESULT slow paths: %lu rounds, %lu wrong; heap %08lX size %08lX, a pointer %p\nsegments\n", runs, bad, __ctru_heap, __ctru_heap_size, malloc(100)); fclose(f);
    } catch (const std::exception &e) { fprintf(f, "ERROR %s\n", e.what()); fclose(f); }
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    gfxExit(); return 0;
}
