# システム一覧

| ファイル | 責務 | 主な入出力・連携 |
|---|---|---|
| `wc_game.c` / `wc_game.h` | エントリーポイント、ゲームループ、モード遷移、入力、スクリプトコマンド | 全システムを呼ぶ。モード: LOADING / MENU / PLAYING / PAUSED / INVENTORY / SETTINGS / ERROR |
| `wc_world.c` | チャンク格子、ストリーミング、ジョブスケジューリング | gen / light / mesh を呼ぶ。`WcEditStore` と `WcMeshStore` を保持 |
| `wc_gen.c` | 地形生成: ノイズ、バイオーム、洞窟、鉱石、木、水、スポーン地点 | `wc_blocks.c` のノイズを使う |
| `wc_blocks.c` | ブロック定義、シンプレックスノイズ、草・葉・水の色 | 生成・メッシュ・アイコンが参照 |
| `wc_light.c` | 空光とブロック光の伝播・逆伝播（3×3 チャンク窓） | ブロック変更時に `wc_light_block_changed` |
| `wc_mesh.c` | セクション（16³）単位のメッシュ化、面バケット分け | 出力は quad レコード。角の計算は `shaders/wc_quad.glsl` |
| `wc_mesh_store.c` | GPU メッシュプール（最大 32 プール × 2^20 quad） | `wc_render.c` が描画 |
| `wc_render.c` / `wc_render.h` | 全描画パス、ターゲット、パイプライン | TECHNICAL_ARCHITECTURE.md の描画パス |
| `wc_textures.c` | 16×16 の手続きテクスチャ（albedo、normal+height、specular） | `wc_icons.c` が流用 |
| `wc_icons.c` | インベントリ用アイソメトリックアイコンを CPU でラスタライズ | UI が使用 |
| `wc_player.c` | 一人称物理（AABB 対ボクセル、ダッシュ、スニーク、水泳、飛行）、レイキャスト | `wc_world.c` を参照 |
| `wc_entities.c` | パーティクル、ホタル、手に持ったブロック | G-buffer に描画 |
| `wc_mobs.c` | 夜の敵「Gloom」（夜に 18〜28 ブロック先へ出現、追跡と近接攻撃、夜明けで燃え尽きる、最大 8 体）、プレイヤーの体力・回復・復活、プレイヤーの攻撃判定 | `wc_game.c` が毎フレーム `wc_survival_update` を呼ぶ。描画は `wc_entities.c`（箱の組み合わせ） |
| `wc_theme.c` | UI テーマ: 端末区分の判定、既定値、`assets/ui_theme.hzt` の読み込みと適用 | `wc_ui.c` が `g->theme` を参照。変更方法は UI_THEME.md |
| `wc_audio.c` | 手続き効果音（破壊・設置・足音・水しぶき）、雷、雨 | エンジンの `procgen/pg_audio.h` |
| `wc_ui.c` | メニュー、設定、HUD、インベントリ、統計パネル | エンジン UI |
| `wc_touch.c` | モバイルのタッチ操作 | `wc_ui.c` のボタン配置 |
| `wc_settings.c` | 画質プリセット（LOW / MEDIUM / HIGH / ULTRA / CUSTOM）と描画設定への変換 | `wc_render.c` |
| `wc_storage.c` | プレイヤーの編集をチャンクごとに記録 | `wc_world.c` が再生成時に適用 |

## スクリプトコマンド（`--commands` 用）

`wc_game.c` が登録: `wc_view`（位置・向き・時刻・飛行・スケール）、`wc_play`、`wc_mode`、`wc_preset`、`wc_setblock`、`wc_seed`、`wc_hud`、`wc_survival`（0/1）、`wc_mob`（前方へ敵を出す）、`wc_health`、`wc_time`（0〜24 時）、`wc_weather`（auto/clear/drizzle/rain/snow）、`wc_device`（auto/desktop/tablet/phone_l/phone_p）。`wc_mode` は `sky` も受ける。
定点スクリーンショットの検証に使う。

## サバイバル（Phase 3）

- 既定は生存モード。F4（プレイ中・タイトル・ポーズ）で創造モードと切り替えると、新しいワールドを作ってタイトル画面へ戻る（所持品・体力・敵もリセット）。
- 生存モードでは飛べない。ホットバーは空で始まり、壊した立方体ブロックが空きスロットへ自動で入る（植物などは数えるだけで自動では入らない）。置くと 1 減り、0 のブロックは置けない。数は各スロットの右下に出る。
- 体力は 20。敵の近接攻撃は 3 ダメージで 1 秒に 1 回。6 秒ダメージを受けないと毎秒 0.5 回復する。体力が 0 になるとスポーン地点で全快して復活する（持ち物の減少は未実装）。
- 敵は体力 10。左クリックで 4 ダメージ（クールダウン 0.4 秒、射程 3.5）。ブロックより手前にいる敵が優先される。
- 夜は `day_time` が 0.53〜0.97。

## 時間と天気の操作（C キー）

- 時計盤の針をドラッグして時刻を回せる（正午が上、深夜が下）。Dawn / Morning / Noon / Evening / Night / Midnight のプリセットと、時間を止めるボタンがある。
- 天気は Dynamic（自動）/ Clear / Drizzle / Rain / Snow と、雲量のスライダー。Snow はどのバイオームでも雪にする。
- 使えるのは創造モード（F4）か F3 のデバッグ表示のときだけ。生存モードでは、T の早送りと設定画面の時刻・天気の項目も同じ条件で隠す。
