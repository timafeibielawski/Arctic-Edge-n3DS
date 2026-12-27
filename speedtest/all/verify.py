# Independent check of localize.py's output for the big functions: on every path a register is read only where its current value is.
# usage: for n in 0 1 2 3 4 5 6 7; do N=$n python verify.py & done; wait   (gen9 -> gen11; each prints 0 when right)
import re,glob,sys,collections
src=open('localize.py').read(); ns={}; sys.argv=['x',__import__('os').environ.get('SRC','gen9'),'/nonexistent']
exec(src[:src.index('stat=collections')],ns); touch=ns['touch']; ALL=(1<<66)-2
def ln(s):
    s=s.rstrip('_'); return 64 if s=='hi' else 65 if s=='lo' else int(s[1:])+(32 if s[0]=='f' else 0)
LOC=re.compile(r'\b(g\d+_|f\d+_|hi_|lo_)'); CX=re.compile(r'ctx\.(?:(gpr|fpr)\[(\d+)\]|(hi|lo)\b)')
def cx(m): return int(m[2])+(32 if m[1]=='fpr' else 0) if m[1] else 64 if m[3]=='hi' else 65
bad=collections.Counter()
import os
for f in sorted(glob.glob(os.environ.get('GEN','gen11')+'/generated_unit_*.cpp'))[int(os.environ['N'])::8]:
    L=open(f).read().split('\n'); i=next((k for k,l in enumerate(L) if re.match(r'^void recomp_unit_\d+_entry\(.*\{$',l)),None)
    if i is None: continue
    j=L.index('}',i); B=L[i:j]
    if not any('// PSP registers' in l for l in B): continue
    lab={l[:10]:k for k,l in enumerate(B) if re.match(r'^L_[0-9A-F]{8}:',l)}; d=next(k for k,l in enumerate(B) if l=='LOCAL_DISPATCH:')
    st={}; work=[]; skip={}; stk=[]
    for k,l in enumerate(B):
        for m in re.finditer(r'[{}]',l.split('//')[0]):
            if m[0]=='{': stk.append(k)
            elif stk:
                o=stk.pop()
                if o!=k and re.search(r'\b(if|else|for)\b.*\{\s*$',B[o]): skip[o]=k
    def push(k,s):
        if k in st: n=(st[k][0]&s[0],st[k][1]&s[1])
        else: n=s
        if st.get(k)!=n: st[k]=n; work.append(k)
    push(d,(0,ALL|1))
    def err(k,w): bad[(f[-8:-4],w,k,B[k][:150])]=1
    while work:
        k=work.pop(); loc,c=st[k]; l=B[k].split('//')[0]
        if 'frontier_diagnostics' in l: push(k+1,(loc,c)); continue
        # statement by statement
        def stmts(t,loc,c,chk):
            for q in re.sub(r'^\s*case \d+u: ','',t).split(';'):
                m=re.match(r'^\s*ctx\.[\w\[\]]+ = (\w+_)\s*$',q)
                if m:
                    x=1<<ln(m[1])
                    if not loc&x: chk('store of stale '+m[1])
                    c|=x; continue
                m=re.match(r'^\s*(\w+_) = (ctx\.(?:[gf]pr\[\d+\]|hi|lo))\s*$',q)
                if m and LOC.fullmatch(m[1]):
                    x=1<<ln(m[1])
                    if not c&x: chk('load of stale '+m[1])
                    loc|=x; continue
                w=re.match(r'^\s*(?:\{.*)?\b(g\d+_|f\d+_|hi_|lo_) = ',q)
                r=q[w.end():] if w else q
                for m in LOC.finditer(r):
                    if not loc&(1<<ln(m[1])): chk('use of stale '+m[1])
                for m in CX.finditer(q):
                    if cx(m): chk('raw ctx')
                if w: x=1<<ln(w[1]); loc|=x; c&=~x
            return loc,c
        chk=lambda w: err(k,w)
        m=re.match(r'^(\s*if \()(leaf_([0-9A-F]{8})\(|rt\.)(.*?)\) (\{ (.*?)goto (L_\w+); \}|goto (L_\w+);|ctx\.pc = \w+;)\s*$',l)
        if m:
            t=touch.get(m[3],ALL) if m[3] else ALL
            if t&~c: err(k,'call sees stale '+str([b for b in range(66) if t&~c>>b&1 and (t&~c)>>b&1]))
            loc&=~t
            g=m[7] or m[8]
            if g: a=stmts(m[6] or '',loc,c,chk); push(lab[g],a)
            push(k+1,(loc,c)); continue
        if re.search(r'\breturn\b|goto LOCAL_DISPATCH',l):
            if ALL&~c: err(k,'exit with stale ctx '+str([b for b in range(66) if (ALL&~c)>>b&1]))
            if re.match(r'^\s*([^{}]*;\s*)?return',l): continue
            if 'goto LOCAL' in l: push(d,(0,ALL|1)); push(k+1,(loc,c)); continue
        if k in skip and not l.strip().startswith('} else'): push(skip[k],(loc,c))
        gs=re.findall(r'goto (L_[0-9A-F]{8});',l)
        a=stmts(re.sub(r'goto L_\w+','',l),loc,c,chk)
        for g in gs: push(lab[g],a)
        if 'case ' in l: push(k+1,(loc,c)); continue
        if re.match(r'^\s*goto',l): continue
        # a conditional write leaves both possibilities
        if k+1<len(B): push(k+1,a)
print(len(bad)); 
for x in list(bad)[:15]: print(x)
