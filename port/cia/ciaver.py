import struct,sys
d=open(sys.argv[1],'rb').read(0x10000); h,_,_,cert,tik,tmd=struct.unpack_from('<IHHIII',d)
a=lambda x:(x+63)&~63
t=a(h)+a(cert)+a(tik); sig=struct.unpack_from('>I',d,t)[0]; body=t+{0x10004:0x140,0x10003:0x240}[sig]
v=struct.unpack_from('>H',d,body+0x9C)[0]; print('CIA version %d.%d.%d (%d), title %s'%(v>>10,v>>4&63,v&15,v,d[body+0x4C:body+0x54].hex()))
sys.exit(len(sys.argv)>2 and v!=int(sys.argv[2]))
