#pragma once
// Local tooling: records N frames of guest execution (state + the effect of
// every host call) so another build can replay identical guest work.
#include "psprecomp/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <iostream>
namespace psprecomp {
struct ReplayRecorder {
    static constexpr std::uint32_t kFrameBufStub = 0x08A5AF2Cu; // sceDisplaySetFrameBuf
    FILE *out{};
    std::uint32_t frames_wanted{}, frames{}, events{};
    std::uint64_t start_after{}, flips{};
    bool active{}, done{};
    struct Region { std::uint32_t base, size; std::vector<std::uint8_t> shadow, now; };
    std::vector<Region> regions;
    std::uint32_t pc{}; std::uint32_t pre[34]{};
    std::vector<std::uint8_t> delta;
    void put32(std::uint32_t v) { std::fwrite(&v, 4, 1, out); }
    void put_ctx(const AllegrexContext &c) {
        std::fwrite(c.gpr.data(), 4, 32, out); put32(c.hi); put32(c.lo); put32(c.pc);
        std::fwrite(c.fpr.data(), 4, 32, out); put32(c.fcr31);
        std::fwrite(c.vfpu.data(), 4, 128, out); std::fwrite(c.vfpu_ctrl.data(), 4, 16, out);
    }
    const std::uint8_t *host(Runtime &rt, Region &r) {
        if (r.base == 0x08000000u) return rt.memory().aot_fast_view().raw().ram;
        r.now.resize(r.size); rt.memory().copy_out(r.base, r.now); return r.now.data();
    }
    void begin(Runtime &rt, const AllegrexContext &c) {
        out = std::fopen(std::getenv("PSPRECOMP_REPLAY_OUT"), "wb");
        if (!out) { std::cerr << "[replay] cannot open output\n"; done = true; return; }
        regions = {{0x08000000u, 32u << 20, {}, {}}, {0x04000000u, 2u << 20, {}, {}}, {0x00010000u, 16u << 10, {}, {}}};
        put32(0x50524C31u); put32((std::uint32_t)runtime_thread_uid()); put_ctx(c);
        put32((std::uint32_t)regions.size());
        for (auto &r : regions) {
            auto *p = host(rt, r); r.shadow.assign(p, p + r.size);
            put32(r.base); put32(r.size); std::fwrite(p, 1, r.size, out);
        }
        active = true;
        std::cerr << "[replay] recording started\n";
    }
    void before(Runtime &rt, const AllegrexContext &c, std::uint32_t at) {
        pc = at; std::memcpy(pre, c.gpr.data(), 128); pre[32] = c.hi; pre[33] = c.lo;
        for (auto &r : regions) std::memcpy(r.shadow.data(), host(rt, r), r.size);
    }
    void after(Runtime &rt, const AllegrexContext &c, bool flip) {
        put32(pc | (flip ? 1u : 0u)); std::fwrite(pre, 4, 34, out);
        put32((std::uint32_t)runtime_thread_uid()); put_ctx(c);
        delta.clear(); std::uint32_t runs = 0;
        auto add = [&](const void *p, std::size_t n) { auto *b = (const std::uint8_t *)p; delta.insert(delta.end(), b, b + n); };
        for (auto &r : regions) {
            const auto *now = host(rt, r); const auto *old = r.shadow.data();
            for (std::uint32_t page = 0; page < r.size; page += 4096u) {
                if (!std::memcmp(now + page, old + page, 4096u)) continue;
                for (std::uint32_t i = page; i < page + 4096u;) {
                    if (!std::memcmp(now + i, old + i, 4)) { i += 4; continue; }
                    std::uint32_t j = i;
                    while (j < page + 4096u && std::memcmp(now + j, old + j, 4)) j += 4;
                    const std::uint32_t a = r.base + i, n = j - i;
                    add(&a, 4); add(&n, 4); add(now + i, n); ++runs; i = j;
                }
            }
        }
        put32(runs); put32((std::uint32_t)delta.size()); std::fwrite(delta.data(), 1, delta.size(), out);
        ++events;
        if (flip && ++frames >= frames_wanted) {
            put32(0u); std::fclose(out); active = false; done = true;
            std::cerr << "[replay] recorded frames=" << frames << " events=" << events << "\n";
            rt.stop("replay recording complete");
        }
    }
    static ReplayRecorder *get() {
        static ReplayRecorder *r = [] () -> ReplayRecorder * {
            if (!std::getenv("PSPRECOMP_REPLAY_OUT")) return nullptr;
            auto *x = new ReplayRecorder;
            x->frames_wanted = (std::uint32_t)std::atoi(std::getenv("PSPRECOMP_REPLAY_FRAMES"));
            x->start_after = std::strtoull(std::getenv("PSPRECOMP_REPLAY_SKIP_FLIPS"), nullptr, 10);
            return x;
        }();
        return r;
    }
};
} // namespace psprecomp
