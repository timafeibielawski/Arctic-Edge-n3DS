import struct,sys
for f in range(10):
    b=open('ge/arctic-ge-%02d.bin'%f,'rb').read(); la=struct.unpack_from('<I',b)[0]&0x0FFFFFFF; ram=b[4:]
    u32=lambda a: struct.unpack_from('<I',ram,a-0x08000000)[0]
    fl=lambda a: struct.unpack('<f',struct.pack('<I',(a&0xFFFFFF)<<8))[0]
    r=[0]*256; pc=la; off=0; st=[]; last=None; start=0; nd=0; out=[]
    while 1:
        w=u32(pc); pc+=4; op=w>>24; a=w&0xFFFFFF; r[op]=a; rel=lambda x: (((r[0x10]<<8)&0xFF000000|x)+off)&0x0FFFFFFF
        if op==8: pc=rel(a&~3)
        elif op==0xA: st.append((pc,off)); pc=rel(a&~3)
        elif op==0xB:
            if st: pc,off=st.pop()
        elif op==0x13: off=a<<8
        elif op==0x14: off=pc-4
        elif op==0xC: break
        elif op==4:
            s=lambda x:(x&1023,(x>>10)&1023); self=bool(r[0x1E]&1) and (r[0xA0]&0x1FFFF0)==(r[0x9C]&0x1FFFF0) and (r[0xA8]>>16)==4
            if r[0x24]&1: print("stencil draw",nd,"STEST %06X SOP %06X blend %d:%03X"%(r[0xDC],r[0xDD],r[0x21]&1,r[0xDF]),"vt %06X n %d prim %d"%(r[0x12],a&0xFFFF,a>>16&7)) if f==0 else 0
            if r[0xDF]==0x60 and r[0x21]&1: print(f,"tone draw",nd,"mat %06X %02X"%(r[0x55],r[0x58]),"tfunc %06X tex %d A0 %06X B8 %06X C3 %d"%(r[0xC9],r[0x1E]&1,r[0xA0],r[0xB8],r[0xC3]))
            k=('fb%06X/%d'%(r[0x9C],r[0x9D]&0x7FC),'sc',s(r[0xD4]),s(r[0xD5]),'vp',fl(r[0x42]),fl(r[0x43]),fl(r[0x45])-(r[0x4C]&0xFFFF)/16,fl(r[0x46])-(r[0x4D]&0xFFFF)/16,'region',s(r[0x15]),s(r[0x16]),'self',self)
            if k!=last: out.append((nd,k)); last=k
            nd+=1
    if f in(0,) : [print(*o) for o in out]
    print('frame',f,'draws',nd,'phases',[(o[0],o[1][0],o[1][3],o[1][-1]) for o in out][:14])
