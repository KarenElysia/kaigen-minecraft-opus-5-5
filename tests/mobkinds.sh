#!/bin/sh
# 敵の種類（Gloom・Spitter・Brute）: 使い方 tests/mobkinds.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 夜に聖域の近くへ 3 種を 1 体ずつ出し、見た目・弾・戦士との戦いを撮る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-mobkinds}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;1.5:key_down:F3;1.6:key_up:F3;2.0:wc_view:time=0.7 x=-30 z=0.5 yaw=1.5708 pitch=-0.15;3.0:wc_mob_at:x=-46 z=-5 kind=0;3.1:wc_mob_at:x=-46 z=0 kind=1;3.2:wc_mob_at:x=-46 z=5 kind=2;3.5:screenshot:$d/01_kinds.png;6.0:screenshot:$d/02_fight.png;10.0:screenshot:$d/03_later.png;20.0:screenshot:$d/04_end.png;21.0:quit" -- --offscreen --fixed-dt 2>&1 | grep -E "tribe:|rror" || true
