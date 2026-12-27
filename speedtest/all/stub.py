# gen8/ -> gen9/, for the tests only: functions the recorded race never enters become stubs, so that
# several builds of the game code fit in memory. noipa: the callers must compile as before.
import re,glob,os,shutil
os.makedirs('gen9',exist_ok=True); n=[0,0]
for f in glob.glob('gen8/*'):
    o='gen9/'+os.path.basename(f)
    if 'generated_unit_' not in f: shutil.copy(f,o); continue
    s=open(f).read()
    def leaf(m): n[0]+=1; return '__attribute__((cold, noipa)) '+m.group(1)+' { rt.stop("cold code"); return false; }\n'
    def unit(m): n[1]+=1; return '__attribute__((cold, noipa)) '+m.group(1)+' { rt.stop("cold code"); }\n'
    s=re.sub(r'^__attribute__\(\(cold\)\) (bool leaf_[0-9A-F]{8}\([^{]*\)) \{\n.*?^\}\n',leaf,s,flags=re.M|re.S)
    s=re.sub(r'^__attribute__\(\(cold\)\) (void recomp_unit_\d+_entry\([^{]*\)) \{\n.*?^\}\n',unit,s,flags=re.M|re.S)
    open(o,'w').write(s)
print('stubbed leaves',n[0],'units',n[1])
