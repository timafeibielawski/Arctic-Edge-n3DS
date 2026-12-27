# usage: b3.sh <game code objects> <lines of output> [release] ; release: new version number, and the CIA replaces the one in out/
# The console tells versions apart by this number: <build>.0.0. Build 2 still said 1.0.0.
P="PROJECT"
N=$(cat "$P/port/build-number" 2>/dev/null || echo 2); [ "$3" = release ] && N=$((N + 1))
rm -f $(find po -name "*n3ds_main*.o") # its text holds the version and build time
VERSION=$N EXTRA="$EXTRA" bash port/build3ds.sh ${1:-ogp1} t1 2>&1 | tail -${2:-12}
TITLE=ArcticEdge BUILD=$N bash cia/pack.sh po/t1.elf po/t1.smdh port-romfs game 0xFA7E2 CTR-P-ARCE 2>&1 | tail -1
python -P tools2/ciaver.py cia/game.cia $((N * 1024)) || exit 1
if [ "$3" = release ]; then cp cia/game.cia "$P/out/arctic-edge-v$N.cia" && echo $N > "$P/port/build-number" && ls "$P/out/"*.cia; fi # then remove the older one
