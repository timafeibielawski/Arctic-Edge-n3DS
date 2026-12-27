# samples program counters of all threads through Azahar's debugger port: gdbsamp.py <samples> <out> <log file to wait on> <text>
import socket,sys,time,re,collections
n,out,log,text=int(sys.argv[1]),sys.argv[2],sys.argv[3],sys.argv[4]
for _ in range(60):
    try: s=socket.create_connection(('127.0.0.1',24689),2); break
    except OSError: time.sleep(.5)
s.settimeout(3); buf=b''
def send(p): s.sendall(b'$'+p+b'#%02x'%(sum(p)&255))
def recv():
    global buf
    while True:
        m=re.search(rb'\$([^#]*)#..',buf)
        if m: buf=buf[m.end():]; s.sendall(b'+'); return m[1]
        d=s.recv(65536)
        if not d: raise EOFError
        buf+=d
def ask(p): send(p); return recv()
print('?',ask(b'?')[:80]); print(ask(b'qSupported')[:100])
send(b'c'); f=open(out,'w'); t0=time.time()
while time.time()-t0<120:
    try:
        if text in open(log,errors='replace').read(): break
    except OSError: pass
    s.settimeout(.3)
    try:
        r=recv(); stops=globals().get('stops',0)+1
        if stops<6: print('stop',r[:120])
        send(b'c')
    except socket.timeout: pass
s.settimeout(3)
print('start',time.time()-t0); k=0; bad=0
while k<n and time.time()-t0<175:
    time.sleep(.03)
    try:
        s.sendall(b'\x03'); r=recv(); 
        if k==0: print(r[:200])
        th=[]; q=ask(b'qfThreadInfo')
        while q[:1]==b'm': th+=q[1:].split(b','); q=ask(b'qsThreadInfo')
        for t in th:
            ask(b'Hg'+t); g=ask(b'g')
            w=[int.from_bytes(bytes.fromhex(g[i*8:i*8+8].decode()),'little') for i in range(16)]
            f.write('%s %08x %08x\n'%(t.decode(),w[15],w[14]))
        f.write('-\n'); k+=1; send(b'c')
    except (socket.timeout,ValueError) as e:
        bad+=1
        if bad<4: print('err',e,buf[:80])
        buf=b''; send(b'c')
print('samples',k,'bad',bad,time.time()-t0); f.close()
