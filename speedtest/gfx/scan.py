# Walks the display list of a capture: 1-weight values, fog/blend constants, stencil and texture memory.
import struct,sys,collections
f=int(sys.argv[1]); b=open('ge/arctic-ge-%02d.bin'%f,'rb').read(); la=struct.unpack_from('<I',b)[0]&0x0FFFFFFF; ram=memoryview(b)[4:]
def u32(a): return struct.unpack_from('<I',ram,(a&0x0FFFFFFF)-0x08000000)[0]
fl=lambda a: struct.unpack('<f',struct.pack('<I',(a&0xFFFFFF)<<8))[0]
r=[0]*256; pc=la; base=off=0; va=ia=0; st=[]; w1=collections.Counter(); C={k:collections.Counter() for k in('fog','fix','sten','mask','clutfmt','tex','world')}
bone=[0]*96; bi=0; view=[0]*12; vi=0; world=[0]*12; wi=0; proj=[0]*16; pi=0; n=0
while n<2000000:
    n+=1; w=u32(pc); pc+=4; op=w>>24; a=w&0xFFFFFF; r[op]=a
    rel=lambda x: (((r[0x10]<<8)&0xFF000000|x)+off)&0x0FFFFFFF
    if op==1: va=rel(a)
    elif op==2: ia=rel(a)
    elif op==8: pc=rel(a&~3)
    elif op==0xA: st.append((pc,off)); pc=rel(a&~3)
    elif op==0xB:
        if st: pc,off=st.pop()
    elif op==0x13: off=a<<8
    elif op==0x14: off=pc-4
    elif op==0xC: break
    elif op==0x2A: bi=a
    elif op==0x2B: bone[bi%96]=fl(a); bi+=1
    elif op==0x3C: vi=a
    elif op==0x3D: view[vi%12]=fl(a); vi+=1
    elif op==0x3A: wi=a
    elif op==0x3B: world[wi%12]=fl(a); wi+=1
    elif op==4:
        cnt=a&0xFFFF; vt=r[0x12]; tc,co,no,po,wt,ix=vt&3,(vt>>2)&7,(vt>>5)&3,(vt>>7)&3,(vt>>9)&3,(vt>>11)&3; nw=((vt>>14)&7)+1 if wt else 0; mo=((vt>>18)&7)+1
        o=0; al=1
        def f_(num,sz):
            global o,al
            if not sz: return
            o=(o+sz-1)//sz*sz+num*sz; al=max(al,sz)
        f_(nw,[0,1,2,4][wt]); f_(2,[0,1,2,4][tc]); f_(1,[0,0,0,0,2,2,2,4][co]); f_(3,[0,1,2,4][no]); f_(3,[0,1,2,4][po]); sz=(o+al-1)//al*al
        if nw==1:
            for i in range(cnt): w1[(wt,struct.unpack_from([0,'<B','<H','<f'][wt],ram,va-0x08000000+i*sz)[0])]+=1
        if nw: C['world'][('bone t',nw,round(max(map(abs,bone[9:12])),-1))]+=1
        else: C['world'][('world t',round(max(map(abs,world[9:12])),-1))]+=1
        if not vt>>23:
            C['fog'][(r[0x1F]&1,fl(r[0xCD]),fl(r[0xCE]),'%06X'%r[0xCF])]+=1
        if r[0x21]&1: C['fix'][('%X'%r[0xDF],'%06X'%r[0xE0],'%06X'%r[0xE1])]+=1
        C['sten'][(r[0x24]&1,'%06X'%r[0xDC],'%06X'%r[0xDD])]+=1
        C['mask'][('%06X'%r[0xE8],'%06X'%r[0xE9])]+=1
        if r[0x1E]&1:
            k=(r[0xA0]|(r[0xA8]&0xF0000)<<8,r[0xB8],r[0xC3],r[0xB0]|(r[0xB1]&0xF0000)<<8 if r[0xC3]>=4 else 0,r[0xC5]&3,(r[0xC2]>>16)&7); C['tex'][k]+=1
        if not ix: va+=cnt*sz*mo
print('list words',n,'view t',view[9:12]); print('one-weight values',w1.most_common(6))
for k,c in C.items():
    if k!='tex': print(k,len(c),c.most_common(9))
T=C['tex']; s=lambda k:(1<<(k[1]&15))*(1<<((k[1]>>8)&15)); print('textures',len(T),'texels',sum(map(s,T)),'by fmt,clutfmt',collections.Counter((k[2],k[4]) for k in T),'texels by',{q:sum(s(k) for k in T if (k[2],k[4])==q) for q in {(k[2],k[4]) for k in T}}); print('mip levels',collections.Counter(k[5] for k in T)); print('big',[(hex(k[0]),1<<(k[1]&15),1<<((k[1]>>8)&15),k[2],k[4]) for k in sorted(T,key=s)[-8:]])
