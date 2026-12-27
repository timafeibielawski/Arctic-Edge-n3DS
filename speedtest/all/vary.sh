# usage: all/vary.sh v0 v1 v2 v3 ; joins each folder into all/<name>.o with its symbols renamed, so that all fit in one program
D=/c/devkitPro/devkitARM/bin/arm-none-eabi
one(){ v=$1; rm -rf all/r-$v; mkdir -p all/r-$v
$2-nm.exe --defined-only $v/*.o | awk 'NF==3 && $2 ~ /[TDRB]/{print $3}' | sort -u | awk -v s=_$v '{ if ($1 ~ /register_generated_functions/) print $1, "_ZN9psprecomp11register_" substr(s,2) "ERNS_7RuntimeE"; else print $1, $1 s }' > all/$v.sym
ls $v/*.o | xargs -P 8 -I{} bash -c "$2-objcopy.exe --redefine-syms=all/$v.sym {} all/r-$v/\$(basename {})"; ls all/r-$v | wc -l; }
for v in "$@"; do one $v $D & done; wait
