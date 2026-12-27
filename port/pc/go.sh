# go.sh name "input" from stop every cols : run + contact sheet
n=$1; rm -rf runs/$n/f; a=(); [ -n "$2" ] && a=(--input "$2")
bash run_pc.sh $n "${a[@]}" --frames runs/$n/f --from $3 --stop $4 --every $5 --wav runs/$n/a.wav ${7:-}; bash sheet.sh runs/$n/f runs/$n.png ${6:-8}
