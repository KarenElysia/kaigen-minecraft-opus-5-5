#!/bin/sh
# 雷: 使い方 tests/lightning.sh <タグ>。昼に守衛をトーテムのそばへ出し、離れた位置から雷を撃つ。
set -e
cd "$(dirname "$0")/.."
tag="${1:-lightning}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.3 x=18 y=75 z=0.5 yaw=-1.5708 pitch=-0.13;2.2:wc_dev:1;9.0:wc_guards:4;10.0:wc_power:2;10.1:wc_mana:100;11.0:screenshot:$d/01_guards.png;11.2:wc_cast;11.3:screenshot:$d/02_bolt.png;12.5:screenshot:$d/03_after.png;13.0:wc_view:pitch=-1.1;13.5:wc_mana:100;14.0:wc_cast;14.6:screenshot:$d/04_guards_struck.png;15.0:quit" -- --offscreen --fixed-dt
