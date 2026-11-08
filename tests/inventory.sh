#!/bin/sh
# インベントリの確認: 使い方 tests/inventory.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# クリック規則は wc_invclick で直接叩く（スクリプトからは UI のクリックが届かないため）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-inventory}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.5:wc_give:Stone,70;1.6:wc_give:Oak Planks,5;1.7:wc_give:Glass,3;2.0:wc_mode:inventory;2.5:screenshot:$d/01_bag.png;3.0:wc_invclick:slot=0;3.1:wc_invclick:slot=9;3.2:wc_invclick:slot=1 shift=1;3.3:wc_invclick:slot=2;3.4:wc_invclick:slot=10 right=1;3.5:wc_invclick:slot=10 right=1;3.6:wc_invclick:slot=11;4.0:screenshot:$d/02_moved.png;4.5:wc_invclick:slot=3;5.0:screenshot:$d/03_held.png;5.5:quit" -- --offscreen --fixed-dt
