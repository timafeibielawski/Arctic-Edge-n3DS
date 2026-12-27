import struct,collections
from rel import d,ph,sh,B,orig
from dis import w,dis
c=collections.Counter();bad=[]
for s in sh:
    if s[1]!=0x700000A0: continue
    for i in range(s[5]//8):
        off,info=struct.unpack_from('<II',d,s[4]+8*i); t=info&255; ob=info>>8&255; ab=info>>16&255
        if ob!=0: c[('data',t)]+=1; continue
        va=B+ph[0][2]+off; o=orig(va); n=w(va); c[(t,'changed' if n!=o else 'same')]+=1
        if n==o: bad.append((t,va))
print(c)
print(collections.Counter((t,dis(v).split()[0]) for t,v in bad).most_common(40))
for t,v in bad: print(hex(v),dis(v))
