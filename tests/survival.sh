#!/bin/sh
# 敵・体力・採集の確認: 使い方 tests/survival.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
set -e
cd "$(dirname "$0")/.."
tag="${1:-survival}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;2.0:wc_view:time=0.7 yaw=2.4 pitch=-0.15;2.5:key_down:F3;2.6:key_up:F3;3.0:wc_mob:5;3.5:screenshot:$d/01_mob_ahead.png;4.0:key_down:Mouse Left;4.1:key_up:Mouse Left;4.5:screenshot:$d/02_gathered.png;5.0:wc_view:yaw=0.8;6.0:wc_mob:1;7.5:screenshot:$d/03_hurt.png;8.0:wc_view:yaw=2.4;8.1:wc_mob:2.5;8.6:key_down:Mouse Left;8.7:key_up:Mouse Left;9.2:key_down:Mouse Left;9.3:key_up:Mouse Left;9.8:key_down:Mouse Left;9.9:key_up:Mouse Left;10.5:screenshot:$d/04_after_fight.png;11.0:wc_health:4;11.5:screenshot:$d/05_low_health.png;12.0:quit" -- --offscreen --fixed-dt
