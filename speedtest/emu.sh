# usage: emu.sh variant maxseconds ; runs the test in Azahar, prints the log, closes only the Azahar it started
L="$APPDATA/Azahar/sdmc/arctic-speedtest-$1.txt"; rm -f "$L"
A=$(cygpath -w "$(pwd)/st/arctic-speedtest-$1.3dsx")
P=$(powershell -NoProfile -Command "(Start-Process 'C:/Program Files/Azahar/azahar.exe' -ArgumentList '\"$A\"' -PassThru).Id" | tr -dc 0-9)
for i in $(seq $2); do sleep 1; grep -qE 'segments|ERROR|STOPPED|cannot|needs' "$L" 2>/dev/null && break; done; echo "$i s"; cut -c1-220 "$L"
taskkill //F //PID $P >/dev/null || echo "NOT CLOSED $P"
