#!/bin/sh
# 試練の島・聖域・信徒・家・神の力: 使い方 tests/tribe.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# wc_tribe_speed で信徒を 4 倍速にし、家が建つまでを短く見る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-tribe}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.1:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.3 yaw=1.5708 pitch=-0.15;2.1:wc_tribe_speed:4;6.0:screenshot:$d/01_sanctuary.png;12.0:wc_view:yaw=0.4 pitch=-0.3 x=-32 y=76 z=-3;20.0:screenshot:$d/02_building.png;30.0:screenshot:$d/03_hut.png;30.2:wc_view:x=-38 y=75 z=9 yaw=0 pitch=-0.45;30.7:screenshot:$d/03b_followers.png;31.0:wc_view:x=-33.5 y=72 z=0.5 yaw=1.5708 pitch=-0.5;31.5:wc_mana:50;32.0:wc_cast;32.5:wc_cast;33.0:screenshot:$d/04_raised.png;33.5:wc_power:1;34.0:wc_cast;34.5:wc_cast;35.0:wc_cast;35.5:screenshot:$d/05_lowered.png;36.0:quit" -- --offscreen --fixed-dt
