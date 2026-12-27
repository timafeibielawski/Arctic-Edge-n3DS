# usage: port/chain.sh <tag> <recordings...> ; gen6 and the merged recordings -> game code g<tag>f/ ready for the 3DS compiler
t=$1; shift
python - $t "$@" <<'P'
import sys,struct
t=sys.argv[1]; a=bytearray(0x180000+200000)
for f in sys.argv[2:]:
    b=open(f,'rb').read(); assert len(b)==len(a),f
    a=bytearray((int.from_bytes(a,'little')|int.from_bytes(b,'little')).to_bytes(len(a),'little'))
open(t+'-blocks.bin','wb').write(struct.pack('<%dI'%0x180000,*a[:0x180000])); open(t+'-sites.bin','wb').write(a[0x180000:])
print('blocks',sum(x!=0 for x in a[:0x180000]),'sites',sum(x!=0 for x in a[0x180000:]),'both',a[0x180000:].count(3))
P
rm -rf g${t}?; sed "s/race10-profile.bin/$t-blocks.bin/;s/'gen8/'g${t}a/g" cold.py > cold-$t.py; python cold-$t.py && python ram.py apply g${t}a g${t}b $t-sites.bin && python tidy.py g${t}b g${t}c && python split.py g${t}c g${t}d && python localize.py g${t}d g${t}f
for n in 0 1 2 3 4 5 6 7; do SRC=g${t}d GEN=g${t}f N=$n python verify.py & done | sort | uniq -c; wait
