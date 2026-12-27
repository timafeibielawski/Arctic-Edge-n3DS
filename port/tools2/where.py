import re,bisect
M=[]
for l in open('pc/arctic.map',errors='replace'):
    q=re.match(r'^ \w{4}:\w{8}\s+(\S+)\s+([0-9a-f]{16}) .*?(\S+)$',l)
    if q: M.append((int(q[2],16),q[1],q[3]))
M.sort(); K=[m[0] for m in M]
for m in re.finditer(r'\+([0-9A-F]+)',open('runs/wz.txt',errors='replace').read()):
    x=0x140000000+int(m[1],16)
    if x>K[-1]+100000: continue
    b=M[bisect.bisect(K,x)-1]; print(hex(x-b[0]),b[1][:110],b[2])
