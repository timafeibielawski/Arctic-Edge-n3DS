import struct,sys
from dis import w,dis
B=0x08804000
d=open('PROJECT/game/EBOOT_DECRYPTED.BIN','rb').read()
phoff,=struct.unpack_from('<I',d,28);phn,=struct.unpack_from('<H',d,44);shoff,=struct.unpack_from('<I',d,32);shn,=struct.unpack_from('<H',d,48)
ph=[struct.unpack_from('<8I',d,phoff+32*i) for i in range(phn)]
print([(hex(p[0]),hex(p[1]),hex(p[2]),hex(p[4]),hex(p[5])) for p in ph])
sh=[struct.unpack_from('<10I',d,shoff+40*i) for i in range(shn)]
print([(hex(s[1]),hex(s[3]),hex(s[5])) for s in sh if s[1] in (9,0x700000A0,0x700000A1)][:10])
def orig(va): return struct.unpack_from('<I',d,ph[0][1]+va-B-ph[0][2])[0]
if __name__=='__main__':
    for a in (0x088EF180,0x088EF1BC,0x088EF1C4,0x088EF1C8,0x0893A014,0x0893A018,0x0893A020,0x0893A024): print(f'{a:08X} raw {orig(a):08X} image {w(a):08X} {dis(a)}')
