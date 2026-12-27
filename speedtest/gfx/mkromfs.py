# Packs ge/arctic-ge-NN.bin and ge/vram-00-in.bin (captures) into gfx/romfs: frame 0 whole, then changed pages.
import struct
R=lambda f:open(f,'rb').read()
a=R('ge/arctic-ge-00.bin'); prev=a[4:]
open('gfx/romfs/base.bin','wb').write(prev+R('ge/vram-00-in.bin'))
d=open('gfx/romfs/delta.bin','wb'); d.write(struct.pack('<I',10)+a[:4]+struct.pack('<I',0))
for f in range(1,10):
    b=R('ge/arctic-ge-%02d.bin'%f); c=b[4:]; pg=[i for i in range(0,len(c),4096) if c[i:i+4096]!=prev[i:i+4096]]
    d.write(b[:4]+struct.pack('<I',len(pg)))
    for i in pg: d.write(struct.pack('<I',0x08000000+i)+c[i:i+4096])
    prev=c
