import sys
from dis import *
# code addresses that load/store/point at global X (lui base within the previous 40 instructions), or call X
T=[int(x,16) for x in sys.argv[1:]]
for t in T:
    print(f'-- {t:08X}'); lo=t&0xFFFF; j=(3<<26)|((t&0xFFFFFFF)>>2)
    hi=((t+0x8000)>>16)&0xFFFF
    for a in range(0x08804000,0x08A5B000,4):
        x=w(a)
        if x==j or x==((2<<26)|((t&0xFFFFFFF)>>2)): print(f'  {a:08X} {dis(a)}'); continue
        op=x>>26
        if (x&0xFFFF)==lo and (op in L or op==9):
            rs=x>>21&31
            for b in range(a-4,a-400,-4):
                y=w(b)
                if y>>26==15 and (y>>16&31)==rs:
                    if y&0xFFFF==hi: print(f'  {a:08X} {dis(a)}')
                    break
