# gen6/ -> gen8/: mark every block the recorded race never ran as cold, so the compiler
# moves it out of the way (.text.unlikely) and the busy blocks sit together
import re,glob,os,struct,shutil
P=struct.unpack('<%dI'%0x180000,open('race10-profile.bin','rb').read())
cf=[0];cu=[0]
os.makedirs('gen8',exist_ok=True)
for f in glob.glob('gen6/*'):
    o='gen8/'+os.path.basename(f)
    if 'generated_unit_' not in f: shutil.copy(f,o); continue
    s=open(f).read(); m=re.search(r'^bool leaf_',s,re.M); k=m.start() if m else len(s)
    def mk(off): return lambda m: m.group(0) if P[((int(m.group(1),16)-0x08804000)>>2)+off] else m.group(0)+' __attribute__((cold));'
    a=re.sub(r'^L_([0-9A-F]{8}):',mk(0),s[:k],flags=re.M); b=re.sub(r'^L_([0-9A-F]{8}):',mk(0xC0000),s[k:],flags=re.M)
    # whole functions that never ran: cold too, which also groups them away from the rest
    parts=re.split(r'^(?=bool leaf_)',b,flags=re.M)
    for i,p in enumerate(parts):
        L=[int(x,16) for x in re.findall(r'^L_([0-9A-F]{8}):',p,re.M)]
        if p.startswith('bool leaf_') and L and not any(P[((x-0x08804000)>>2)+0xC0000] for x in L): parts[i]='__attribute__((cold)) '+p.replace(' __attribute__((cold));',''); cf[0]+=1
    b=''.join(parts); L=[int(x,16) for x in re.findall(r'^L_([0-9A-F]{8}):',a,re.M)]
    if L and not any(P[(x-0x08804000)>>2] for x in L): a=re.sub(r'^(void recomp_unit_\d+_entry\(.*\{)$',r'__attribute__((cold)) \1',a.replace(' __attribute__((cold));',''),flags=re.M); cu[0]+=1
    open(o,'w').write(a+b)
print('cold leaves',cf[0],'cold units',cu[0])
