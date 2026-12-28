# GameEffectEngine Editor 仕様書・設計書 Index

[製品概要](../README.md) · [Editorの初期仕様案と完成条件](editor.md)

独立したEditorでの制作フローと完成条件は、初期仕様案にまとめています。分野ごとの詳細は、下の表から参照できます。

## 分野別Index

| 分野 | 主な内容 | 仕様書 | 設計書 |
| --- | --- | --- | --- |
| エフェクトの表現範囲 | 制作できる表現と、重ね合わせたときに期待する見た目 | [仕様](spec/effects/README.md) | [設計](design/effects/README.md) |
| Editorの操作と画面構成 | 手動編集、タイムライン、3Dプレビューの操作 | [仕様](spec/editor-ui/README.md) | [設計](design/editor-ui/README.md) |
| エフェクトのデータ構造 | 作品を保存し、別の作業環境でも編集を続けるための条件 | [仕様](spec/effect-data/README.md) | [設計](design/effect-data/README.md) |
| AIによる生成と編集 | AIに許可する操作と提案の扱い | [仕様](spec/ai-editing/README.md) | [設計](design/ai-editing/README.md) |
| GUIとレンダリングの技術選定 | 制作環境とプレビューに必要な技術要件、候補の比較 | [仕様](spec/gui-rendering/README.md) | [設計](design/gui-rendering/README.md) |
| ソフトウェアアーキテクチャ | Editor全体の独立性と機能間の責務 | [仕様](spec/architecture/README.md) | [設計](design/architecture/README.md) |

## 文書の置き方

- **仕様書**は `spec/<分野>/` に置き、利用者ができることや、期待する結果をどう確認するかを記載します。
- **設計書**は `design/<分野>/` に置き、仕様を満たす仕組みや技術選定の理由を記載します。
- 文書を追加したら、同じフォルダの `README.md` にタイトルと相対リンクを追加します。検討中の案には「案」と明記します。

例えば、タイムラインで時刻を指定したときの表示は「Editorの操作と画面構成」の仕様書に、指定時刻の粒の位置を求める方法は「エフェクトの表現範囲」の設計書に記載します。
