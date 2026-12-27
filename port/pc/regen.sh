# usage: regen.sh newgen oldgen newobjs oldobjs : generate, then reuse objects of units whose source is unchanged
rm -rf $1; mkdir -p $1 $3; ./fw3ds/Release/psp_recomp.exe ref/msae/profiles/motorstorm/game/EBOOT_DECRYPTED.BIN --auto $1 0x08804000 16384 --no-transfer-records --extra-entry 0x089C3ABC | tail -2
n=0; for f in $1/*.cpp; do b=$(basename $f .cpp); cmp -s $f $2/$b.cpp && cmp -s $1/generated_units.hpp $2/generated_units.hpp && cp -p $4/$b.o $3/ && n=$((n+1)); done; echo "unchanged $n"
