#!/bin/sh
# 敵 AI の確認: 使い方 tests/mobs.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 41 はグロウストーンの ID。F3 の Nearest で、光の中の敵が止まり、外の敵が近づくことを見る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-mobs}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.7 yaw=2.4 pitch=-0.15;2.5:wc_mob:12;2.6:screenshot:$d/01_start.png;3.6:screenshot:$d/02_one_second.png;6.0:screenshot:$d/03_open_ground.png;6.5:wc_health:20;7.0:quit" -- --offscreen --fixed-dt
