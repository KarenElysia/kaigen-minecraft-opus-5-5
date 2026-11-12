#!/bin/sh
# 雷・トーテム破壊・勝利・勝利後の制限・セーブ: 使い方 tests/win.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 1 回目の起動で戦って勝ち、保存する。2 回目は別プロセスで別シードから読み込み、勝利と信徒・家が戻るのを見る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-win}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.3 yaw=1.5708 pitch=-0.2;2.1:wc_tribe_speed:4;2.2:wc_dev:1;24.0:wc_view:x=30 y=72 z=0.5 yaw=-1.5708 pitch=-0.35;24.5:wc_guards:3;25.0:wc_power:2;25.5:wc_mana:100;27.0:screenshot:$d/01_guards.png;27.2:wc_cast;28.2:wc_cast;29.2:wc_cast;30.0:screenshot:$d/02_after_lightning.png;30.5:wc_totem:12;31.0:wc_view:x=33 y=70 z=0.5 yaw=-1.5708 pitch=-0.25;31.5:key_down:Mouse Left;34.5:key_up:Mouse Left;35.5:screenshot:$d/03_victory.png;45.0:screenshot:$d/04_after_victory.png;45.5:wc_savenow;50.0:quit" -- --offscreen --fixed-dt
hz/hzbuild --commands "0.1:wc_seed:777;1.0:wc_play;1.2:wc_spawns:0;3.0:wc_loadsave;12.0:key_down:F3;12.1:key_up:F3;13.0:wc_view:x=-33.5 y=70 z=0.5 yaw=1.5708 pitch=-0.2;14.0:screenshot:$d/05_loaded.png;14.5:quit" -- --offscreen --fixed-dt
