# Memory accesses that the recorded race only ever made to RAM lose their "is this RAM" check.
#   ram.py probe <in> <out>          instrumented copy: records in g_site which accesses ran and which left RAM
#   ram.py apply <in> <out> <dump>   accesses that ran and never left RAM use the unchecked form; those that
#                                    never went to RAM went to its uncached mirror (0x48...), which is RAM without bit 30
import re,glob,os,sys,shutil
mode,A,B=sys.argv[1:4]; os.makedirs(B,exist_ok=True); n=0; c=[0,0,0]
D=open(sys.argv[4],'rb').read() if mode=='apply' else None
SITE=re.compile(r'\b((?:aot_)?mem\.aot_(?:load|store)(?:8|16|32|q))\(')
for f in sorted(glob.glob(A+'/*')):
    o=B+'/'+os.path.basename(f)
    if 'generated_unit_' not in f: shutil.copy(f,o); continue
    def site(m):
        global n
        i=n; n+=1
        if mode=='probe': return f'{m[1]}(Site{{{i}u}} + '
        d=D[i]; c[0 if d==0 else 1 if d==1 else 2]+=1
        return m[1]+('_stack(' if d==1 else '(0xBFFFFFFFu & ' if d==2 else '(')
    s=SITE.sub(site,open(f).read())
    if mode=='probe': s='extern unsigned char g_site[]; struct Site { unsigned i; };\nstatic inline unsigned operator+(Site s, unsigned a) { g_site[s.i] |= (a >> 25) == 4u ? 1 : 2; return a; }\n'+s
    open(o,'w').write(s)
print('sites',n,'never ran / only RAM / also elsewhere',c)
