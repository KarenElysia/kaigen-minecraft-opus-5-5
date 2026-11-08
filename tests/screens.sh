#!/bin/sh
# 定点スクショ: 使い方 tests/screens.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
set -e
cd "$(dirname "$0")/.."
tag="${1:-current}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;3.0:wc_hud:1;3.5:screenshot:$d/01_spawn.png;4.0:wc_view:yaw=2.4 pitch=-0.2;4.5:screenshot:$d/02_view.png;5.0:wc_view:time=0.7 yaw=0.8;6.0:screenshot:$d/03_night.png;6.5:wc_mode:inventory;7.0:screenshot:$d/04_inventory.png;7.5:quit" -- --offscreen --fixed-dt
