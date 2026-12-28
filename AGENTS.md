# GameEffectEngine の作業手順

Windows向けの独立したエフェクト制作Editorを先に完成させる。デザイナーとAIが同じ作品を同じ編集規則で扱い、ゲームエンジンを替えても制作手順を維持できることを優先する。

## 着手前

1. 依頼の範囲、対象ブランチ、作業ツリーの既存差分を確認する。利用者の未確定の変更を巻き戻さない。調査・レビューのみの依頼ではファイルを変更しない。
2. [初版の完成条件](docs/editor.md)と[ロードマップ](docs/roadmap.md)で対象段階を特定し、[分野別Index](docs/README.md)から該当仕様・設計と関連する実装・テストを読む。受け入れ条件と今回変更しない挙動を明らかにする。
3. 仕様は利用者に保証する結果、設計案は検証する候補として扱う。既存の決定と依頼の矛盾、保存互換性を壊す変更、重要な未決事項があれば影響を示して判断を求める。作例の数値を製品の上限にしない。

## 作業別の規約

| 作業 | 着手時に参照する文書 |
| --- | --- |
| C++の実装・改修 | [C++規約](docs/development/cpp.md)と[配置・依存規則](docs/development/architecture.md) |
| 保存と読込（M1a） | [保存条件](docs/spec/effect-data/document.md)、[形式案](docs/design/effect-data/format.md)、[開始手順](docs/development/README.md) |
| 画面・入力 | [標準画面](docs/design/editor-ui/workspace.md)、[操作と確定規則](docs/spec/editor-ui/operations.md) |
| 手動・AI編集 | [編集処理](docs/design/architecture/editor-application.md)、[提案の検証](docs/design/ai-editing/validation.md)、[外部AIの操作API案](docs/design/ai-editing/api.md) |
| 時刻評価・描画 | [評価](docs/design/effects/simulation.md)、[描画](docs/design/gui-rendering/frame.md)、[表示先](docs/design/gui-rendering/backends.md) |
| ビルド・試験・レビュー | [検証手順とレビュー項目](docs/development/verification.md) |
| 文書・仕様変更 | [文書の置き方](docs/README.md)。同じ分野のIndexと対応する仕様・設計・例の整合を確認する |

## 実装で守る境界

- Windows製品はVisual Studio 2026とMSBuildで直接管理する。M1aでは .slnx、.vcxproj、Directory.Build.props を使う。独立版CMakeの導入や製品用CMakeLists.txtの生成は行わない。既存の技術試作は別扱いとする。
- Source/ と Tests/ の新規C++は[本製品版のEpic規約](docs/development/cpp.md)に従う。識別子は米国英語、コードコメント・開発文書・報告は日本語とする。既存試作の書式を製品に持ち込まない。
- C++23を使用する。編集・保存・CPU評価をGUI、GPU、AIサービス、ゲームエンジンのない環境で試験できるようにする。
- 手動操作とAI提案の検証・確定経路を共有する。未採用の提案やドラッグ中の仮値を保存しない。製品のAIに対する権限と開発作業の権限を混同しない。
- 技術試作は validation/ 配下に隔離する。[GUIと描画基盤の試作](validation/editor-stack/README.md)を製品から参照せず、試作の成功をライブラリの正式採用や実機描画の証拠にしない。
- 要求に必要な範囲だけを変更する。後続段階の機能、汎用ラッパー、無関係な命名変更・一括整形を加えない。外部依存の追加は必要性と影響を説明する。

## 提出前

差分と受け入れ条件を照合し、変更に対応する検証を実行する。日本語で変更点、実行したコマンドと結果、未検証項目と理由を報告する。レビューでは再現条件、影響、該当箇所を重大度順に示す。マージは対象が明示的に承認された場合に限り、レビュー済みの先頭コミットと検証結果を確認して行う。
