import sys,bisect,collections
S=[]
for l in open('runs/nm7.txt',errors='replace'):
    a=l.split(' ',2)
    if len(a)==3 and a[0] and a[1] in 'tTwW' and not a[2].startswith('$'): S.append((int(a[0],16),a[2].strip()))
K=[x[0] for x in S]; nm=lambda p: S[bisect.bisect(K,p)-1]
T=collections.defaultdict(list)
for l in open(sys.argv[1]):
    if l[0]=='-': continue
    t,p,r=l.split(); T[t].append((int(p,16),int(r,16)))
for t,v in T.items():
    c=collections.Counter(nm(p)[1].split('(')[0][:70] for p,r in v); print('THREAD',t,len(v)); 
    for k,n in c.most_common(int(sys.argv[2]) if t==sys.argv[3] else 4): print('  %5.1f%% %s'%(100*n/len(v),k))
if len(sys.argv)>4:
    v=T[sys.argv[3]]; c=collections.Counter((p) for p,r in v if sys.argv[4] in nm(p)[1]); print(sorted((hex(a),n) for a,n in c.most_common(40)))
