# usage: port/build3ds.sh <game code objects> <name> ; the 3DS program: P3P3DS core, renderer, this port, game code -> po/<name>.elf
D=/c/devkitPro; W=C:/devkitPro; X=$D/devkitARM/bin/arm-none-eabi-g++.exe; P=ref/p3p; O=po; mkdir -p $O
A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
F="-std=gnu++20 -DVERSION=\"${VERSION:-test}\" $A -mword-relocations -ffunction-sections -D__3DS__ -DP3P3DS_USER_HEAP_BASE=0x08AB9500u -DPSPRECOMP_GUEST_RAM_FIXED=1 -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 -DPSPRECOMP_CHAIN_NOINLINE=1 -DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 -DPSPRECOMP_DIRECT_WINDOW_MAX=0x400000u -O2 -w $EXTRA -I port -I $P/core/include -I $P/recomp/PSPRecomp/include -I $P/profiles/p3p/config -I $P/platform/3ds -I $O -I $P/third_party/atrac3plus/src -I $P/third_party/atrac3plus/include -I $W/libctru/include"
S=$P/platform/3ds/shaders/ge.v.pica
if [ ! -s $O/ge.shbin ] || [ $S -nt $O/ge.shbin ]; then $D/tools/bin/picasso.exe -o $O/ge.shbin $S || exit 1; (cd $O; $D/tools/bin/bin2s.exe -H ge_shbin.h ge.shbin > ge_shbin.s; $D/devkitARM/bin/arm-none-eabi-as.exe -march=armv6k -mfloat-abi=hard ge_shbin.s -o ge_shbin.o); fi
C=$(sed -n '/P3P3DS_CORE_SOURCES/,/)/p' $P/cmake/p3p3ds_sources.cmake | grep -oE "core/\S+cpp" | sed "s|^|$P/|")
R=$(for f in decoder deflate elf32 guest_memory nid_registry program_analysis runtime sha256; do echo $P/recomp/PSPRecomp/src/$f.cpp; done)
H=$(find $P/core/include $P/recomp/PSPRecomp/include $P/platform/3ds port -name "*.hpp" -newer $O/stamp 2>/dev/null | head -1); if [ -n "$H" ] || [ ! -e $O/stamp ]; then rm -f $O/*.o.d $(ls $O/*.o 2>/dev/null | grep -v ge_shbin); fi; touch $O/stamp
export X F
for s in $C $R $(ls $P/third_party/atrac3plus/src/*.cpp) $P/platform/3ds/gpu_renderer.cpp port/{motorstorm_hle,motorstorm_atrac,fault,n3ds_main}.cpp; do o=$O/$(echo $s | sed 's/ref.p3p.//' | tr / _ | sed 's/cpp$/o/'); [ -s $o ] && [ $o -nt $s ] || echo "$s $o"; done | xargs -r -P 20 -L1 bash -c 'rm -f $1; $X $F -c $0 -o $1 2>&1 | grep -E "rror" -A4 | head -20'
ls $1/*.o $O/*.o > $O/$2.rsp; echo fastmem.o >> $O/$2.rsp
$X -specs=all/hot.specs $A -Wl,--gc-sections -Wl,--wrap=__system_allocateHeaps -Wl,--wrap=C3D_UpdateUniforms -Wl,--wrap=GPUCMD_Add @$O/$2.rsp -L$W/libctru/lib -lcitro3d -lctru -lm -o $O/$2.elf 2>&1 | grep -E "undefined|error|multiple" | sort | uniq -c | head -20
$D/tools/bin/smdhtool.exe --create "MotorStorm: Arctic Edge" "MotorStorm: Arctic Edge" "" port/icon/icon48.png $O/$2.smdh port/icon/icon24.png; $D/devkitARM/bin/arm-none-eabi-size.exe $O/$2.elf
