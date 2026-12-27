import wave,array,math
def L(p):
    w=wave.open(p); a=array.array('h',w.readframes(w.getnframes())); return w.getframerate(),a[::2]
r,a=L('runs/wa.wav'); r,b=L('runs/wb.wav'); print(r,len(a),len(b))
def corr(x,y):
    n=min(len(x),len(y)); x=x[:n];y=y[:n]; sx=sum(i*i for i in x);sy=sum(i*i for i in y); return sum(i*j for i,j in zip(x,y))/math.sqrt(sx*sy) if sx and sy else 0, math.sqrt(sx/n), math.sqrt(sy/n)
def big(v): return max(range(1),default=0)
for s in range(4,len(a)//r-1,5):
    x=a[s*r:s*r+r//2]
    best=max(((corr(x,b[s*r+d:s*r+d+r//2])),d) for d in (0,256,512,768,1024,1280,1536,2048,3072))
    print('%2d s: best shift %5d match %.3f level %5.0f / %5.0f'%(s,best[1],*best[0]))
