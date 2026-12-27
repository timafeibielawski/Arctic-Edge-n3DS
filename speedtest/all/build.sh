# usage: all/build.sh <name> <game code objects> ; game code, graphics and fastmem in one program
V=$1; D=/c/devkitPro; W=C:/devkitPro; X=$D/devkitARM/bin/arm-none-eabi-g++.exe
SP=; [ "$3" = hot ] && SP=all/hot.specs
A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
bash gfx/build.sh gfx 2>&1 | grep -iE "error|undefined"
I=$(sed -n 's/^F="\(.*\) \$2"$/\1/p' gfx/build.sh | sed 's/-I/\n-I/g' | grep '^-I' | tr '\n' ' '); P=ref/p3p; O=gfx/o; eval "I=\"$I\""
DEF="-std=gnu++20 $A -mword-relocations -ffunction-sections -D__3DS__ -DPSPRECOMP_GUEST_RAM_FIXED=1 -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 -DPSPRECOMP_CHAIN_NOINLINE=1 -DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 -DPSPRECOMP_DIRECT_WINDOW_MAX=0x400000u -O2 -w"
$X $DEF -DVARIANT="\"$V\"" $EXTRA $I -c all/main.cpp -o all/main-$V.o || exit 1
ls $2 gfx/o/*.o st/rtf/*.o > all/$V.rsp; echo "all/main-$V.o fastmem.o" >> all/$V.rsp
$X -specs=${SP:-3dsx.specs} $A -Wl,--gc-sections -Wl,--wrap=__system_allocateHeaps -Wl,--wrap=C3D_UpdateUniforms -Wl,--wrap=GPUCMD_Add @all/$V.rsp -L$W/libctru/lib -lcitro3d -lctru -lm -o all/$V.elf 2>&1 | grep -E "undefined|error|multiple" | sort | uniq -c | head -20
$D/tools/bin/smdhtool.exe --create "Arctic Edge test 5" "Times recorded race frames" "timafeibielawski" $W/libctru/default_icon.png all/$V.smdh; ls -l all/$V.elf
