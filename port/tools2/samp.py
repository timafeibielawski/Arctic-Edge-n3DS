import struct,collections,re,glob,sys
d=open(sys.argv[1],'rb').read(); s=struct.unpack('<%dI'%(len(d)//4),d); p=list(zip(s[::2],s[1::2])); n=len(p)
imp=dict((int(a,16),b) for a,b in re.findall(r'([0-9A-F]{8}) (\S+)',open('imports.txt').read())) if glob.glob('imports.txt') else {}
k=collections.Counter('game' if h==0 else 'sleep' if h==2 else 'phase%d'%h if h<16 else 'call' for g,h in p); print(n,{a:round(100*b/n,1) for a,b in k.items()})
print('CALLS'); 
for h,c in collections.Counter(h for g,h in p if h>=16).most_common(14): print('%5.1f%% %08X %s'%(100*c/n,h,imp.get(h,'')))
u={}
for f in glob.glob('gw2f/generated_unit_*.cpp'):
    cur=None
    for l in open(f):
        m=re.match(r'^L_([0-9A-F]{8}):',l)
        if m:u[int(m[1],16)]=1
print('GAME by 4K page'); t=0
for a,c in collections.Counter(g>>12 for g,h in p if h==0).most_common(12): print('%5.1f%% %05X000'%(100*c/n,a))
print('GAME blocks')
for a,c in collections.Counter(g for g,h in p if h==0).most_common(25): print('%5.2f%% %08X'%(100*c/n,a))
