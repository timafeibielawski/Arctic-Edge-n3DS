# usage: run_pc.sh <name> <options...>
n=$1; shift; mkdir -p runs/$n
G="PROJECT/game"
timeout ${T:-90} pc/arctic.exe --elf "$G/EBOOT_DECRYPTED.BIN" --iso "$G/MotorStorm - Arctic Edge (USA) (En,Fr,De,Es,It,Nl,Pt,Ru).iso" --ms0 runs/$n/ms0 "$@" 2>&1 | grep -v "^$\|^====\|^  topaddr\|^  bufferw\|^  pixelf\|^  sync:\|VISUAL" > runs/$n/log.txt; echo "exit $?"
