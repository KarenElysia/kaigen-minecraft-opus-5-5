# UI テーマの変更方法

端末区分ごとの見た目は `assets/ui_theme.hzt`（データ）で変えられる。コードの修正は要らない。

## 端末区分

| 値 | 判定 |
|---|---|
| `WC_DEVICE_DESKTOP` | タッチ入力でない |
| `WC_DEVICE_TABLET` | タッチ入力で、画面の短辺が 600 論理 px 以上 |
| `WC_DEVICE_PHONE_LANDSCAPE` | タッチ入力で短辺が 600 未満、横長 |
| `WC_DEVICE_PHONE_PORTRAIT` | タッチ入力で短辺が 600 未満、縦長 |

`assets/ui_theme.hzt` の `profiles` に 4 つ書く。区分のプロファイルが無い場合は、コード内の既定値（`wc_theme_defaults`）を使う。

## 変えられる項目（`WcUiProfile`、`src/webcraft/wc_theme.h`）

- 色はすべて `r g b a`（0〜255、`a` が不透明度）。`a` を下げると透過する。
- 全体: `scale`（HUD の余白倍率）。
- 文字・パネル・ボタン: `text` `muted` `accent` `panel` `panel_border` `button`（透過率は `a`）`button_hover` `button_border` `inset` `popup` `primary_*`（主ボタンのグラデーション）。
- 文字の縁取り: `text_outline`（色）、`text_outline_width`（太さ）。
- 体力バー: `hp_fill`（通常）、`hp_fill_low`（少ないとき）、`hp_low_threshold`、`hp_back`、`hp_border`、`hp_width`、`hp_height`、`hp_radius`、`hp_border_width`。
- ホットバー: `hotbar_bg` `hotbar_border` `slot_bg` `slot_selected_bg` `slot_border` `slot_selected_border` `slot_size` `slot_radius` `hotbar_radius` `slot_border_width`。
- 被ダメージの画面フラッシュ: `hurt_flash`。

## 反映の手順

1. `assets/ui_theme.hzt` を編集する（項目の順番は `wc_theme.h` の宣言順のまま）。
2. `hz/hzbuild cook`（`hz/hzbuild run` でも自動でクックされる）。
3. 端末区分を切り替えて確認する: `--commands` の `wc_device:desktop|tablet|phone_l|phone_p|auto`。`tests/ui.sh` が 4 区分のスクショを撮る。

## 未対応

- 実行中の自動再読み込み（ホットリロード）。編集後はクックと再起動が要る。
- メニュー・設定画面のフォントサイズと間隔の変更（`scale` は HUD のみ）。
