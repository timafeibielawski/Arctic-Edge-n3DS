# usage: link.sh variant objdir ; builds st/arctic-speedtest-<variant>.3dsx
V=$1; EXTRA="$3 -DNOSPIN"; [ -n "$FINAL" ] && EXTRA="$3"; D=/c/devkitPro; X=$D/devkitARM/bin/arm-none-eabi-g++.exe; W=C:/devkitPro
A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
RT=st/rt; FX=""; WR=""; [ -n "$FIXED" ] && { RT=st/rtf; FX="-DPSPRECOMP_GUEST_RAM_FIXED=1"; WR="-Wl,--wrap=__system_allocateHeaps"; }; mkdir -p $RT
F="-std=gnu++20 $A -mword-relocations -ffunction-sections -D__3DS__ $FX -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 -DPSPRECOMP_CHAIN_NOINLINE=1 -DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 -DPSPRECOMP_DIRECT_WINDOW_MAX=0x400000u -O2 -w -I ref/p3p/recomp/PSPRecomp/include -I $W/libctru/include"
if [ ! -s $RT/runtime.o ]; then for f in decoder deflate elf32 guest_memory nid_registry program_analysis runtime sha256; do $X $F -c ref/p3p/recomp/PSPRecomp/src/$f.cpp -o $RT/$f.o & done; wait; fi
$X $F -DVARIANT="\"$V\"" $EXTRA -c st/main.cpp -o st/main-$V.o || exit 1
ls $2/*.o $RT/*.o > st/$V.rsp; echo st/main-$V.o >> st/$V.rsp
$X -specs=3dsx.specs $A -Wl,--gc-sections $WR @st/$V.rsp -L$W/libctru/lib -lctru -lm -o st/$V.elf || exit 1
$D/tools/bin/smdhtool.exe --create "Arctic Edge speed test $V" "Times recorded race frames" "timafeibielawski" $W/libctru/default_icon.png st/$V.smdh
$D/tools/bin/3dsxtool.exe st/$V.elf st/arctic-speedtest-$V.3dsx --smdh=st/$V.smdh --romfs=st/romfs && ls -l st/arctic-speedtest-$V.3dsx
