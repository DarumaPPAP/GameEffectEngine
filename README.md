# GameEffectEngine

ゲームエンジンを問わず、デザイナーとAIが同じ制作データを編集できる独立型のゲームエフェクト制作ツール。

プロジェクトが変わっても、デザイナーは使い慣れた画面でエフェクトを作り、調整を続けられます。ゲームエンジンごとのデータ変換や描画設定はツールと連携機能が引き受ける設計です。

**Windows向けEditorの作品読込・保存（M1a）、[編集セッション（M1b）](docs/design/architecture/editor-application.md#m1b)、[指定時刻の CPU 評価（M1c）](docs/design/effects/simulation.md#m1c)を実装しています。** Visual Studio 2026で [GameEffectEngine.slnx](GameEffectEngine.slnx) を開き、x64のDebugまたはReleaseでビルドできます。[画面なしのテスト手順](docs/development/verification.md)で動作を確認できます。[Release の基準測定](docs/development/m1-baseline.md)も記録しました。[Windows Editor先行版](Source/Editor/README.md)では D3D11・D3D12・Vulkan で作品を表示します。Actions の M2 rendering から GameEffectEngine-Windows-x64 を取得し、全展開して起動してください。

[仕様書・設計書 Index](docs/README.md) · [Editorの初版仕様と完成条件](docs/editor.md) · [画面設計](docs/design/editor-ui/workspace.md) · [表現範囲と8つの作例](docs/spec/effects/scope.md)

![GameEffectEngine Editorの標準画面。中央に魔法陣、下部に7層のタイムライン、右に選択中の粒子の設定とAI提案](docs/design/editor-ui/workspace.svg)

*Webモックアップを基にした配置図。レイヤーとタイムラインを中心に制作し、必要に応じてカーブやノードの概要を開きます。*

## 最初に目指す制作体験

1. 空の作品に閃光、リング、火花を重ね、3Dプレビューを見ながら発生時刻や動きを調整する。
2. リングを固定して「火花だけ半分に減らして」とAIに依頼する。
3. 同じ時刻で変更前後を見比べ、気に入った変更を採用する。手動でも調整できる。
4. 保存した作品を開き直し、前回の続きから編集する。

この一連の作業を、ゲームエンジンをインストールしていないPCでも完結できることが目標です。

## Editorの設計方針

初版では既存のGUIライブラリを使い、タイムラインなどを後から独自UIに置き換えられるようにします。[手動操作とAIで共有する編集処理](docs/design/architecture/editor-application.md)は、画面を開かずに検証できる構成を目指します。

Windows版のプレビューは[Direct3D 11・Direct3D 12・Vulkan](docs/design/gui-rendering/backends.md)を対象とします。既定は D3D12 です。実機で照合したのは描画単体試験です。[Editor の検証範囲](docs/design/gui-rendering/evaluation.md#m3-の採用判断)も確認してください。

## 開発の順序

[開発規約と試験手順](docs/development/README.md) · [AGENTS.md](AGENTS.md)

| 段階 | 目標 |
| --- | --- |
| 1. 独立Editor | 手動制作、3Dプレビュー、保存と再編集、AIによる生成・部分編集を完成させる |
| 2. ゲーム内での再生 | Unity 6・URP・Windowsで最初の連携を検証する |
| 3. 対応先の拡張 | Unreal EngineやGodotでも同じ作品と制作手順を利用できるか検証する |

制作データの正本は一貫してEditor側に置きます。各エンジンへの対応状況や採用する再生方式は、検証後に記載します。
