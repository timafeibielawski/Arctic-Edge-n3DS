# gen8/ -> gen10/: the generated leaf functions that the race runs keep the PSP registers in C++ locals. The
# compiler must write every change of ctx to memory; a local that nothing reads again costs nothing.
#   usage: localize.py <in> <out>
# Exact by construction: at a call, the changed registers the callee may touch are written back before it and the
# ones it may write are read again after it; at an exit every changed register is written back. Control flow is
# followed line by line, and anything conditional is only ever treated as "may".
import re,glob,os,sys,shutil,collections
A,B=sys.argv[1:3]
REG=re.compile(r'ctx\.(?:(gpr|fpr)\[(\d+)\]|(hi|lo)\b)')
def rid(m): return (int(m[2]) if m[1]=='gpr' else 32+int(m[2]) if m[1]=='fpr' else 64 if m[3]=='hi' else 65)
def ctxname(i): return f'ctx.gpr[{i}]' if i<32 else f'ctx.fpr[{i-32}]' if i<64 else 'ctx.hi' if i==64 else 'ctx.lo'
def name(i): return f'g{i}_' if i<32 else f'f{i-32}_' if i<64 else 'hi_' if i==64 else 'lo_'
def bits(m):
    i=0
    while m:
        if m&1: yield i
        m>>=1; i+=1
ALL=(1<<66)-2 # not $zero
CALL=re.compile(r'\bleaf_([0-9A-F]{8})\(rt, ctx, aot_mem\)')
HEAD=re.compile(r'^((?:__attribute__\(\(cold\)\) )?)bool leaf_([0-9A-F]{8})\(Runtime &rt.*\{$')
src={}; funcs={}
for f in sorted(glob.glob(A+'/*')):
    b=os.path.basename(f); s=open(f).read(); src[b]=s
    if 'generated_unit_' not in b: continue
    L=s.split('\n'); i=0
    while i<len(L):
        m=HEAD.match(L[i])
        if m:
            j=i
            while L[j]!='}': j+=1
            funcs[m[2]]=(b,i,j,bool(m[1]),L[i+1:j]); i=j
        i+=1
# what each function may touch, its callees included
touch={};calls={}
for a,(b,i,j,cold,body) in funcs.items():
    t=0;c=set()
    for l in body:
        if 'frontier_diagnostics' in l: continue
        for m in REG.finditer(l): t|=1<<rid(m)
        c|=set(CALL.findall(l))
        if 'invoke_chained_import' in l or 'set_gpr' in l or re.search(r'\brt\.(?!memory\(\)|frontier)\w+\(.*\bctx\b',l): t=ALL
    touch[a]=t&ALL; calls[a]=c
again=True
while again:
    again=False
    for a in funcs:
        t=touch[a]
        for c in calls[a]: t|=touch.get(c,ALL)
        if t!=touch[a]: touch[a]=t; again=True
stat=collections.Counter()
def convert(a,body,unit=False):
    n=len(body); lab={}
    for k,l in enumerate(body):
        m=re.match(r'^(L_[0-9A-F]{8}):',l)
        if m: lab[m[1]]=k
    use=[0]*n; dfn=[0]*n; may=[0]*n; succ=[None]*n; sync=[0]*n; ret=[False]*n; cond=[False]*n; mention=0
    stack=[]
    for k,l in enumerate(body):
        t=l.strip()
        if t.startswith('}'): # closes a block first
            pass
        code=l.split('//')[0]
        # brace tracking: a block opened by if/else/for/while is conditional
        incond=any(stack)
        closes=0; opens=[]
        for m in re.finditer(r'[{}]',code):
            if m[0]=='{': opens.append(m.start())
            elif opens: opens.pop()
            else: closes+=1
        lead=re.match(r'^\s*(\}\s*)*',code)[0].count('}')
        for _ in range(min(lead,closes)): stack.pop()
        incond=any(stack); cond[k]=incond
        for _ in range(closes-min(lead,closes)): stack.pop()
        for p in opens: stack.append(bool(re.search(r'\b(if|for|while)\b.*\)\s*$|\belse\s*$',code[:p])))
        if 'frontier_diagnostics' in l: succ[k]=[k+1]; continue
        w=r=0
        for m in REG.finditer(code):
            i=rid(m); x=1<<i
            if i==0: continue
            mention|=x
            if re.match(r'\s*[-+|&^]?=(?!=)',code[m.end():]):
                w|=x
                if re.match(r'\s*[-+|&^]=',code[m.end():]): r|=x
            else: r|=x
            if re.search(r'&\w+ = $',code[:m.start()]): w|=x; r|=x # a reference
        simple=re.match(r'^\s*ctx\.(gpr\[\d+\]|fpr\[\d+\]|hi|lo) = [^;]*;\s*$',code) or (re.match(r'^\s*\{ const std::u?int64_t product = [^;]*; ctx\.lo = [^;]*; ctx\.hi = [^;]*; \}\s*$',code))
        if simple and not incond: dfn[k]=w; use[k]=r
        else: use[k]=r|w
        may[k]=w
        jump=unit and 'goto LOCAL_DISPATCH' in code # all registers go back to ctx; the entry stubs load them again
        g=[lab[x] for x in re.findall(r'\bgoto (L_[0-9A-F]{8})\b',code)]
        final=(not incond) and re.match(r'^\s*([^{}]*;\s*)?(goto L_[0-9A-F]{8}|return\b[^;]*);\s*\}*\s*$',code)
        succ[k]=g+([] if final or k+1>=n else [k+1])
        c=CALL.findall(code)
        if c or 'invoke_chained_import' in code or 'set_gpr' in code or re.search(r'\brt\.(?!memory\(\))\w+(?:<[^;()]*>)?\(.*\bctx\b',code):
            s=0
            for x in c: s|=touch.get(x,ALL)
            sync[k]=s if c else ALL
            if len(c)>1: return None
        elif re.search(r'[(,]\s*ctx\s*[,)]',code) and not re.search(r'\bvf::\w+<[^;]*>\(ctx\);|^\s*recomp_unit_\d+_cold\(rt, ctx, \d+u, aot_mem_ref\); return;',code): return None
        if re.search(r'\breturn\b',code) or jump: ret[k]=True
        if unit and sync[k]:
            if re.match(r'^\s*(?:ctx\.pc = \w+; )?\(void\)rt\.\w+(<[^;]*>)?\([^;]*\); return;\s*$',code): sync[k]=0; succ[k]=[k+1] if incond else []; continue # behind the block, the path around it goes on
            if not re.match(r'^\s*if \((leaf_|rt\.)[^{}]*\) (?:goto L_[0-9A-F]{8}|ctx\.pc = \w+);\s*$',code) or cond[k]: return None
            continue
        if (sync[k] or ret[k]) and not re.match(r'^\s*(if \(|return\b|(ctx\.pc = \w+|rt\.unsupported\([^;]*\)|recomp_unit_\d+_cold\([^;]*\)); return;\s*$)',code): return None
        if sync[k] and not ret[k]: return None
    if stack: return None
    # changed registers, forwards. A call that fails returns at once: then all changed ones must be in ctx,
    # so those the callee does not touch are written back on that path only.
    din=[0]*n; work=list(range(n)); iq=[True]*n
    pred=[[] for _ in range(n)]
    for k in range(n):
        for x in succ[k]: pred[x].append(k)
    def dout(k):
        d=din[k]
        if sync[k]: d=d if cond[k] else d&~sync[k]
        elif ret[k] and not cond[k]: d=0
        return d|may[k]
    while work:
        k=work.pop(); iq[k]=False; o=dout(k)
        for x in succ[k]:
            if o&~din[x]:
                din[x]|=o
                if not iq[x]: iq[x]=True; work.append(x)
    flush=[0]*n; rest=[0]*n
    for k in range(n):
        if sync[k]: flush[k]=din[k]&sync[k]; rest[k]=0 if unit else din[k]&~sync[k]
        elif ret[k]: flush[k]=din[k]
    # needed registers, backwards
    lin=[0]*n; lout=[0]*n; work=list(range(n)); iq=[True]*n
    while work:
        k=work.pop(); iq[k]=False; o=0
        for x in succ[k]: o|=lin[x]
        lout[k]=o; i=o
        if sync[k]: i&=~sync[k]
        i=(i&~dfn[k])|use[k]|flush[k]|rest[k]
        if i!=lin[k]:
            lin[k]=i
            for x in pred[k]:
                if not iq[x]: iq[x]=True; work.append(x)
    wb=lambda m,ind: ''.join(f'{ctxname(i)} = {name(i)}; ' for i in bits(m))
    out=[]
    if unit: # the caller of the pass writes the declarations and the entry stubs
        out.clear()
    d32=[name(i) for i in bits(mention) if i<32 or i>63]; df=[name(i) for i in bits(mention) if 32<=i<64]
    if d32: out.append('    std::uint32_t '+', '.join(d32)+'; // PSP registers, see localize.py')
    if df: out.append('    float '+', '.join(df)+';')
    if unit: decl=list(out); out.clear()
    elif lin[0]: out.append('    '+''.join(f'{name(i)} = {ctxname(i)}; ' for i in bits(lin[0])))
    for k,l in enumerate(body):
        if 'frontier_diagnostics' in l: out.append(l); continue
        if flush[k]: out.append('    '+wb(flush[k],0)); stat['flush']+=bin(flush[k]).count('1')
        t=REG.sub(lambda m: name(rid(m)) if rid(m) else m[0],l)
        if rest[k]:
            i=t.index('return'); 
            if t.lstrip().startswith('if'): t=t[:i]+'{ '+wb(rest[k],0)+'return false; }'; assert l.rstrip().endswith('return false;'),l
            else: t='    { const bool done_ = '+t[i+6:].split(';')[0].strip()+'; if (!done_) { '+wb(rest[k],0)+'return false; } '+wb(rest[k],0)+'return true; }'; 
        if unit and sync[k] and 'goto ' in t:
            m=lin[succ[k][0]]&sync[k]; p=t.rindex('goto ')
            out.append(t[:p]+'{ '+''.join(f'{name(i)} = {ctxname(i)}; ' for i in bits(m))+t[p:].rstrip()+' }'); stat['reload']+=bin(m).count('1')
            m=lin[k+1]&sync[k] if k+1<n else 0
            if m: out.append('    '+''.join(f'{name(i)} = {ctxname(i)}; ' for i in bits(m)))
            continue
        out.append(t)
        if sync[k]:
            m=lout[k]&sync[k]
            if m and succ[k]: out.append('    '+''.join(f'{name(i)} = {ctxname(i)}; ' for i in bits(m))); stat['reload']+=bin(m).count('1')
    if unit: return decl,out,{x:lin[k] for x,k in lab.items()}
    return out
os.makedirs(B,exist_ok=True); byfile=collections.defaultdict(dict)
for a,(b,i,j,cold,body) in funcs.items():
    if cold: stat['cold']+=1; continue
    r=convert(a,body)
    if r is None: stat['left as is']+=1; print('left',a); continue
    stat['converted']+=1; byfile[b][i]=(j,r)
for b,s in src.items():
    if b in byfile:
        L=s.split('\n'); o=[]; i=0
        while i<len(L):
            o.append(L[i])
            if i in byfile[b]: j,r=byfile[b][i]; o+=r; i=j; continue
            i+=1
        s='\n'.join(o)
    open(B+'/'+b,'w').write(s)
# the big functions: a stub per entry loads what that entry needs
for f in sorted(glob.glob(B+'/generated_unit_*.cpp')):
    if len(sys.argv)>3 and os.path.basename(f)[15:19] not in sys.argv[3:]: continue
    L=open(f).read().split('\n'); i=next((k for k,l in enumerate(L) if re.match(r'^void recomp_unit_\d+_entry\(.*\{$',l)),None)
    if i is None: stat['units cold']+=1; continue
    j=i
    while L[j]!='}': j+=1
    d=next(k for k in range(i,j) if L[k]=='LOCAL_DISPATCH:'); b=next(k for k in range(d,j) if re.match(r'^L_[0-9A-F]{8}:',L[k]))
    r=convert(f,L[b:j],True)
    if r is None: stat['units left']+=1; print('left',f); continue
    decl,out,need=r
    def stub(m): w=need[m[2]]; return m[1]+''.join(f'{name(i)} = {ctxname(i)}; ' for i in bits(w))+'goto '+m[2]+';'
    sw=[re.sub(r'^(\s*case \d+u: )goto (L_[0-9A-F]{8});',stub,l) for l in L[d:b]]
    open(f,'w').write('\n'.join(L[:d]+decl+sw+out+L[j:])); stat['units']+=1
print(dict(stat))
