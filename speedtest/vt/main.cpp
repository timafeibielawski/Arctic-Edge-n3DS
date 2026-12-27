#include "psprecomp/runtime.hpp"
#include <3ds.h>
#include <cstdio>
#include <cstring>
using namespace psprecomp;
struct Case { void (*fast)(AllegrexContext &); void (*slow)(AllegrexContext &); const char *name; };
static void f2i_old(AllegrexContext &ctx, u32 d, u32 s, u32 n, u32 scale, u32 mode) {
    float v[4]{}; std::int32_t o[4]{}; ctx.read_vfpu_vector(v, s, n); ctx.apply_vfpu_source_prefix(v, n, 0u);
    const float k = std::ldexp(1.0f, (int)scale);
    for (u32 i = 0; i < n; ++i) {
        if (std::isnan(v[i])) { o[i] = 0x7FFFFFFF; continue; }
        const double x = (double)(v[i] * k);
        if (x > 2147483647.0) o[i] = 0x7FFFFFFF; else if (x <= -2147483648.0) o[i] = (std::int32_t)0x80000000;
        else o[i] = (std::int32_t)(mode == 16 ? AllegrexContext::round_ties_to_even(x) : mode == 17 ? std::trunc(x) : mode == 18 ? std::ceil(x) : std::floor(x));
    }
    for (u32 i = 0; i < n; ++i) ctx.vfpu[AllegrexContext::vfpu_vector_lane_index(d, n, i)] = std::bit_cast<float>(o[i]);
    ctx.eat_vfpu_prefixes();
}
static void tfm_old(AllegrexContext &ctx, u32 d, u32 s, u32 t, u32 side, u32 in) {
    float m[16]{}, raw[4]{}, v[4]{}, r[4]{}; ctx.read_vfpu_matrix(m, s, side); ctx.read_vfpu_vector(raw, t, side);
    for (u32 i = 0; i < 4; ++i) v[i] = i < in ? raw[i] : 0.0f;
    if (side - 1 >= in) v[side - 1] = 1.0f;
    for (u32 row = 0; row + 1 < side; ++row) { float sum = 0; for (u32 c = 0; c < side; ++c) sum += m[row * 4 + c] * v[c]; r[row] = sum; }
    for (u32 c = 0; c < 4; ++c) r[side - 1] += m[(side - 1) * 4 + c] * v[c];
    ctx.write_vfpu_vector_with_destination_prefix(r, d, side);
}
#include "cases.inc"
static u32 seed = 1; static u32 rnd() { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
static u32 value() {
    static const u32 special[] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC12345, 0x7F812345, 1, 0x80000001, 0x3F000000, 0xBF000000, 0x40200000, 0x4F000000, 0xCF000000, 0x4EFFFFFF, 0x3EFFFFFF, 0x7F7FFFFF};
    const u32 k = rnd() % 8;
    if (k == 0) return special[rnd() % (sizeof special / 4)];
    if (k == 1) return rnd();
    if (k == 2) return std::bit_cast<u32>((float)((s32)(rnd() % 41) - 20) * 0.5f);
    return std::bit_cast<u32>((float)((s32)rnd() >> 8) / 65536.0f);
}
int main() {
    gfxInitDefault(); consoleInit(GFX_TOP, nullptr); osSetSpeedupEnable(true);
    FILE *f = fopen("sdmc:/arctic-speedtest-vt.txt", "w"); u32 bad = 0, runs = 0;
    for (const Case &c : cases) {
        u32 b = 0;
        for (int k = 0; k < 400; ++k) {
            static AllegrexContext x, y; for (float &v : x.vfpu) { const u32 w = value(); memcpy(&v, &w, 4); }
            x.vfpu_ctrl[3] = rnd() & 63; y = x; c.fast(x); c.slow(y); ++runs;
            if (memcmp(&x, &y, sizeof x) && !b++) for (int i = 0; i < 128; ++i) { u32 p, q; memcpy(&p, &x.vfpu[i], 4); memcpy(&q, &y.vfpu[i], 4); if (p != q) { fprintf(f, "lane %d: fast %08lX general %08lX\n", i, p, q); break; } }
        }
        if (b) { ++bad; fprintf(f, "DIFFERENT %lu/400 %s\n", b, c.name); }
    }
    fprintf(f, "RESULT cases %u, runs %lu, cases that differ %lu\nsegments\n", (unsigned)(sizeof cases / sizeof *cases), runs, bad); fclose(f);
    printf("done %lu\n", bad);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    gfxExit(); return 0;
}
