# GameEffectEngine Editor 仕様書・設計書 Index

[製品概要](../README.md) · [Editorの初版仕様と完成条件](editor.md)

最初に [標準画面と操作例](design/editor-ui/workspace.md) を見ると、魔法陣の一部を手動またはAIで調整する流れが分かります。[初版で制作する8つの作例](spec/effects/scope.md) は、Windows版の完成を判定するための課題です。

| 状態 | 読み方 |
| --- | --- |
| 初版の目標 | 独立Editorで実現する操作と受け入れ条件。実装はこれから |
| モックアップ | 画面構成・操作を確認したWeb試作。実AI接続やゲーム内再生の検証は含まない |
| 設計案・選定案 | 目標を満たす方法の候補。採用前に試作で確認する |
| 後続 | Editor完成後に比較するゲーム連携や、初版の対象外となる表現 |

## 分野別Index

| 分野 | 主な内容 | 仕様書 | 設計書 |
| --- | --- | --- | --- |
| エフェクトの表現範囲 | 制作できる表現と、重ね合わせたときに期待する見た目 | [仕様](spec/effects/README.md) | [設計](design/effects/README.md) |
| Editorの操作と画面構成 | レイヤー、タイムライン、カーブ、2D・3D表示、ノード概要 | [仕様](spec/editor-ui/README.md) | [設計](design/editor-ui/README.md) |
| エフェクトのデータ構造 | 作品を保存し、別の作業環境でも編集を続けるための条件 | [仕様](spec/effect-data/README.md) | [設計](design/effect-data/README.md) |
| AIによる生成と編集 | AIに許可する操作と提案の扱い | [仕様](spec/ai-editing/README.md) | [設計](design/ai-editing/README.md) |
| GUIとレンダリングの技術選定 | 制作環境とプレビューに必要な技術要件、候補の比較 | [仕様](spec/gui-rendering/README.md) | [設計](design/gui-rendering/README.md) |
| ソフトウェアアーキテクチャ | Editor全体の独立性と機能間の責務 | [仕様](spec/architecture/README.md) | [設計](design/architecture/README.md) |

## 文書の置き方

- **仕様書**は `spec/<分野>/` に置き、利用者ができることや、期待する結果をどう確認するかを記載します。
- **設計書**は `design/<分野>/` に置き、仕様を満たす仕組みや技術選定の理由を記載します。
- 文書を追加したら、同じフォルダの `README.md` にタイトルと相対リンクを追加します。検討中の案には「案」と明記します。

例えば、タイムラインで時刻を指定したときの表示は「Editorの操作と画面構成」の仕様書に、指定時刻の粒の位置を求める方法は「エフェクトの表現範囲」の設計書に記載します。
