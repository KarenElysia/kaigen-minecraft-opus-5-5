#!/bin/sh
# 破壊のヒビの確認: 使い方 tests/crack.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 足元のブロックを叩き続け、0.1 秒ごとに撮る。ヒビが段階的に増え、壊れると消えることを見る。
set -e
cd "$(dirname "$0")/.."
tag="${1:-crack}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;2.0:wc_view:time=0.35 yaw=2.4 pitch=-1.2;3.0:key_down:Mouse Left;3.12:screenshot:$d/01.png;3.22:screenshot:$d/02.png;3.32:screenshot:$d/03.png;3.42:screenshot:$d/04.png;3.52:screenshot:$d/05.png;3.62:screenshot:$d/06.png;3.7:key_up:Mouse Left;4.0:quit" -- --offscreen --fixed-dt
