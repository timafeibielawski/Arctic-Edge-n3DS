# Two things the game's code never needs, by its own structure (no recording involved):
#  - the test for vector prefixes left over from an earlier block: every prefix is used up in the block that sets it
#  - keeping the compare flag in memory when no block of the unit reads it without setting it first
import re,glob,os,sys,shutil
A,B=sys.argv[1:3]; os.makedirs(B,exist_ok=True); n=[0]*4
G=re.compile(r'^    if \(ctx\.vfpu_prefixes_default\(\)\) \{\n(.*?)^    \} else \{\n(.*?)^    \}\n',re.M|re.S)
SET=re.compile(r'ctx\.set_fpu_condition\((.*?)\);(?=\s*$)',re.M); GET='ctx.fpu_condition()'
for f in sorted(glob.glob(A+'/*')):
    o=B+'/'+os.path.basename(f)
    if 'generated_unit_' not in f: shutil.copy(f,o); continue
    s=open(f).read(); parts=re.split(r'^(?=L_[0-9A-F]{8}:)',s,flags=re.M)
    for b in parts: # a prefix set must be followed by its use in the same block
        k=max([m.end() for m in re.finditer(r'ctx\.vfpu_ctrl\[[012]u\] = 0x',b)],default=0)
        assert not k or re.search(r'with_(source|destination)_prefix|rt\.unsupported',b[k:]) or re.search(r'rt\.unsupported',s[s.index(b)+k:][:400]),(f,b[k:k+300])
    def g(m):
        assert 'prefix' not in m[1] and 'if (ctx.vfpu' not in m[2]; n[0]+=1; return m[1]
    if os.environ.get('ONLY')!='flag': parts=[G.sub(g,b) for b in parts]
    # exposed: a block that reads the flag before any set of its own
    exposed=sum(1 for b in parts if GET in b and (not SET.search(b) or SET.search(b).start()>b.index(GET)))
    n[1]+=exposed
    for i,b in enumerate(parts):
        m=list(SET.finditer(b))
        if os.environ.get('ONLY')=='guard' or exposed or len(m)!=1 or GET not in b[m[0].end():]: n[2]+=len(m); continue
        # the flag lives in a local of the block; labels inside need a scope of their own, so use a function-wide one
        b=b[:m[0].start()]+f'fc_ = ({m[0][1]});'+b[m[0].end():].replace(GET,'fc_'); n[3]+=1; parts[i]=b
    s=''.join(parts)
    if 'fc_ = ' in s: # one per function
        s=re.sub(r'^((?:__attribute__\(\([^\n]*\)\) )?(?:void recomp_unit_\d+_entry|(?:static )?bool leaf_[0-9A-F]{8})\([^;{]*\) \{\n)',r'\1    [[maybe_unused]] bool fc_;\n',s,flags=re.M)
    open(o,'w').write(s)
print('guards dropped %d, blocks reading an older flag %d, flag kept in memory %d, in a register %d'%tuple(n))
