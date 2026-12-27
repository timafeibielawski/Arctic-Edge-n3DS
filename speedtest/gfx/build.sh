# usage: gfx/build.sh variant "<extra flags>" ; objects are reused, delete gfx/o/<file>.o after a change
V=$1; D=/c/devkitPro; W=C:/devkitPro; X=$D/devkitARM/bin/arm-none-eabi-g++.exe; P=ref/p3p; O=gfx/o
A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
F="-std=gnu++20 $A -mword-relocations -ffunction-sections -D__3DS__ -DPSPRECOMP_GUEST_RAM_FIXED=1 -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 -DPSPRECOMP_CHAIN_NOINLINE=1 -DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 -DPSPRECOMP_DIRECT_WINDOW_MAX=0x400000u -O2 -w -I $P/core/include -I $P/recomp/PSPRecomp/include -I $P/profiles/p3p/config -I $P/platform/3ds -I $O -I $P/third_party/atrac3plus/src -I $P/third_party/atrac3plus/include -I $W/libctru/include $2"
S=$P/platform/3ds/shaders/ge.v.pica
if [ ! -s $O/ge.shbin ] || [ $S -nt $O/ge.shbin ]; then $D/tools/bin/picasso.exe -o $O/ge.shbin $S || exit 1; (cd $O; $D/tools/bin/bin2s.exe -H ge_shbin.h ge.shbin > ge_shbin.s; $D/devkitARM/bin/arm-none-eabi-as.exe -march=armv6k -mfloat-abi=hard ge_shbin.s -o ge_shbin.o); fi
C=$(sed -n '/P3P3DS_CORE_SOURCES/,/)/p' $P/cmake/p3p3ds_sources.cmake | grep -oE "core/\S+cpp"; cd $P; ls third_party/atrac3plus/src/*.cpp)
# a changed header rebuilds everything
H=$(find $P/core/include $P/recomp/PSPRecomp/include $P/platform/3ds -name "*.hpp" -newer $O/stamp 2>/dev/null | head -1); if [ -n "$H" ] || [ ! -e $O/stamp ] || [ gfx/build.sh -nt $O/stamp ]; then rm -f $O/core_*.o $O/platform_*.o; fi; touch $O/stamp
export X F O
for s in $C platform/3ds/gpu_renderer.cpp; do o=$O/$(echo $s | tr / _ | sed 's/cpp$/o/'); [ -s $o ] && [ $o -nt $P/$s ] || echo "$P/$s $o"; done | xargs -r -P 16 -L1 bash -c 'rm -f $1; $X $F -c $0 -o $1 2>&1 | grep -E "error|rror:" | head -5'
[ -s $O/platform_3ds_gpu_renderer.o ] || exit 1
$X $F -DVARIANT="\"$V\"" -c gfx/main.cpp -o gfx/main-$V.o || exit 1
$X -specs=3dsx.specs $A -Wl,--gc-sections -Wl,--wrap=__system_allocateHeaps -Wl,--wrap=C3D_UpdateUniforms -Wl,--wrap=GPUCMD_Add gfx/main-$V.o $O/*.o st/rtf/*.o $GFXLIB -L$W/libctru/lib -lcitro3d -lctru -lm -o gfx/$V.elf 2>&1 | grep -E "undefined|error" | sed 's/.*undefined/undefined/' | sort | uniq -c | head -20
$D/tools/bin/smdhtool.exe --create "Arctic Edge graphics test" "Draws recorded race frames" "timafeibielawski" $W/libctru/default_icon.png gfx/$V.smdh; $D/tools/bin/3dsxtool.exe gfx/$V.elf st/arctic-speedtest-$V.3dsx --smdh=gfx/$V.smdh --romfs=gfx/romfs && ls -l st/arctic-speedtest-$V.3dsx
