import struct,sys
for f in sys.argv[1:]:
    b=open(f,'rb').read(0x1200); e=b[0x200:]; F=lambda o:(hex(e[o]),hex(e[o+1]),hex(e[o+2]),hex(e[o+3]))
    print(f,'caps',F(0x20c),'desc',F(0x60c),'L2',e[0x20c]&1,'804',e[0x20c]>>1&1,'mode',e[0x20d]&15,'O3DS mode',e[0x20e]>>4,'kernel caps',[hex(x) for x in struct.unpack_from('<28I',e,0x370) if x!=0xffffffff])
