import struct,sys,re,collections
names={int(a,16):n for a,n in re.findall(r'register_function\((0x[0-9A-F]+)u, &import_\d+, "([^"]+)"',open('gen/generated_registry.cpp').read())}
d=open(sys.argv[1],'rb').read(); p=8; uid=struct.unpack_from('<i',d,4)[0]
CTX=(32+3+32+1+128+16)*4; p+=CTX
n,=struct.unpack_from('<I',d,p);p+=4
for _ in range(n):
    b,s=struct.unpack_from('<II',d,p); print(hex(b),s, 'nonzero pages',sum(any(d[p+8+i:p+8+i+4096]) for i in range(0,s,4096))); p+=8+s
c=collections.Counter();sz=collections.Counter();thr=collections.Counter();per=[0];seq=[]
while 1:
    pc,=struct.unpack_from('<I',d,p);p+=4
    if not pc:break
    p+=136; t,=struct.unpack_from('<i',d,p);p+=4; npc=struct.unpack_from('<I',d,p+34*4)[0];p+=CTX
    r,b=struct.unpack_from('<II',d,p);p+=8+b
    k=names.get(pc&~1,hex(pc&~1)); c[k]+=1;sz[k]+=b;thr[t]+=1;per[-1]+=1
    seq.append((k,t,hex(npc)))
    if pc&1:per.append(0)
print(per,thr)
for k,v in c.most_common():print(v,sz[k],k)
