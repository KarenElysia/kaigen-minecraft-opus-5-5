#!/bin/sh
# 暮らしやすさ: 使い方 tests/climate.sh。シード 12345 の島で、信徒 1 人を砂漠・平原・雪原へ動かして状態をログに出す（目で見る画面はない）。
set -e
cd "$(dirname "$0")/.."
c="0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;3.0:wc_follower_at:x=-16 z=32"
for t in 5 10 15 20 25 30 35; do c="$c;$t.0:wc_follower_at:x=-16 z=32"; done
c="$c;36.0:wc_follower_at:x=-16 z=16"
for t in 40 44 48; do c="$c;$t.0:wc_follower_at:x=-16 z=16"; done
c="$c;50.0:wc_follower_at:x=16 z=-32;51.0:wc_follower_at:x=16 z=-32;52.0:quit"
hz/hzbuild --commands "$c" -- --offscreen --fixed-dt 2>&1 | grep -E "follower:|rror"
