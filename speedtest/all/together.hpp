// Game code, graphics and sound at the same time, as in the finished game: the game code on core 0; the
// graphics of the frame before on core 2; on top of those, the sound (music and 16 voices) every 5.8 ms.
#pragma once
#include "p3p3ds/atrac3plus.hpp"
#include "p3p3ds/hle/sascore.hpp"
#include <atomic>
namespace together {
using namespace p3p3ds;
static std::atomic<bool> g_quit;
static u64 g_sound_busy, g_sound_worst, g_sound_from; static u32 g_blocks, g_late, g_bad; static bool g_heard;
static LightEvent g_ready, g_go, g_drawn;
static std::vector<u64> g_draw_time; static u64 g_draw_last;
constexpr u32 kGrain = 256, kBuffer = 4 * kGrain, kBuffers = 6, kVoices = 16, kFrameBytes = 744;
// The sample and its place are the ones the game keyed on during the recording.
constexpr u32 kSample = 0x085FAF20u, kSampleBytes = 0xAC80u, kOut = 0x08AB0F00u;
static void sound(void *) {
    auto &memory = draw::g_rt->memory();
    std::vector<u8> music; if (FILE *f = fopen("romfs:/music.bin", "rb")) { fseek(f, 0, SEEK_END); music.resize(ftell(f)); rewind(f); fread(music.data(), 1, music.size(), f); fclose(f); }
    auto decoder = atrac3plus::Decoder::create(2, kFrameBytes);
    static hle::SasState sas; static hle::SasCore core; core.grain = kGrain; core.max_voices = 32;
    static s16 pcm[atrac3plus::kFrameSamples * 2]; static ndspWaveBuf waves[kBuffers];
    s16 *lin = (s16 *)linearAlloc(kBuffers * kBuffer * 4);
    g_heard = R_SUCCEEDED(ndspInit());
    if (g_heard) {
        ndspSetOutputMode(NDSP_OUTPUT_STEREO); ndspChnReset(0); ndspChnSetInterp(0, NDSP_INTERP_LINEAR); ndspChnSetRate(0, 44100.0f); ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
        float mix[12] = {0.7f, 0.7f}; ndspChnSetMix(0, mix);
    }
    std::memset(waves, 0, sizeof waves);
    u32 frame = 0, grain = 0; g_sound_from = svcGetSystemTick(); u64 next = g_sound_from;
    for (u32 b = 0; !g_quit; b = (b + 1) % kBuffers) {
        auto &w = waves[b];
        // Without the console's sound firmware (sdmc:/3ds/dspfirm.cdc) the clock sets the pace.
        if (g_heard) { while (!g_quit && w.status != NDSP_WBUF_FREE && w.status != NDSP_WBUF_DONE) svcSleepThread(1000000);
            if (g_blocks > kBuffers) { u32 waiting = 0; for (auto &o : waves) waiting += o.status == NDSP_WBUF_QUEUED || o.status == NDSP_WBUF_PLAYING; g_late += waiting == 0; } }
        else { const u64 now = svcGetSystemTick(); if (now < next) svcSleepThread((next - now) * 1000000000ull / SYSCLOCK_ARM11); else if (now > next + SYSCLOCK_ARM11 / 1000 * 100) { ++g_late; next = now; } next += (u64)SYSCLOCK_ARM11 * kBuffer / 44100; }
        for (u32 k = 0; k < 4 && !g_quit; ++k, ++grain) {
            const u64 t = svcGetSystemTick();
            if (grain % 8 == 0) { if ((frame + 1) * kFrameBytes > music.size()) frame = 0; g_bad += decoder->decode({music.data() + frame++ * kFrameBytes, kFrameBytes}, pcm) < 0;
#ifdef QUICK // to compare with FFmpeg
                if (static FILE *o = fopen("sdmc:/arctic-music.pcm", "wb"); frame <= 100 && o) { fwrite(pcm, 1, sizeof pcm, o); if (frame == 100) { fclose(o); o = nullptr; } }
#endif
            }
            for (u32 v = 0; v < kVoices; ++v) if (auto &s = core.voices[v]; !s.on) { // key on again when it has ended
                s = hle::SasVoice{}; s.type = hle::SasVoice::Type::Vag; s.address = kSample; s.size = kSampleBytes; s.on = true; s.ended = false;
                s.pitch = 0x600 + (s32)((v * 0x1D1 + grain) & 0xBFF); s.left = v & 1 ? 0x90 : 0x40; s.right = v & 1 ? 0x40 : 0x90;
                s.envelope.state = hle::SasEnvelope::State::Sustain; s.envelope.height = hle::sas::kEnvelopeMax;
            }
            memcpy(memory.raw_pointer(kOut, kGrain * 4), pcm + (grain % 8) * kGrain * 2, kGrain * 4);
            sas.mix(core, memory, kOut, true, 0xCCC, 0xCCC);
            if (lin) memcpy(lin + (b * kBuffer + k * kGrain) * 2, memory.raw_pointer(kOut, kGrain * 4), kGrain * 4);
            const u64 e = svcGetSystemTick() - t; g_sound_busy += e; g_sound_worst = std::max(g_sound_worst, e);
        }
        ++g_blocks;
        if (g_heard) { DSP_FlushDataCache(lin + b * kBuffer * 2, kBuffer * 4); std::memset(&w, 0, sizeof w); w.data_vaddr = lin + b * kBuffer * 2; w.nsamples = kBuffer; ndspChnWaveBufAdd(0, &w); }
    }
    if (g_heard) { ndspChnWaveBufClear(0); ndspExit(); }
}
// The mixer's short path for constant levels against its general one (a "direct" envelope of the same height).
static bool mixes_right() {
    static hle::SasState sas; static hle::SasCore a, b; auto &m = draw::g_rt->memory(); a.grain = b.grain = kGrain; a.max_voices = b.max_voices = kVoices;
    for (u32 v = 0; v < kVoices; ++v) for (auto *c : {&a, &b}) {
        auto &s = c->voices[v]; s.type = hle::SasVoice::Type::Vag; s.address = kSample; s.size = kSampleBytes; s.on = true; s.ended = false;
        s.pitch = v == 0 ? 0 : 0x200 + (s32)(v * 0x2F3); s.left = 0x90 + v * 40; s.right = 0x300 - v * 33;
        s.envelope.state = hle::SasEnvelope::State::Sustain; s.envelope.height = hle::sas::kEnvelopeMax - v * 12345678;
        if (c == &b) { s.envelope.sustain_type = hle::sas::Direct; s.envelope.sustain_rate = (s32)s.envelope.height; }
    }
    static u8 first[kGrain * 4]; u8 *out = m.raw_pointer(kOut, kGrain * 4); bool heard = false;
    for (u32 g = 0; g < 700; ++g) { // until every voice but the still one has ended
        sas.mix(a, m, kOut, false, 0, 0); memcpy(first, out, sizeof first); sas.mix(b, m, kOut, false, 0, 0);
        if (memcmp(first, out, sizeof first)) return false;
        for (u8 x : first) heard |= x != 0;
    }
    return heard && !a.voices[15].on && !b.voices[15].on;
}
static int g_rounds;
static void graphics(void *) {
    auto &memory = draw::g_rt->memory(); auto *ge = draw::g_ge; auto *gpu = draw::g_gpu;
    for (int round = 0; round < g_rounds; ++round) {
        FILE *b = fopen("romfs:/base.bin", "rb"), *d = fopen("romfs:/delta.bin", "rb");
        fread(memory.raw_pointer(0x08000000u, 0x2000000u), 1, 0x2000000u, b); fclose(b);
        u32 frames; fread(&frames, 4, 1, d);
        for (u32 f = 0; f < frames; ++f) {
            u32 h[2]; fread(h, 4, 2, d);
            for (u32 p = 0; p < h[1]; ++p) { u32 at; fread(&at, 4, 1, d); fread(memory.raw_pointer(at, 4096), 1, 4096, d); }
            LightEvent_Signal(&g_ready); LightEvent_Wait(&g_go); if (g_quit) { fclose(d); return; }
            const u64 t = svcGetSystemTick();
            ge->enqueue_list(*draw::g_rt, h[0] & 0x0FFFFFFFu, 0u, -1, 0u);
            hle::DisplayFramebufInfo fb{}; fb.topaddr = 0x04000000u | (ge->registers().reg[0x9C] & 0x1FFFF0u); fb.bufferwidth = 512; fb.pixelformat = 3; fb.active = true;
            gpu->present(memory, fb);
            g_draw_last = svcGetSystemTick() - t; LightEvent_Signal(&g_drawn);
        }
        fclose(d);
    }
}
static u64 g_sum[3], g_worst; static u32 g_count, g_over;
static void sync() { // before the first frame and after each one
    static bool drawing;
    if (code::g_frame.empty()) drawing = false;
    if (drawing) {
        LightEvent_Wait(&g_drawn);
        const u64 game = code::g_frame.back(), whole = std::max(game, g_draw_last);
        if (code::g_pass > 1) { g_sum[0] += game; g_sum[1] += g_draw_last; g_sum[2] += whole; g_worst = std::max(g_worst, whole); ++g_count; g_over += whole > SYSCLOCK_ARM11 / 30; }
    }
    if (code::g_frame.size() == 10) { drawing = false; return; }
    LightEvent_Wait(&g_ready); drawing = true; LightEvent_Signal(&g_go);
}
static void run(int rounds) {
    say("\nEverything together: game code on core 0,\ngraphics on core 2, sound above both\n");
    const bool right = mixes_right(); say("mixer check %s\n", right ? "ok" : "WRONG"); if (!right) note("MIXER WRONG\n");
    g_rounds = rounds; for (auto *e : {&g_ready, &g_go, &g_drawn}) LightEvent_Init(e, RESET_ONESHOT);
    draw::g_gpu->set_draw_timing(false); draw::g_gpu->set_guard(nullptr);
    // Core 2 needs the CIA's permission; the other choice is the core that calls.
    Thread s = threadCreate(sound, nullptr, 64 * 1024, 0x28, 2, false), g = threadCreate(graphics, nullptr, 1024 * 1024, 0x30, 2, false);
    if (!s || !g) { say("ERROR no thread on core 2\n"); note("TOGETHER no core 2\n"); return; }
    code::g_sync = sync; code::g_passes = rounds; code::body(); code::g_sync = nullptr;
    const double passed = draw::ms(svcGetSystemTick() - g_sound_from); g_quit = true; LightEvent_Signal(&g_go);
    threadJoin(g, 5000000000ull); threadJoin(s, 2000000000ull);
    if (!g_count) { note("TOGETHER no frames\n"); return; }
    using draw::ms;
    note("TOGETHER %.1f ms worst %.1f  over 33ms: %lu/%lu\n game %.1f gfx %.1f sound %.1f/33ms (%.1f)\n late %lu bad %lu %s\n", ms(g_sum[2]) / g_count, ms(g_worst), (unsigned long)g_over, (unsigned long)g_count,
        ms(g_sum[0]) / g_count, ms(g_sum[1]) / g_count, ms(g_sound_busy) * 33.33 / passed, ms(g_sound_worst), (unsigned long)g_late, (unsigned long)g_bad, g_heard ? "played" : "no dspfirm");
}
} // namespace together
