# usage: prof.sh <name> <steps> <stop vblank> ; run without drawing, recording blocks and accesses -> runs/<name>/p.prof
n=$1; mkdir -p runs/$n; G="PROJECT/game"
PROFILE=runs/$n/p.prof timeout ${T:-80} pc/arctic-prof.exe --elf "$G/EBOOT_DECRYPTED.BIN" --iso "$G/MotorStorm - Arctic Edge (USA) (En,Fr,De,Es,It,Nl,Pt,Ru).iso" --input $2 --ms0 runs/$n/ms0 --skip-intro --from 9999999 --stop $3 2>&1 | grep -v "^$\|^====\|^  topaddr\|^  bufferw\|^  pixelf\|^  sync:\|VISUAL" > runs/$n/log.txt; echo "$n exit ${PIPESTATUS[0]}"
