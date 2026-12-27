# usage: gdb.sh <samples> <wait text> <out> <emug arguments>
I="$APPDATA/Azahar/config/qt-config.ini"; cp "$I" cia/qt.keep; trap 'cp cia/qt.keep "$I"' EXIT
sed -i "s/^cpu_clock_percentage=.*/cpu_clock_percentage=110/; s/^cpu_clock_percentage\\\\default=.*/cpu_clock_percentage\\\\default=false/; s/^use_gdbstub=.*/use_gdbstub=true/; s/^use_gdbstub\\\\default=.*/use_gdbstub\\\\default=false/" "$I"
n=$1; w=$2; o=$3; shift 3
rm -f "$APPDATA/Azahar/sdmc/arctic-edge/log.txt"
(sleep 3; python -P tools2/gdbsamp.py $n $o "$(cygpath -w $APPDATA/Azahar/sdmc/arctic-edge/log.txt)" "$w" > runs/gdb.txt 2>&1) &
bash cia/emug.sh "$@"; wait
