# usage: cc3ds.sh outdir jobs optflags...
o=$1; j=$2; shift 2; mkdir -p $o
export G TUNE; export O=$o OPT="$*"
one(){ f=$1; b=$(basename $f .cpp); [ -s $O/$b.o ] && exit 0; /c/devkitPro/devkitARM/bin/arm-none-eabi-g++.exe -std=gnu++20 -march=armv6k ${TUNE:--mtune=mpcore} -mfloat-abi=hard -mtp=soft -mword-relocations -ffunction-sections -D__3DS__ -DPSPRECOMP_GUEST_RAM_FIXED=1 -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 -DPSPRECOMP_CHAIN_NOINLINE=1 -DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 -DPSPRECOMP_DIRECT_WINDOW_MAX=0x400000u $OPT -w -I ref/p3p/recomp/PSPRecomp/include -I ${G:-gen} -c $f -o $O/$b.tmp && mv $O/$b.tmp $O/$b.o || echo FAIL $f; }
export -f one
time { ls ${G:-gen}/*.cpp | xargs -P $j -I{} bash -c 'one {}'; }
ls $o/*.o | wc -l; /c/devkitPro/devkitARM/bin/arm-none-eabi-size.exe $o/*.o | awk '{s+=$1}END{print "text",s}'
