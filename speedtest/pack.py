# race10.rec -> romfs/state.bin (initial memory) + romfs/events.bin; drops the
# GE's rendered pixels (VRAM writes), which the game code never reads back.
import struct
d=open('race10.rec','rb').read(); CTX=(32+3+32+1+128+16)*4; p=8+CTX
n,=struct.unpack_from('<I',d,p); q=p+4
for _ in range(n): q+=8+struct.unpack_from('<I',d,q+4)[0]
open('st/romfs/state.bin','wb').write(d[:q])
out=bytearray(); cnt=0; drop=0
while 1:
    pc,=struct.unpack_from('<I',d,q)
    if not pc: break
    h=4+136+4+CTX; r,b=struct.unpack_from('<II',d,q+h); body=d[q+h+8:q+h+8+b]; keep=bytearray(); kr=0; i=0
    while i<b:
        a,l=struct.unpack_from('<II',body,i)
        if 0x04000000<=a<0x04800000: drop+=l
        else: keep+=body[i:i+8+l]; kr+=1
        i+=8+l
    out+=d[q:q+h]+struct.pack('<II',kr,len(keep))+keep; cnt+=1; q+=h+8+b
open('st/romfs/events.bin','wb').write(struct.pack('<I',cnt)+out); print(cnt,len(out),'dropped',drop)
