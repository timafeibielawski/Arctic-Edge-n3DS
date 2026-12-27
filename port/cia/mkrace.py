# race steps for every track and mode: mkrace.py ; writes port/steps/races/<name>.steps
import os
T=['goldrush','logjam','mudbowl','widowmaker','eaglefalls','wolfpack','ascension','angutaglacier','chasm','northernface','snowgod','vertigo']
G=['mixed','bike','atv','snowmachine','buggy','rally','snowplugger','snowcat','bigrig']
start="scene 08A75FC4 3000\nwait 110\npress START\nwait 100\npress CROSS       # new profile\nwait 100\npress CROSS       # name\nwait 100\npress CROSS       # driver\nwait 200\n"
def p(k,n=1,w=45): return ('press %s\nwait %d\n'%(k,w))*n
def free(t,rev=0,ticker=0,g=4,laps=1,after='',buggy=0,limit=11000):
    s=start+p('DOWN')+p('CROSS',w=100)+p('DOWN')+p('CROSS',w=200)+p('RIGHT',t)
    s+=p('DOWN')+p('RIGHT',rev)+p('DOWN')+p('RIGHT',ticker)+p('DOWN')+p('DOWN')+p('RIGHT',g)
    if not ticker and laps==1: s+=p('DOWN')+p('LEFT')
    s+=p('CROSS',w=200)+p('CROSS',w=300)+p('CROSS')
    s+="scene 08A76064 5000\n"
    return s+(after or "drive 11000\nwait 400\n"+p('CROSS',6,200))
os.makedirs('port/steps/races',exist_ok=True)
def w(n,s): open('port/steps/races/%s.steps'%n,'w').write(s)
for i,t in enumerate(T):
    w('%02d-%s-forward'%(i+1,t),free(i,0,0,[4,5,3,2,6,8,7,1,4,5,3,6][i]))
    w('%02d-%s-reverse'%(i+1,t),free(i,1,0,[5,4,2,8,3,6,1,7,5,4,6,2][i]))
    w('%02d-%s-ticker'%(i+1,t),free(i,i&1,1,[0,4,5,3,2,8,6,7,0,4,5,3][i]))
os.makedirs('port/steps/modes',exist_ok=True)
def m(n,s): open('port/steps/modes/%s.steps'%n,'w').write(s)
def ta(t): # wreckreation, time attack, "log on?" no, track, vehicle, ghost select
    return start+p('DOWN')+p('CROSS',w=100)+p('CROSS',w=120)+p('DOWN')+p('CROSS',w=200)+p('RIGHT',t)+p('CROSS',4,160)+"wait 500\n"+p('CIRCLE',1,200)
for i in (0,5,11): m('timeattack-%s'%T[i],ta(i)+"scene 08A76064 5000\ndrive 9000\nwait 400\n"+p('CROSS',5,200))
fest=start+p('CROSS',w=100)+p('CROSS',8,100)+"scene 08A76064 5000\n"
m('festival-race',fest+"drive 36000\nwait 400\n"+p('CROSS',10,200))
quick=free(5,g=4,after="stick 128 128\nwait 300\n")
for n,d in (('photo',1),('restart',3),('quit',4)):
    s=quick+p('START',w=60)+p('DOWN',d,30)+p('CROSS',w=150)
    if n=='photo': s+="hold LEFT\nwait 60\nhold NONE\n"+p('CROSS',w=200)+p('CIRCLE',2,120)
    else: s+=p('UP',w=30)+p('CROSS',w=600)
    m('pause-'+n,s+"wait 600\n")

for i,v,nm in ((1,3,'buggy'),(8,3,'buggy'),(11,7,'truck'),(5,7,'truck')): # the other vehicles a new profile has
    s=free(i,i&1,0,4).replace("scene 08A76064 5000","scene 08A76064 5000")
    a,b=s.split("scene 08A76064 5000"); a=a[:a.rindex(p('CROSS',w=200)+p('CROSS',w=300))]+p('CROSS',w=300)+p('RIGHT',v,60)+p('CROSS',w=300)+p('CROSS')
    m('%s-%s'%(nm,T[i]),a+"scene 08A76064 5000"+b)
for n in ('07-ascension-forward','07-ascension-reverse','08-angutaglacier-forward','08-angutaglacier-reverse','09-chasm-reverse','11-snowgod-reverse'):
    m('long-'+n,open('port/steps/races/%s.steps'%n).read().replace('drive 11000','drive 20000'))
