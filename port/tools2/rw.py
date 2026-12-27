import sys
p='ref/p3p/core/src/hle/ge.cpp'; s=open(p,encoding='utf8').read()
def r(a,b):
    global s; assert s.count(a)>=1,a; s=s.replace(a,b,1)
r('#include','''#include <cstdint>
#include <vector>
#include <map>
struct RW { std::uint32_t k, a, n, h; }; std::vector<RW> g_rw; bool g_rwon; std::map<std::uint64_t, std::uint32_t> g_rwbad; unsigned long g_rwn;
#include''')
r('namespace p3p3ds::hle {','''static psprecomp::GuestMemory *g_rwm;
static std::uint32_t rwh(std::uint32_t a, std::uint32_t n) {
    const auto *p = g_rwm->raw_pointer(a, n); if (!p) return 0; std::uint32_t h = n;
    for (std::uint32_t i = 0; i + 4u <= n; i += 4u) { std::uint32_t w; std::memcpy(&w, p + i, 4); h = (h ^ w) * 0x01000193u; h ^= h >> 15; } return h; }
void rw(std::uint32_t k, std::uint32_t a, std::uint32_t n) { if (g_rwon && g_rwm && n) g_rw.push_back({k, a, n, rwh(a, n)}); }
static void rwcheck(psprecomp::GuestMemory &m) { g_rwm = &m; for (const auto &x : g_rw) { ++g_rwn; if (rwh(x.a, x.n) != x.h) ++g_rwbad[std::uint64_t(x.k) << 32 | (x.a & 0x0FFFFFF0u)]; } g_rw.clear(); }
namespace p3p3ds::hle {''')
r('int cb, std::uint32_t opt) {\n    settle(rt);\n','int cb, std::uint32_t opt) {\n    settle(rt);\n    rwcheck(rt.memory());\n')
r('            if(!budget--)','            { static std::uint32_t a0, a1; if (l.pc != a1 && a1 > a0) { rw(1, a0, a1 - a0); a0 = l.pc; } else if (l.pc != a1) a0 = l.pc; a1 = l.pc + 4u; seg_end_ = &a1; }\n            if(!budget--)')
s=s.replace('l.pc += consumed * 4u;','l.pc += consumed * 4u; *seg_end_ = l.pc;').replace('l.pc+=n*4u;','l.pc+=n*4u; *seg_end_ = l.pc;')
r('void GeManager::pump(','static std::uint32_t *seg_end_;\nvoid GeManager::pump(')
open(p,'w',encoding='utf8',newline='\n').write(s)
p='ref/p3p/platform/3ds/gpu_renderer.cpp'; s=open(p,encoding='utf8').read()
s='#include <cstdint>\nvoid rw(std::uint32_t k, std::uint32_t a, std::uint32_t n);\n'+s
r('    const RawLayout *raw = direct_ ?','''    {
        const auto l = ge::vertex_layout(r24(regs, 0x12));
        if (l.index_format == 0u) rw(2, vertex_address, count * l.size * std::max<std::uint32_t>(l.morphs, 1u)); else rw(3, index_address, count * l.index_format);
        if (on(regs, 0x1E)) { const auto t = ge::texture_info(regs); static const unsigned bits[] = {16,16,16,32,4,8,16,32,4,8,8}; if (t.format < 11u) rw(4, t.address, t.width * t.height * bits[t.format] / 8u); }
    }
    const RawLayout *raw = direct_ ?''')
open(p,'w',encoding='utf8',newline='\n').write(s)
p='port/n3ds_main.cpp'; s=open(p,encoding='utf8').read()
r('volatile std::uint32_t g_block;','volatile std::uint32_t g_block; extern bool g_rwon; extern unsigned long g_rwn; \n#include <map>\nextern std::map<std::uint64_t, std::uint32_t> g_rwbad;')
r('        ++g_moves;\n','        ++g_moves; g_rwon = vblank > FROM;\n        if (static bool once; vblank >= TO && !once) { once = true; g_rwon = false; say("RW checked %lu\\n", g_rwn); for (const auto &[k, n] : g_rwbad) say("RW %lu %08lX %lu\\n", (unsigned long)(k >> 32), (unsigned long)k, (unsigned long)n); }\n')
open(p,'w',encoding='utf8',newline='\n').write(s)
s=open(p,encoding='utf8').read().replace('FROM',sys.argv[1]+'u').replace('TO &&',sys.argv[2]+'u &&'); open(p,'w',encoding='utf8',newline='\n').write(s)
