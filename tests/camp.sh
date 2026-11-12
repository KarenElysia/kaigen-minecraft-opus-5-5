#!/bin/sh
# 敵の拠点と襲撃・雷: 使い方 tests/camp.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 夜にして守衛を増やし、襲撃が聖域へ向かう様子と、雷で倒す様子を撮る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-camp}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.7 yaw=1.5708 pitch=-0.2;2.1:wc_tribe_speed:4;2.2:wc_dev:1;6.0:wc_guards:5;6.5:wc_view:x=30 y=78 z=10 yaw=-1.5708 pitch=-0.2;8.0:screenshot:$d/01_camp.png;8.5:wc_view:x=-33.5 y=70 z=0.5 yaw=1.5708 pitch=-0.2;30.0:screenshot:$d/02_raid_marching.png;45.0:screenshot:$d/03_raid_arrives.png;46.0:wc_power:2;46.5:wc_mana:100;47.0:wc_cast;47.5:wc_cast;48.0:wc_cast;48.5:screenshot:$d/04_lightning.png;49.0:quit" -- --offscreen --fixed-dt
