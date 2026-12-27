# usage: port/compile.sh g<tag> ; after chain.sh <tag>: compiles the game code and packs cia/game.cia
TUNE=-mtune=arm1136jf-s G=${1}f bash ccv.sh o$1 22 -O2 -fno-schedule-insns 2>&1 | tail -6; bash b3.sh o$1 6
