D=/c/devkitPro; W=C:/devkitPro; X=$D/devkitARM/bin/arm-none-eabi-g++.exe; python vt/gen.py
A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
$X -std=gnu++20 $A -mword-relocations -ffunction-sections -D__3DS__ -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 -O2 -fno-schedule-insns -fno-schedule-insns2 -w -I ref/p3p/recomp/PSPRecomp/include -I $W/libctru/include -I vt -c vt/main.cpp -o vt/main.o && $X -specs=3dsx.specs $A -Wl,--gc-sections vt/main.o -L$W/libctru/lib -lctru -lm -o vt/vt.elf && $D/tools/bin/3dsxtool.exe vt/vt.elf st/arctic-speedtest-vt.3dsx
