#!/bin/sh
# セーブ・ロード: 使い方 tests/save.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
# 1 回目の起動で保存し、別プロセスの 2 回目で別シードのワールドへ読み込んで復元を見る（テスト用の鍵 wt.* に保存するので本物のセーブは触らない）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-save}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
# 41 はグロウストーンの ID
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;2.0:wc_view:time=0.3 yaw=2.4 pitch=-0.2;2.5:wc_setblock:x=-26 y=77 z=46 id=41;2.6:wc_setblock:x=-26 y=78 z=46 id=41;2.7:wc_give:Stone,40;2.8:wc_give:Oak Log,7;3.0:wc_savenow;3.5:screenshot:$d/01_saved_world.png;7.0:quit" -- --offscreen --fixed-dt
hz/hzbuild --commands "0.1:wc_seed:777;1.0:wc_play;1.2:wc_spawns:0;2.0:wc_view:time=0.3 yaw=0;3.0:screenshot:$d/02_other_world.png;3.5:wc_loadsave;8.0:key_down:F3;8.1:key_up:F3;8.5:screenshot:$d/03_loaded.png;9.0:wc_mode:inventory;9.5:screenshot:$d/04_loaded_bag.png;10.0:quit" -- --offscreen --fixed-dt
