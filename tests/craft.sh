#!/bin/sh
# クラフトの確認: 使い方 tests/craft.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# レシピは 0 板、1 石レンガ、2 ガラス、3 砂岩、4 松明、5 丸石→石（assets/recipes.hzt の順）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-craft}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.5:wc_give:Oak Log,2;1.6:wc_give:Stone,4;1.7:wc_give:Sand,2;2.0:wc_mode:inventory;2.5:screenshot:$d/01_before.png;3.0:wc_craft:0;3.1:wc_craft:1;3.2:wc_craft:2;3.3:wc_craft:4;3.5:screenshot:$d/02_after.png;4.0:wc_give:Coal Ore,1;4.1:wc_craft:4;4.5:screenshot:$d/03_torch.png;5.0:quit" -- --offscreen --fixed-dt
