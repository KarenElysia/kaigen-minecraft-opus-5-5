#!/bin/sh
# 道具: 使い方 tests/tools.sh <タグ>。素材を渡して 6 つの道具を作り、アイコン・手に持った形・採掘の速さを見る。
# レシピ 6〜11 は 木・石・鉄のツルハシと木・石・鉄の斧。鉄のツルハシはスロット 7（キー 7）。
set -e
cd "$(dirname "$0")/.."
tag="${1:-tools}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.2:wc_spawns:0;2.0:wc_view:time=0.3 yaw=1.5708 pitch=0;2.5:wc_give:Oak Planks,10;2.55:wc_give:Cobblestone,10;2.6:wc_give:Iron Ore,10;2.65:wc_give:Oak Log,6;3.0:wc_craft:6;3.05:wc_craft:7;3.1:wc_craft:8;3.15:wc_craft:9;3.2:wc_craft:10;3.25:wc_craft:11;3.6:wc_mode:inventory;4.0:screenshot:$d/01_crafted.png;4.4:wc_play;4.6:key_down:7;4.65:key_up:7;5.0:wc_setblock:x=-35 y=69 z=0 id=1;5.5:screenshot:$d/02_iron_pickaxe.png;5.6:key_down:Mouse Left;6.8:key_up:Mouse Left;7.2:screenshot:$d/03_iron_mined.png;7.4:key_down:1;7.45:key_up:1;7.6:wc_setblock:x=-35 y=69 z=0 id=1;8.0:key_down:Mouse Left;9.3:key_up:Mouse Left;9.7:screenshot:$d/04_hand_not_mined.png;10.0:quit" -- --offscreen --fixed-dt
