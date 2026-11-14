#!/bin/sh
# 戦士: 使い方 tests/warrior.sh <タグ>。聖域の近くに敵を 2 体出し、戦士が倒す様子を撮る（結果は out/screens/<タグ>/）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-warrior}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;3.0:wc_view:time=0.7 x=-30 z=0.5 yaw=1.5708 pitch=-0.15;5.0:screenshot:$d/01_tribe.png;6.0:wc_mob_at:x=-44 z=-4;6.1:wc_mob_at:x=-44 z=4;9.0:screenshot:$d/02_fight.png;20.0:screenshot:$d/03_after.png;21.0:quit" -- --offscreen --fixed-dt 2>&1 | grep -E "tribe:|rror" || true
