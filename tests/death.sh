#!/bin/sh
# 死亡で所持品を落とし、取りに戻る流れ: 使い方 tests/death.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
set -e
cd "$(dirname "$0")/.."
tag="${1:-death}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.7 x=-14 z=50 above=1;3.5:wc_give:Stone,40;3.6:wc_give:Oak Log,7;4.0:wc_mode:inventory;4.5:screenshot:$d/01_before.png;4.6:wc_play;5.0:wc_health:0.5;5.1:wc_mob:1;7.0:screenshot:$d/02_after_death.png;7.5:wc_view:x=-14 z=50 above=1;9.5:screenshot:$d/03_picked_up.png;10.0:wc_mode:inventory;10.5:screenshot:$d/04_bag_back.png;11.0:quit" -- --offscreen --fixed-dt
