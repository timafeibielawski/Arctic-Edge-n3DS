import sys,os; sys.path.insert(0,'ge'); from png import *
F=int(sys.argv[2]); off=0x98000 if F%2==0 else 0; t=open(os.environ['APPDATA']+'/Azahar/sdmc/arctic-top-%d.rgb'%F,'rb').read()
R=fb(open('ge/vram-%02d-out.bin'%F,'rb').read(),off); S=fb(open('ge/soft-%02d.bin'%F,'rb').read(),off)
x0,y0,x1,y1=map(int,sys.argv[3:7]); k=int(sys.argv[7]) if len(sys.argv)>7 else 2; o=bytearray()
for y in range(y0*k,y1*k):
    for im,w,sx,sy in((t,400,1/1.2,240/272),(S,480,1,1),(R,480,1,1)):
        Y=min((240 if w==400 else 272)-1,int(y/k*sy))
        for x in range(x0*k,x1*k):
            i=(Y*w+min(w-1,int(x/k*sx)))*3; o+=im[i:i+3]
png(sys.argv[1],(x1-x0)*k*3,(y1-y0)*k,bytes(o))
