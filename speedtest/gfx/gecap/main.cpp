// Runs captured display lists (ge/arctic-ge-NN.bin) through a P3P3DS renderer.
// usage: gecap first count [log]   -> ge/soft-NN.bin (EDRAM), census on stdout
#include "p3p3ds/hle/ge.hpp"
#include "psprecomp/runtime.hpp"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <span>
#include <vector>
using Bytes = std::vector<std::uint8_t>;
static Bytes read(const char *f) { Bytes b; if (FILE *p = std::fopen(f, "rb")) { std::fseek(p, 0, SEEK_END); b.resize(std::ftell(p)); std::rewind(p); std::fread(b.data(), 1, b.size(), p); std::fclose(p); } return b; }
int main(int argc, char **argv) {
    const int first = std::atoi(argv[1]), count = std::atoi(argv[2]);
    psprecomp::Runtime rt; p3p3ds::hle::GeManager ge; ge.census = true;
    for (int f = first; f < first + count; ++f) {
        char n[64]; std::snprintf(n, sizeof n, "ge/arctic-ge-%02d.bin", f); const Bytes ram = read(n);
        std::snprintf(n, sizeof n, "ge/vram-%02d-in.bin", f); const Bytes vram = read(n);
        if (ram.size() < 5 || vram.empty()) { std::puts("missing capture"); return 1; }
        rt.memory().copy_in(0x08000000u, std::span(ram).subspan(4)); rt.memory().copy_in(0x04000000u, vram);
        if (argc > 3 && f == first) ge.draw_log = std::fopen(argv[3], "w"); else ge.draw_log = nullptr;
        std::uint32_t list; std::memcpy(&list, ram.data(), 4);
        const auto t = std::chrono::steady_clock::now(); const auto before = ge.renderer().stats();
        ge.enqueue_list(rt, list & 0x0FFFFFFFu, 0u, -1, 0u);
        const auto s = ge.renderer().stats();
        std::printf("frame %d list %08X commands %llu prims %llu vertices %llu triangles %llu sprites %llu transfers %llu clears %llu  %.0f ms %s\n", f, list, (unsigned long long)ge.last_list().commands,
            (unsigned long long)(s.prims - before.prims), (unsigned long long)(s.vertices - before.vertices), (unsigned long long)(s.triangles - before.triangles), (unsigned long long)(s.sprites - before.sprites),
            (unsigned long long)(s.transfers - before.transfers), (unsigned long long)(s.clears - before.clears), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), rt.stopped() ? rt.stop_reason().c_str() : "");
        Bytes out(2u << 20); rt.memory().copy_out(0x04000000u, out);
        std::snprintf(n, sizeof n, "ge/soft-%02d.bin", f); if (FILE *p = std::fopen(n, "wb")) { std::fwrite(out.data(), 1, out.size(), p); std::fclose(p); }
    }
    for (auto &[k, v] : ge.feature_counts()) std::printf("  %-48s %llu\n", k.c_str(), (unsigned long long)v);
}
