import sys,struct,zlib
o,fs=sys.argv[1],sys.argv[2:]; C=3; R=-(-len(fs)//C); W=400*C; out=[bytearray(W*3) for _ in range(240*R)]
for i,f in enumerate(fs):
    d=open(f,'rb').read(); off=struct.unpack_from('<I',d,10)[0]; w,h=struct.unpack_from('<ii',d,18); b=struct.unpack_from('<H',d,28)[0]//8; st=(w*b+3)&~3
    for y in range(abs(h)):
        r=d[off+(abs(h)-1-y if h>0 else y)*st:][:w*b]; p=bytearray(w*3); p[0::3]=r[2::b]; p[1::3]=r[1::b]; p[2::3]=r[0::b]
        out[i//C*240+y][i%C*1200:i%C*1200+w*3]=p
c=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
open(o,'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',W,240*R,8,2,0,0,0))+c(b'IDAT',zlib.compress(b''.join(b'\0'+bytes(r) for r in out)))+c(b'IEND',b''))
