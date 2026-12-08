#!/bin/sh
# Two headless copies talking DS wireless over localhost (host on UDP 29610,
# guest on 29611). Usage: run_pair.sh NAME FRAMES DUMPS HOST_SCRIPT GUEST_SCRIPT
# WM_EXTRA="loss=5" adds wireless settings to both; EXTRA="--dump-ram" adds dq9 options. Scripts are dq9 --input-script files; output lands in ../work/runs/NAME/{host,guest}.
set -e
here=$(cd "$(dirname "$0")/../.." && pwd)
project=$(dirname "$here")
name=$1 frames=$2 dumps=$3 host_script=$4 guest_script=$5
rom=$(ls "$project"/rom/*.nds | head -1)
for side in host guest; do
    mkdir -p "$project/work/runs/$name/$side"
    rm -f "$project/work/runs/$name/$side"/frame_* "$project/work/runs/$name/$side/test.sav"
done
run() {  # side port peer script
    DSR_WM="port=$2,peer=127.0.0.1:$3,broadcast=0,log=1${WM_EXTRA:+,$WM_EXTRA}" "$here/build/game/game/dq9" --rom "$rom" \
        --save "$project/work/runs/$name/$1/test.sav" --abi-config "$here/build/gen/abi.ini" --headless \
        --frames "$frames" --rtc-epoch 1700000000 --input-script "$4" --dump-frames "$dumps" \
        --dump-dir "$project/work/runs/$name/$1" $EXTRA > "$project/work/runs/$name/$1/log.txt" 2>&1
}
base=${BASE:-29610}  # BASE=N moves the pair to ports N/N+1, so several pairs can run at once
run host $base $((base + 1)) "$host_script" &
run guest $((base + 1)) $base "$guest_script" &
wait
tail -n 1 "$project/work/runs/$name/host/log.txt" "$project/work/runs/$name/guest/log.txt"
