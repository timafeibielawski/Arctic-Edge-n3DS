# usage: cmp.py out.png frame... : 3DS top screen (left) beside the reference scaled to 400x240 (right); prints mean difference
import sys,os; sys.path.insert(0,'ge'); from png import *
rows=b''; fs=[int(x) for x in sys.argv[2:]]
for f in fs:
    t=open(os.environ['APPDATA']+'/Azahar/sdmc/arctic-top-%d.rgb'%f,'rb').read(); r=fb(open('ge/vram-%02d-out.bin'%f,'rb').read(),0x98000 if f%2==0 else 0)
    o=bytearray()
    for y in range(240):
        sy=min(271,int((y+.5)*272/240)); o+=t[y*1200:y*1200+1200]
        for x in range(400):
            i=(sy*480+min(479,int((x+.5)*1.2)))*3; o+=r[i:i+3]
    o=bytes(o); d=[abs(o[y*2400+i]-o[y*2400+1200+i]) for y in range(240) for i in range(1200)]
    print('frame',f,'mean diff %.1f'%(sum(d)/len(d)),'>32: %.1f%%'%(100*sum(v>32 for v in d)/len(d))); rows+=o
png(sys.argv[1],800,240*len(fs),rows)
