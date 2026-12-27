# usage: png.py edram.bin addr out.png [w h] : EDRAM colour buffer (8888, stride 512) to PNG
import sys,zlib,struct
def png(path,w,h,rgb):
    raw=b''.join(b'\0'+rgb[y*w*3:(y+1)*w*3] for y in range(h)); c=lambda t,d: struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
    open(path,'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+c(b'IDAT',zlib.compress(raw,6))+c(b'IEND',b''))
def fb(b,off,w=480,h=272):
    o=bytearray(w*h*3)
    for y in range(h):
        r=b[off+y*2048:off+y*2048+w*4]
        for i in range(3): o[y*w*3+i:(y+1)*w*3:3]=r[i::4]
    return bytes(o)
if __name__=='__main__':
    png(sys.argv[3],480,272,fb(open(sys.argv[1],'rb').read(),int(sys.argv[2],16)))
