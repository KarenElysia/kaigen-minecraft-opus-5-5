#!/bin/sh
# 叩くモーションの確認: 使い方 tests/mine.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 素手（腕）で地面を叩き、スイングの始め・最大・戻りを撮る。音は耳で確認する。
set -e
cd "$(dirname "$0")/.."
tag="${1:-mine}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;2.0:wc_view:time=0.35 yaw=2.4 pitch=-1.2;2.5:screenshot:$d/01_idle.png;3.0:key_down:Mouse Left;3.06:screenshot:$d/02_swing_start.png;3.15:screenshot:$d/03_swing_peak.png;3.25:screenshot:$d/04_swing_end.png;3.4:screenshot:$d/05_second_swing.png;3.5:key_up:Mouse Left;4.0:quit" -- --offscreen --fixed-dt
