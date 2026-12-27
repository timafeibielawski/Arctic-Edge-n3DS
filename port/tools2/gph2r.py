import os,struct,collections,sys
d=open(os.environ['APPDATA']+'/Azahar/sdmc/arctic-edge/samples.bin','rb').read(); s=[x&0xffff for x in struct.unpack('<%dI'%(len(d)//4),d)[::2]]
N={0:'no phase',1:'list: registers',2:'candidate',3:'vertices static',4:'vertices copied',7:'texture+state',8:'matrices',9:'light',10:'uv, colour, layout',11:'draw submit',12:'slow: start',13:'slow: not raw',14:'list: matrices',15:'list: execute',17:'present'}
c=collections.Counter(s); T=len(s)
def nm(k): return ('full ' if k&32 else 'newtype ' if k&64 else '')+N.get(k&31,str(k&31))
for k,v in c.most_common(32): print('%5.1f%% %s'%(100*v/T,nm(k)))
print('full %.1f newtype %.1f'%(100*sum(v for k,v in c.items() if k&32)/T,100*sum(v for k,v in c.items() if k&64)/T))
