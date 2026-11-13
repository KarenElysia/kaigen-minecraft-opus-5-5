#!/bin/sh
# 雷の延焼: 使い方 tests/lightning_burn.sh <タグ>。木と草を置き、真上から雷を撃って燃えて焦げるか見る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-lightning_burn}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
cmds="0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;2.0:wc_view:time=0.3 x=18.5 y=80 z=0.5 yaw=-1.5708 pitch=-0.6;2.2:wc_dev:1;"
for y in 68 69 70 71; do cmds="${cmds}3.0:wc_setblock:x=18 y=$y z=0 id=9;"; done
for x in 17 18 19; do for z in -1 0 1; do cmds="${cmds}3.0:wc_setblock:x=$x y=72 z=$z id=10;"; done; done
cmds="${cmds}4.0:screenshot:$d/01_before.png;4.1:wc_view:pitch=-1.5;4.2:wc_power:2;4.3:wc_mana:100;4.5:wc_cast;5.2:wc_view:pitch=-0.6;5.5:screenshot:$d/02_after.png;6.0:quit"
hz/hzbuild --commands "$cmds" -- --offscreen --fixed-dt
