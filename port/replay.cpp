// Logs the draws of the recorded frames that the console has already drawn (speed test).
#include "p3p3ds/hle/ge.hpp"
#include "psprecomp/runtime.hpp"
#include <cstdio>
#include <vector>
int main(int, char **a) {
    using namespace p3p3ds;
    auto *rt = new psprecomp::Runtime(); auto *ge = new hle::GeManager(); ge->census = false;
    FILE *b = fopen(a[1], "rb"), *d = fopen(a[2], "rb"); if (!b || !d) return 1;
    fread(rt->memory().raw_pointer(0x08000000u, 0x2000000u), 1, 0x2000000u, b);
    std::vector<unsigned char> v(2u << 20); fread(v.data(), 1, v.size(), b); rt->memory().copy_in(0x04000000u, v);
    ge->draw_log = stdout;
    unsigned frames; fread(&frames, 4, 1, d);
    for (unsigned f = 0; f < frames; ++f) {
        unsigned h[2]; fread(h, 4, 2, d);
        for (unsigned p = 0; p < h[1]; ++p) { unsigned at; fread(&at, 4, 1, d); fread(rt->memory().raw_pointer(at, 4096), 1, 4096, d); }
        ge->enqueue_list(*rt, h[0] & 0x0FFFFFFFu, 0u, -1, 0u);
        if (rt->stopped()) { fprintf(stderr, "%s\n", rt->stop_reason().c_str()); return 2; }
    }
}
