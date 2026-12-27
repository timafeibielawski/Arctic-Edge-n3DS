# usage: emug.sh <steps file> "<dump every> <from> <stop>" <max seconds> ; runs the game in Azahar, prints its log, closes only the Azahar it started
B="$APPDATA/Azahar/sdmc/arctic-edge"; rm -f "$B/log.txt" "$B/crash.txt" "$B/test.steps"; rm -rf "$B/frames"
[ -n "$1" ] && cp "$1" "$B/test.steps"; echo "$2" > "$B/test.txt"
A=$(cygpath -w "$(pwd)/cia/${CIA:-game}.cxi")
P=$(powershell -NoProfile -Command "(Start-Process 'C:/Program Files/Azahar/azahar.exe' -ArgumentList '\"$A\"' -PassThru).Id" | tr -dc 0-9)
for i in $(seq $3); do sleep 1; grep -qE '\[END\]|No .iso' "$B/log.txt" 2>/dev/null && break; done; echo "$i s"
taskkill //F //PID $P >/dev/null || echo "NOT CLOSED $P"; cut -c1-200 "$B/log.txt" | ${CUT:-tail -45}; cat "$B/crash.txt" 2>/dev/null | head -5
