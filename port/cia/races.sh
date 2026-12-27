# usage: races.sh <parallel> <steps files...> ; recorded runs with a picture every 600 vblanks -> runs/t-<name>/
j=$1; shift
one(){ n=t-$(basename $1 .steps); rm -rf runs/$n; mkdir -p runs/$n; G="PROJECT/game"
[ $n = t-second-boot ] && cp -r runs/t-06-wolfpack-forward/ms0 runs/$n/ms0
case $n in t-timeattack*) export LINE_IN=lines/${n##*-}.txt;; esac
SPARSE=1 PROFILE=runs/$n/p.prof timeout 1200 pc/arctic-prof.exe --elf "$G/EBOOT_DECRYPTED.BIN" --iso "$G/MotorStorm - Arctic Edge (USA) (En,Fr,De,Es,It,Nl,Pt,Ru).iso" --input $1 --ms0 runs/$n/ms0 --skip-intro --frames runs/$n/f --from ${FROM:-1200} --every ${EVERY:-600} --wav runs/$n/a.wav --stop ${STOP:-16500} 2>&1 | grep --line-buffered -v "^$\|^====\|^  topaddr\|^  bufferw\|^  pixelf\|^  sync:\|VISUAL" > runs/$n/log.txt; echo "$n exit ${PIPESTATUS[0]}"; }
export -f one; ls "$@" | xargs -P $j -I{} bash -c 'one {}'
