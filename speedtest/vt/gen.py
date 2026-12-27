import random
random.seed(7); r=random.Random(7)
L=[]
def reg(n): return r.randrange(128)
def add(fast,slow,k=6):
    L.append((fast,slow))
for n in (1,2,3,4):
  for k in range(6):
    d,s,t=reg(n),reg(n),reg(n)
    for op,e in ((0,'+'),(1,'-'),(2,'*'),(3,'/')):
        add(f'vf::arith<{op}u,{d}u,{s}u,{t}u,{n}u>(ctx)',f'{{float a[4]{{}},b[4]{{}},e[4]{{}};ctx.read_vfpu_vector_with_source_prefix(a,{s}u,{n}u,0u);ctx.read_vfpu_vector_with_source_prefix(b,{t}u,{n}u,1u);for(unsigned i=0;i<{n}u;++i)e[i]=a[i]{e}b[i];ctx.write_vfpu_vector_with_destination_prefix(e,{d}u,{n}u);}}')
    add(f'vf::dot<{d}u,{s}u,{t}u,{n}u>(ctx)',f'ctx.execute_vfpu_vdot({d}u,{s}u,{t}u,{n}u)')
    add(f'vf::scl<{d}u,{s}u,{t}u,{n}u>(ctx)',f'ctx.execute_vfpu_vscl({d}u,{s}u,{t}u,{n}u)')
    for op in (6,7): add(f'vf::set_if<{op}u,{d}u,{s}u,{t}u,{n}u>(ctx)',f'ctx.execute_vfpu_compare3({d}u,{s}u,{t}u,{n}u,{op}u)')
    for m in ('true','false'): add(f'vf::minmax<{m},{d}u,{s}u,{t}u,{n}u>(ctx)',f'ctx.execute_vfpu_vminmax({d}u,{s}u,{t}u,{n}u,{m})')
    for mode in (16,17,18,19):
        sc=r.choice((0,8,16,24,31)); add(f'vf::f2i<{mode}u,{sc}u,{d}u,{s}u,{n}u>(ctx)',f'f2i_old(ctx,{d}u,{s}u,{n}u,{sc}u,{mode}u)')
    sc=r.randrange(31); add(f'(ctx.execute_vfpu_compare3({s}u,{s}u,{t}u,{n}u,6u),vf::flag2i<{sc}u,{d}u,{s}u,{n}u>(ctx))',f'(ctx.execute_vfpu_compare3({s}u,{s}u,{t}u,{n}u,6u),f2i_old(ctx,{d}u,{s}u,{n}u,{sc}u,19u))')
    for ix in range(7):
        b=r.choice(('true','false')); add(f'vf::cmov<{d}u,{s}u,{n}u,{ix}u,{b}>(ctx)',f'ctx.execute_vfpu_vcmov({d}u,{s}u,{n}u,{ix}u,{b})')
  for cc in range(16): add(f'vf::cmp<{cc}u,{s}u,{t}u,{n}u>(ctx)',f'ctx.execute_vfpu_vcmp({s}u,{t}u,{n}u,{cc}u)')
for k in range(8): d,s=reg(1),reg(4); add(f'vf::i2uc<{d}u,{s}u>(ctx)',f'ctx.execute_vfpu_vi2uc({d}u,{s}u)')
for k in range(12):
  n=r.choice((2,4)); d,s=reg(n),reg(n); b=r.choice(('true','false')); add(f'vf::i2short<{b},{d}u,{s}u,{n}u>(ctx)',f'ctx.execute_vfpu_vi2short({d}u,{s}u,{n}u,{b})')
for side in (2,3,4):
  for k in range(8):
    d,s,t=reg(side),reg(side),reg(side)
    add(f'vf::mmul<{d}u,{s}u,{t}u,{side}u>(ctx)',f'ctx.execute_vfpu_vmmul_ct<{d}u,{s}u,{t}u,{side}u>()')
    for inl in (side,side-1): add(f'vf::tfm<{d}u,{s}u,{t}u,{side}u,{inl}u>(ctx)',f'tfm_old(ctx,{d}u,{s}u,{t}u,{side}u,{inl}u)')
open('vt/cases.inc','w').write(''.join(f'static void __attribute__((noinline)) a{i}(AllegrexContext &ctx){{{f};}}\nstatic void __attribute__((noinline)) b{i}(AllegrexContext &ctx){{{s};}}\n' for i,(f,s) in enumerate(L))+'static const Case cases[]={'+''.join(f'{{a{i},b{i},"{f}"}},\n' for i,(f,s) in enumerate(L))+'};\n')
print(len(L))
