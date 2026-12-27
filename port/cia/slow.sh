# usage: slow.sh <percent> <emug arguments> ; Azahar with a slower CPU (100 = 268 MHz), then the user's setting again
I="$APPDATA/Azahar/config/qt-config.ini"; cp "$I" cia/qt.keep; trap 'cp cia/qt.keep "$I"' EXIT
sed -i "s/^cpu_clock_percentage=.*/cpu_clock_percentage=$1/; s/^cpu_clock_percentage\\\\default=.*/cpu_clock_percentage\\\\default=false/" "$I"; shift
sed -i "s/^output_type=.*/output_type=1/; s/^output_type\\\\default=.*/output_type\\\\default=false/" "$I"
bash cia/emug.sh "$@"
