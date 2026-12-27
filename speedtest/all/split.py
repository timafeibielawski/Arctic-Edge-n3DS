# The big functions keep only the blocks the recorded race ran; every way to another block goes on in the complete
# function (recomp_unit_N_cold), which then runs to its end. The compiler plans a tenth of the code at a time.
#   split.py <in> <out> [test]    test: the complete functions become stubs that stop the program
import re,glob,os,sys,shutil
A,B=sys.argv[1:3]; test=len(sys.argv)>3; os.makedirs(B,exist_ok=True); st=[0]*4
for f in sorted(glob.glob(A+'/*')):
    o=B+'/'+os.path.basename(f); m=None
    if 'generated_unit_' in f:
        s=open(f).read(); m=re.search(r'^void (recomp_unit_(\d+))_entry\(([^{]*)\) \{\n.*?^\}\n',s,re.M|re.S)
    if not m: shutil.copy(f,o); continue
    whole=m[0]; cold=f'{m[1]}_cold'; blocks=re.split(r'^(?=L_[0-9A-F]{8}:)',whole,flags=re.M); head=blocks[0]; blocks=blocks[1:]
    blocks[-1]=blocks[-1][:-2] # the function's closing brace
    is_cold={b[:10]:'__attribute__((cold))' in b.split('\n',1)[0] for b in blocks}
    ids=dict((l,i) for i,l in re.findall(r'case (\d+)u: goto (L_[0-9A-F]{8});',head)); assert set(ids)==set(is_cold),f
    hot=[b for b in blocks if not is_cold[b[:10]]]
    for i,b in enumerate(blocks): # no block runs into the next one
        last=[l for l in b.split('\n') if l.strip()][-1].strip()
        if last=='}': assert re.search(r'^      ?(?:.*; )?(goto L_\w+|return);\n    \}\s*$',b,re.M),(f,b[-300:])
        else: assert re.match(r'(.*; )?(goto L_\w+|return);$',last),(f,b[-300:])
    ref=set(x for b in hot for x in re.findall(r'\bgoto (L_[0-9A-F]{8});',b)); out=[x for x in sorted(ref) if is_cold[x]]
    head=re.sub(r'(case \d+u: )goto (L_[0-9A-F]{8});',lambda q:q[1]+('goto COLD_ENTRY;' if is_cold[q[2]] else f'goto {q[2]};'),head)
    a='    default:\n'; assert head.count(a)==1
    head=head.replace(a,f'    COLD_ENTRY: {cold}(rt, ctx, static_cast<std::uint16_t>(entry_id), aot_mem_ref); return;\n'+a)
    stubs=''.join(f'{x}: __attribute__((cold));\n    {cold}(rt, ctx, {ids[x]}u, aot_mem_ref); return;\n' for x in out)
    sig=f'void {cold}({m[3]})'
    full=sig+' { rt.stop("cold code"); }\n' if test else whole.replace(f'void {m[1]}_entry(',f'void {cold}(',1).replace(': __attribute__((cold));',':')
    s=s[:m.start()]+f'__attribute__((cold, noipa)) {sig};\n'+head+''.join(hot)+stubs+'}\n'+s[m.end():]+'\nnamespace psprecomp {\n__attribute__((cold, noipa)) '+full+'}\n'
    open(o,'w').write(s); st[0]+=1; st[1]+=len(hot); st[2]+=len(blocks); st[3]+=len(out)
print('split %d units: %d of %d blocks kept, %d ways out'%tuple(st))
