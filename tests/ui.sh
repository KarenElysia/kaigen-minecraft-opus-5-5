#!/bin/sh
# UI の定点スクショ（時間・天気パネルと端末区分別テーマ）: 使い方 tests/ui.sh <タグ>。結果は out/screens/<タグ>/ に保存する。
set -e
cd "$(dirname "$0")/.."
tag="${1:-ui}"
d="out/screens/$tag"
rm -rf "$d"
mkdir -p "$d"
hz/hzbuild --commands "0.1:wc_seed:12345;1.0:wc_play;1.5:wc_survival:0;2.0:wc_time:19;2.5:wc_mode:sky;3.5:screenshot:$d/01_sky_desktop.png;4.0:wc_mode:paused;4.1:wc_play;4.5:wc_weather:snow;4.6:wc_time:12;9.0:screenshot:$d/02_snow_noon.png;9.5:wc_weather:rain;9.6:wc_time:22;14.0:screenshot:$d/03_rain_night.png;14.5:wc_device:tablet;15.0:screenshot:$d/04_tablet.png;15.5:wc_device:phone_l;16.0:screenshot:$d/05_phone_landscape.png;16.5:wc_device:phone_p;17.0:screenshot:$d/06_phone_portrait.png;17.5:quit" -- --offscreen --fixed-dt
