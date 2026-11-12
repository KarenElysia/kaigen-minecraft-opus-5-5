#!/bin/sh
# 神殿・光・洪水・夜明け: 使い方 tests/temple.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 神殿 0 は (-12,-20)、1 は (6,22)、2 は (22,-10) 付近（水なら少しずらす）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-temple}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.3 x=-6 y=80 z=-12 yaw=0.585 pitch=-0.25;2.1:wc_tribe_speed:4;2.2:wc_dev:1;14.0:wc_view:x=-12 y=100 z=-20 yaw=0 pitch=-1.55;14.3:screenshot:$d/01_temple_top.png;14.4:wc_view:x=-12 y=86 z=-8 yaw=0 pitch=-0.5;14.6:screenshot:$d/01_temple.png;14.7:wc_view:x=-6 y=80 z=-12 yaw=0.585 pitch=-0.25;14.5:wc_temple:0;15.0:screenshot:$d/02_opened.png;15.5:wc_power:3;15.6:wc_mana:100;15.7:wc_mob_at:x=-9 z=-14;16.5:wc_cast;18.0:screenshot:$d/03_light.png;22.0:screenshot:$d/04_light_burned.png;22.5:wc_temple:1;22.6:wc_temple:2;23.0:wc_power:4;23.1:wc_mana:100;23.5:wc_cast;26.0:screenshot:$d/05_flood.png;26.5:wc_time:22;27.0:wc_power:5;27.1:wc_mana:100;27.5:wc_cast;28.0:screenshot:$d/06_dawn.png;29.0:quit" -- --offscreen --fixed-dt
