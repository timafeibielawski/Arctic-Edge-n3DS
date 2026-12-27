# graphics core profile: phases in the renderer, for a -DSAMPLE build
F='ref/p3p/platform/3ds/gpu_renderer.cpp'; s=open(F,encoding='utf8').read()
def r(a,b,k=1):
    global s; assert s.count(a)>=1,a; s=s.replace(a,b,k)
i=s.index('void GpuRenderer::draw_raw'); h,t=s[:i],s[i:]
def q(a,b):
    global t; j=t.index(a); t=t[:j]+b+t[j:]
q('    const auto &l = raw.layout;','    const unsigned X = full ? 32u : raw.vtype != raw_bound_vtype_ ? 64u : 0u; ++g_n[X / 32u];\n    p3p_gpu_phase = X + 3;\n')
q('        auto *out = static_cast<std::uint8_t *>(alloc_linear(bytes','        p3p_gpu_phase = X + 4;\n')
q('    full = full || !state_valid_ || raw_gpu_frame_','    p3p_gpu_phase = X + 7;\n')
q('    // From here on nothing can start another GPU frame.','    p3p_gpu_phase = X + 8;\n')
q('    if (light) update_lighting(regs, l, skinned','    p3p_gpu_phase = X + 9;\n')
q('    if (raw_tex_ != nullptr && (texture || dirty(regs, kUvRegs)))','    p3p_gpu_phase = X + 10;\n')
q('    C3D_DrawArrays(','    p3p_gpu_phase = X + 11;\n')
s=h+t
r('    const RawLayout *raw = direct_ ?','    const ge::WorkerPhase gp(2);\n    const RawLayout *raw = direct_ ?')
r('    raw_chain_ = false;\n    timed_','    p3p_gpu_phase = 12; ++g_n[3];\n    { static const char *w; int z = !raw ? 4 : !raw_chain_ ? 5 : dirty(regs, kTargetRegs) ? 6 : 7; ++g_n[z]; }\n    raw_chain_ = false;\n    timed_')
r('    if (raw != nullptr) {\n        draw_raw(memory, regs, *raw, prim, count, vertex_address, index_address, true);','    p3p_gpu_phase = 13;\n    if (raw != nullptr) {\n        draw_raw(memory, regs, *raw, prim, count, vertex_address, index_address, true);')
j=s.index('void GpuRenderer::present'); j=s.index('    begin_frame();',j); s=s[:j]+'    const ge::WorkerPhase gp(17);\n'+s[j:]
r('namespace p3p3ds::n3ds {','unsigned long g_n[8];\nnamespace p3p3ds::n3ds {')
r('#include "gpu_renderer.hpp"','#include "gpu_renderer.hpp"\n#include "p3p3ds/ge/async_renderer.hpp"')
open(F,'w',encoding='utf8',newline='\n').write(s)
G='ref/p3p/core/src/hle/ge.cpp'; s=open(G,encoding='utf8').read()
r('                const auto consumed = matrix_data_run(word, next, limit);','                p3p_gpu_phase = 14; const auto consumed = matrix_data_run(word, next, limit); p3p_gpu_phase = 1;')
r('            execute(rt,l,word);\n            l.previous=op;','            p3p_gpu_phase = 15; execute(rt,l,word); p3p_gpu_phase = 1;\n            l.previous=op;')
open(G,'w',encoding='utf8',newline='\n').write(s)
M='port/n3ds_main.cpp'; s=open(M,encoding='utf8').read()
r('std::uint32_t(::g_block)','std::uint32_t(::p3p_gpu_phase)')
r('                say("   sun %u','                say("   N %lu %lu %lu slow %lu: notraw %lu nochain %lu target %lu other %lu, commands %llu\\n", g_n[0],g_n[1],g_n[2],g_n[3],g_n[4],g_n[5],g_n[6],g_n[7], 0ull);\n                say("   sun %u')
r('volatile std::uint32_t g_block;','volatile std::uint32_t g_block; extern unsigned long g_n[8];')
r('g_sampling = vblank > 2350u;','g_sampling = scene == 0x08A76028u || scene == 0x08A76044u || scene == 0x08A76064u;')
open(M,'w',encoding='utf8',newline='\n').write(s)
