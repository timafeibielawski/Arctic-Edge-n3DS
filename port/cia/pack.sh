# usage: cia/pack.sh <elf> <smdh> <romfs folder> <name> <title id> <code> ; writes cia/<name>.cxi and .cia
M=${MAKEROM:-dl/makerom/x/makerom.exe}; O="-rsf cia/app.rsf -elf $1 -icon $2 -DAPP_ROMFS=$3 -DAPP_ID=$5 -DAPP_CODE=$6 -DAPP_BUILD=${BUILD:-1}"
$M -f ncch -o cia/$4.cxi $O "-DAPP_TITLE=${TITLE:-ArcticTest}" || exit 1 # no -desc: its templates drop the New 3DS settings
$M -f cia -o cia/$4.cia -content cia/$4.cxi:0:0 || exit 1
ls -l cia/$4.cia
