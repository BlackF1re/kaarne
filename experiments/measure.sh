#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
xvfb-run -a -s '-screen 0 758x1024x24 -nolisten tcp' sh -eu -c '
    pss(){ awk "/^Pss:/{print \$2}" /proc/"$1"/smaps_rollup; }
    ticks(){ awk "{print \$14+\$15}" /proc/"$1"/stat; }
    capture(){
        xwd -id "$window" -silent -out experiments/out/frame.xwd
        convert experiments/out/frame.xwd experiments/out/"$1".png
        # Check original RGB samples, not a grayscale-converted image.
        convert experiments/out/"$1".png -depth 8 rgb:experiments/out/frame.rgb
        python3 experiments/check-gray.py experiments/out/frame.rgb
    }
    server=$(pgrep -n -x Xvfb)
    base=$(pss "$server")
    ./experiments/out/form & client=$!
    trap "kill $client 2>/dev/null || :; rm -f experiments/out/frame.xwd experiments/out/frame.rgb" EXIT
    window=$(timeout 10 xdotool search --sync --onlyvisible --name "^Kaarne controls experiment$" | head -n1)
    test -n "$window"
    sleep 2
    kill -0 "$client"
    echo "binary_bytes=$(wc -c < experiments/out/form)"
    echo "client_pss_kib=$(pss "$client")"
    echo "xserver_increment_pss_kib=$(($(pss "$server")-base))"
    a=$(ticks "$client"); b=$(ticks "$server"); sleep 5
    echo "idle_client_ticks_5s=$(($(ticks "$client")-a))"
    echo "idle_xserver_ticks_5s=$(($(ticks "$server")-b))"
    capture form
    xdotool mousemove --window "$window" 100 150 click 1
    sleep 1
    capture interaction
    kill -0 "$client"
'
