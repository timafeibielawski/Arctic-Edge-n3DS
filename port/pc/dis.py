import sys,struct
d=open('image.bin','rb').read(); B=0x08800000
R='zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra'.split()
def w(a): return struct.unpack_from('<I',d,a-B)[0]
SP={0:'sll',2:'srl',3:'sra',4:'sllv',6:'srlv',7:'srav',8:'jr',9:'jalr',10:'movz',11:'movn',16:'mfhi',18:'mflo',24:'mult',25:'multu',26:'div',27:'divu',33:'addu',32:'add',34:'sub',35:'subu',36:'and',37:'or',38:'xor',39:'nor',42:'slt',43:'sltu',44:'max',45:'min'}
I={8:'addi',9:'addiu',10:'slti',11:'sltiu',12:'andi',13:'ori',14:'xori',15:'lui'}
L={32:'lb',33:'lh',35:'lw',36:'lbu',37:'lhu',40:'sb',41:'sh',43:'sw',49:'lwc1',57:'swc1'}
BR={4:'beq',5:'bne',6:'blez',7:'bgtz',20:'beql',21:'bnel',22:'blezl',23:'bgtzl'}
def vr(n,size):
    m=(n>>2)&7;i=n&3
    if size==1:return f'S{m}{i}{n>>5&3}'
    k={2:2,3:3,4:4}[size];tr=n>>5&1;o={2:(n>>6&1)*2,3:(n>>6&1),4:0}[size]
    return f"{'R' if tr else 'C'}{m}{o if tr else i}{i if tr else o}.{'ptq'[k-2]}"
def vfpu(x):
    op=x>>26;sz=1+(x>>7&1)+2*(x>>15&1);d,s_,t=x&127,x>>8&127,x>>16&127;sub=x>>23&7
    V=lambda n:vr(n,sz)
    if op==0x18:return {0:'vadd',1:'vsub',2:'vsbn',7:'vdiv'}.get(sub,'v18?')+f' {V(d)},{V(s_)},{V(t)}'
    if op==0x19:
        if sub==1:return f'vdot {vr(d,1)},{V(s_)},{V(t)}'
        if sub==2:return f'vscl {V(d)},{V(s_)},{vr(t,1)}'
        return {0:'vmul',4:'vhdp',5:'vcrs',6:'vdet'}.get(sub,'v19?')+f' {V(d)},{V(s_)},{V(t)}'
    if op==0x1B:return {0:'vcmp',2:'vmin',3:'vmax',5:'vscmp',6:'vsge',7:'vslt'}.get(sub,'v1b?')+f' {V(d)},{V(s_)},{V(t)} c{d&15}'
    if op==0x34:return f'v34[{x>>16&0x3FF:03X}] {V(d)},{V(s_)}'
    if op==0x37:return f"{['vpfxs','vpfxt','vpfxd','viim','vfim'][min(sub>>1 if sub<6 else 3+(sub&1),4)]} {x&0xFFFFFF:06X}"
    if op==0x3C:return f"{['vmmul','vtfm2','vtfm3','vtfm4','vmscl','vcrsp/vqmul','?','v3C7'][sub]}{sz} d{d:02X}({V(d)}),s{s_:02X},t{t:02X}({V(t)})"
    return None
def dis(a):
    x=w(a);op=x>>26
    if op in(0x18,0x19,0x1B,0x34,0x37,0x3C):
        r=vfpu(x)
        if r:return r
    if op in(0x36,0x3E):
        n=(x>>16&31)|((x&1)<<5);im=x&0xFFFC;im=im-65536 if im&32768 else im
        return f"{'lv.q' if op==0x36 else 'sv.q'} {vr(n|(x&1)<<5,4)},{im}({R[x>>21&31]})"
    if op in(0x32,0x3A):
        n=(x>>16&31)|((x&3)<<5);im=x&0xFFFC;im=im-65536 if im&32768 else im
        return f"{'lv.s' if op==0x32 else 'sv.s'} {vr(n,1)},{im}({R[x>>21&31]})"
    if op==0x12 and (x>>21&31) in(3,7):return f"{'mfv' if x>>21&31==3 else 'mtv'} {R[x>>16&31]},{vr(x&127,1)}"
    return dis0(a)
def dis0(a):
    x=w(a);op=x>>26;rs,rt,rd,sh=x>>21&31,x>>16&31,x>>11&31,x>>6&31;im=x&65535;si=im-65536 if im&32768 else im;t=a+4+si*4
    if x==0:return 'nop'
    if op==0:
        f=x&63;n=SP.get(f,'sp%d'%f)
        if f in(0,2,3):return f'{n} {R[rd]},{R[rt]},{sh}'
        if f==8:return f'jr {R[rs]}'
        if f==9:return f'jalr {R[rs]}'
        return f'{n} {R[rd]},{R[rs]},{R[rt]}'
    if op==1:return f"{['bltz','bgez','bltzl','bgezl'][rt&3]}{'al' if rt&16 else ''} {R[rs]},{t:08X}"
    if op in(2,3):return f"{'j' if op==2 else 'jal'} {(a&0xF0000000)|(x&0x3FFFFFF)<<2:08X}"
    if op in BR:return f'{BR[op]} {R[rs]},{R[rt]},{t:08X}'
    if op==15:return f'lui {R[rt]},0x{im:X}'
    if op in I:return f'{I[op]} {R[rt]},{R[rs]},{si if op<12 else hex(im)}'
    if op in L:return f'{L[op]} {R[rt] if op<48 else "f%d"%rt},{si}({R[rs]})'
    if op==31 and x&63==0:return f'ext {R[rt]},{R[rs]},{sh},{rd+1}'
    if op==31 and x&63==4:return f'ins {R[rt]},{R[rs]},{sh},{rd-sh+1}'
    return f'.w {x:08X}'
if __name__=='__main__':
    for r in sys.argv[1:]:
        a,n=r.split('+');a=int(a,16)
        for i in range(int(n)):print(f'{a+4*i:08X}  {dis(a+4*i)}')
        print()
