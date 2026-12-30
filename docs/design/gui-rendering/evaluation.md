# GUIと描画技術の選定

[総合Index](../../README.md) · [この分野の設計書一覧](README.md) · [対応する仕様](../../spec/gui-rendering/preview.md)

## 選定の前提

初版では既存GUIライブラリを使い、WindowsのプレビューでDirect3D 11・Direct3D 12・Vulkanをすべて扱う。比較するのはGUIと、3つのAPIの違いを吸収する描画基盤（RHI）の実装方法。[個別の試作結果](../../audit.md)と、下記の正式採用条件を分ける。[M2 固定入力の実機計測](https://github.com/DarumaPPAP/GameEffectEngine/pull/16)と Editor の実機性能は区別する。

## Windowsの開発基準

GameEffectEngine本体は **C++23** で開発する。Visual Studio 2026、MSVC v145（Build Tools 14.52以降）、MSBuildを使う。Windows向けの初版ではVisual Studioのプロジェクトを直接管理し、生成ツールの版や追加のPATH設定に製品ビルドを依存させない。[MSVCの正式な言語モード](https://learn.microsoft.com/en-us/cpp/overview/what-s-new-for-msvc?view=msvc-180)と[製品ビルドの確認手順](../../development/verification.md)に従う。

[技術試作](../../../validation/editor-stack/README.md)は再現用にCMake構成を維持する。GUIなしの編集テストと描画試作は分離する。[Editor](../../../Source/Editor/README.md#gpu-プレビュー) の通常構成で Qt と DiligentCore を接続する。

## M3 の採用判断

Windows 制作画面には Qt 6 Widgets、描画には DiligentCore を採用する。Dear ImGui は独立試作に留める。初版全体のリリース判定は M8 で行う。

| 対象 | 比較方法と判断 |
| --- | --- |
| 共通操作 | [試作](../../../validation/editor-stack/README.md)では同じ1層で 128 → 64、時刻84を保持し、サイズ20と色 ffcc55 に変更。各 GUI から別プロセスに保存値を引き渡す。ここでは OS 入力、描画速度、製品形式の互換性を比較しない。 |
| Qt | 既存の入力欄、ドック、翻訳、独自時間軸を同じ編集セッションへ接続済み。追加した試験では製品 JSON で個数64、X スケール0.125、赤0.25を復元し、D3D12 の画像を照合する。Qt の再配布物は [同梱物](../../../Source/Editor/README.md#同梱物) に記載。 |
| Dear ImGui | 独立試作では描画データまで生成する。制作画面で併用するには追加の入力経路、文字表示、描画先とフォーカス連携の実装が必要。現時点で導入する機能上の利点を確認できず、製品にはリンクしない。 |
| DiligentCore | 3 API で同じ描画側の実装とシェーダーを使用。Qt は表示先、ガイドと入力を担当する。外部 DLL の準備・告知が必要だが、現在の要件に対して API ごとの自作 RHI は不要。 |

旧 CPU プレビューを廃止し、[M2 の固定入力計測](https://github.com/DarumaPPAP/GameEffectEngine/pull/16)で完了待ちを含む時間が安定していた D3D12 を Windows の初期値とする。Vulkan との差を一般化しない。一般作品のシミュレーションは引き続き CPU で行う。

[PR #17 の CI](https://github.com/DarumaPPAP/GameEffectEngine/pull/17/checks)は Windows のソフトウェア描画で実施する。合成した変換中の Space・Enter・Esc、言語切替の保留と確定、D3D12 の倍率指定起動とドック再接続を検査する。実機の IME 候補位置・確定、倍率の違うモニター間のドラッグ追従、実 GPU での Editor 操作は未確認。初版の手動試験では英語表示で「火花」を入力し、候補位置と再生停止を確認してからウィンドウを別倍率へ移し、再描画、選択・時刻と Undo を照合する。

## 試作候補

最初に **Qt 6.12 WidgetsとDiligentCore** を試す。[Qt 6.12のWindows対応表](https://doc.qt.io/qt-6.12/windows.html)ではx64でMSVC 2026が対象に含まれる。ウィンドウと入力の実装量を抑えつつ、Qtを外しても同じエフェクトを描けるかを確かめる。Webモックアップは配置と操作の参照に使う。

## GUIの比較

| 候補 | 公開資料で確認できること | このEditorでの判断と試験 |
| --- | --- | --- |
| Qt 6 Widgets | [QMainWindow](https://doc.qt.io/qt-6/qmainwindow.html)はドックの分割とタブ化に対応。[埋め込みウィンドウ](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer)には前後関係の制約がある | パネル中心の画面を作る第一候補。日本語変換、フォーカス、ドッキング中のプレビュー、独自の時間軸を組み込んだときの操作を確認する |
| Dear ImGui | [dockingブランチ](https://github.com/ocornut/imgui/wiki/Docking)と[描画・入力バックエンド](https://github.com/ocornut/imgui/blob/master/docs/BACKENDS.md)がある。[公式README](https://github.com/ocornut/imgui)は国際化やアクセシビリティの制約を明記 | 同じ数値入力と時間軸を作り、文字変換・候補位置・キー操作、独自部品への移行量を比較する。日本語の可否は実機で判定する |

移行コストを調べる際は、UIをビルド対象から外した構成も検査する。作品、履歴、保存、時刻評価のいずれかにGUI型が残る場合は境界を修正する。独自パネルの実装量に加え、既存ライブラリを取り外す際に書き換えた箇所を記録する。初版で2種類のGUIを出荷する計画はない。

## 描画基盤の比較

| 候補 | 適用方法 | 判断を変える条件 |
| --- | --- | --- |
| DiligentCore | [Diligent EngineのCore](https://github.com/DiligentGraphics/DiligentEngine)が3つのバックエンドを提供。[DiligentCore](https://github.com/DiligentGraphics/DiligentCore)のWindows表示先とHLSL入力で試す | 必須の描画が欠ける、ウィンドウの再接続が成立しない、または必要なAPI固有処理を吸収できない場合は原因を分けて再評価する |
| 独自RHI | 必要な描画、資源管理、同期、画面提示を3つのAPIごとに実装する案 | 既存基盤で解消できない制約があり、3実装の保守を引き受ける理由が示せた場合に検討する |
| QtのQRhi | [QRhiWidget](https://doc.qt.io/qt-6/qrhiwidget.html)は描画をWidgetに合成できる。関連するQRhiクラスには互換性保証の制約がある | Qtと一緒に描画実装まで交換する負担があるため、描画側をQtから独立させたい今回は優先度を下げる |

**接続の試作案**　Qt側でプレビュー専用のネイティブ表示先を用意し、Windowsのウィンドウハンドルを接続部分でDiligentCoreに渡す。3つのAPIとも同じ領域の画面提示は描画側に任せる。Qtによる別のスワップチェーンやVulkanサーフェスを同じ表示先に作らない。自動試験では作品を開き、粒数を変えた後と Undo 後の画像を同一 API 内で比較する。埋め込み時には[表示先の寿命と重なり](backends.md)を検証する。

**採用前の確認**　候補ごとに実際に使用したバージョン、対象モジュール、配布する依存物、ライセンスと必要な表示を記録する。[Qtのライセンス](https://doc.qt.io/qt-6/licensing.html)は配布方法と使用モジュールを決めてから確認する。リポジトリの公開だけで配布条件を満たすとは判断しない。

## 試作の順序と採否

1. **編集の独立性**　[画面なしの編集試験](../architecture/editor-application.md)で値と履歴を検査する。
2. **描画の独立性**　最小のWindows表示先で同じテクスチャ付き平面を3つのAPIで表示し、次にGUI内へ接続する。単体で失敗する場合は描画基盤、埋め込んだときだけ失敗する場合は接続部分から調べる。
3. **GUI比較**　同じ1レイヤーで以下の操作を比較する。描画条件を固定し、GUIとRHIを同時に変更しない。
4. **判定**　3つのAPIで表示と再接続ができ、編集の独立性、日本語入力、保存・再読込、配布条件を満たした候補の中で、初期実装量とUIの交換範囲を比較する。未確認項目は保留する。初版の合否は別途8作例で判定する。

### GUI比較で行う操作

1. 1レイヤーを作成し、色とサイズを調整して保存する。再起動後に同じ値と表示を復元する。
2. [標準画面](../editor-ui/workspace.md)の選択、数値入力、タイムライン、プレビューを接続する。日本語入力、表示倍率変更、パネルのサイズ変更、ドラッグ中の追従を確認する。
3. 同じ素材、時刻、視点で[プレビューの条件](../../spec/gui-rendering/preview.md)を照合する。実装量、外部依存、配布条件、保守の負担も併記して候補を比較する。

## 性能試験案

| 変える条件 | 固定する条件 | 切り分けたい負荷 |
| --- | --- | --- |
| 発生源の数 | 総粒数、素材、表示面積 | 発生源ごとのCPU処理、描画準備 |
| 透明画像の重なり | 粒数、発生源、解像度、素材 | 重ね描きによるGPU時間の変化 |
| 順再生と時刻の往復 | 同じ軌跡、乱数条件、移動経路 | 履歴の再評価による待ち時間とメモリ |

各条件でCPU時間、GPU時間、使用メモリ、時刻指定から表示までの待ち時間を記録する。OS、CPU、GPU、解像度、ビルド条件も残す。性能目標値は試作の測定後に判断する。[参考資料10・13](../effects/evaluation.md)は試験項目の選定に使い、本製品の実測値とは区別する。
