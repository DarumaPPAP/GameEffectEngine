# GameEffectEngine Editor 仕様書・設計書 Index

[製品概要](../README.md) · [開発規約](development/README.md) · [Editorの初版仕様と完成条件](editor.md)

最初に [標準画面と操作例](design/editor-ui/workspace.md) を見ると、魔法陣の一部を手動またはAIで調整する流れが分かります。[初版で制作する8つの作例](spec/effects/scope.md) は、Windows版の完成を判定するための課題です。

| 状態 | 読み方 |
| --- | --- |
| 初版の目標 | 独立Editorで実現する操作と受け入れ条件。[M1〜M7の実装状況と未検証項目](roadmap.md)を参照 |
| モックアップ | 画面構成・操作を確認したWeb試作。実AI接続やゲーム内再生の検証は含まない |
| 設計案・選定案 | 目標を満たす方法の候補。採用前に試作で確認する |
| 後続 | Editor完成後に比較するゲーム連携や、初版の対象外となる表現 |

## 初版の詳細設計

[仕様の点検記録](audit.md) · [開発ロードマップ](roadmap.md)

1. [パネルごとの操作と確定規則](spec/editor-ui/operations.md)、[日本語・英語の表示条件](spec/editor-ui/localization.md)と[翻訳リソースの設計案](design/editor-ui/localization.md)
2. [JSON作品と素材の保存](design/effect-data/format.md)
3. [AI操作APIとMCP接続](design/ai-editing/api.md)
4. [シミュレーション](design/effects/simulation.md)と[描画手順](design/gui-rendering/frame.md)

## GUIと描画の設計を読む順序

1. [GUIから独立した編集処理](design/architecture/editor-application.md)で、手動操作とAIの共通部分、画面を使わない試験を確認する。
2. [標準画面と移行手順](design/editor-ui/workspace.md)で、既存の部品から独自UIへ置き換える範囲を確認する。
3. [3つの描画APIとプレビューの接続](design/gui-rendering/backends.md)で、表示先やGPU資源の寿命と作品データの関係を確認する。
4. [技術選定案](design/gui-rendering/evaluation.md)と[API別の確認表](spec/gui-rendering/preview.md)で、試作と初版の合格条件を区別する。

## 分野別Index

| 分野 | 主な内容 | 仕様書 | 設計書 |
| --- | --- | --- | --- |
| エフェクトの表現範囲 | 制作できる表現と、重ね合わせたときに期待する見た目 | [仕様](spec/effects/README.md) | [設計](design/effects/README.md) |
| Editorの操作と画面構成 | レイヤー、タイムライン、カーブ、2D・3D表示、ノード概要 | [仕様](spec/editor-ui/README.md) | [設計](design/editor-ui/README.md) |
| エフェクトのデータ構造 | 作品を保存し、別の作業環境でも編集を続けるための条件 | [仕様](spec/effect-data/README.md) | [設計](design/effect-data/README.md) |
| AIによる生成と編集 | AIに許可する操作と提案の扱い | [仕様](spec/ai-editing/README.md) | [設計](design/ai-editing/README.md) |
| GUIとレンダリングの技術選定 | GUI候補の比較、3つの描画API、作例別の確認表 | [仕様](spec/gui-rendering/README.md) | [設計](design/gui-rendering/README.md) |
| ソフトウェアアーキテクチャ | 状態の所有者、共通の編集処理、GUIなしの検証 | [仕様](spec/architecture/README.md) | [設計](design/architecture/README.md) |

## 文書の置き方

- **仕様書**は `spec/<分野>/` に置き、利用者ができることや、期待する結果をどう確認するかを記載します。
- **設計書**は `design/<分野>/` に置き、仕様を満たす仕組みや技術選定の理由を記載します。
- 文書を追加したら、同じフォルダの `README.md` にタイトルと相対リンクを追加します。検討中の案には「案」と明記します。

例えば、タイムラインで時刻を指定したときの表示は「Editorの操作と画面構成」の仕様書に、指定時刻の粒の位置を求める方法は「エフェクトの表現範囲」の設計書に記載します。
