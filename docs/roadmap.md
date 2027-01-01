# Editor初版の実装順序と完了条件

[総合Index](README.md) · [初版の完成条件](editor.md) · [点検記録](audit.md)

最初に届けるのはWindows単体のEditor。制作、AIとの協働、保存・再編集を同じ作品上で成立させる。下表は実装順序の基準とする。番号は納期や進捗率を表さない。M1とM2は並行可能。後の段階は前提欄を満たしてから結合する。

| 段階 | 前提 | 実装する範囲 | 段階を終える証拠 |
| --- | --- | --- | --- |
| M0 技術試作 | C++23 | VS 2026、v145、試作用CMake。Qt、ImGui、DiligentCoreの検証を製品から隔離 | [PR #4](https://github.com/DarumaPPAP/GameEffectEngine/pull/4)で個別ビルドと部分試験成功。正式採用はM3で判断 |
| M1 編集の核 | M0の開発環境 | [作品と素材](design/effect-data/format.md)、ID、1層の読込、項目辞書、選択・ロック、差分、履歴、保存、誕生と寿命のCPU評価 | GUI・GPU・モデルなしで24→12→Undo→Redo、ファイル再読込、時刻別個数を照合。壊れた参照、置換失敗、版競合も試験 |
| M2 描画単体 | M0の開発環境 | [Windowsの表示先](design/gui-rendering/backends.md)で同じ四隅付き平面、色・重なり、共通シェーダー、[Compute と間接描画](design/gui-rendering/frame.md#m2-の-compute-と間接描画)を3 APIで試す | 各APIでデバイス生成、画面提示、寸法変更、終了、GPU生成の生存数による間接描画とCPU参照の照合を実機記録。失敗時はAPI・GPU・診断と再選択経路を残す |
| M3 1層の統合 | M1、M2 | Qt候補の標準配置、コントロール、タイムライン、独自部品との共存。ImGuiと同条件で比較 | 日本語入力、DPI、Dock再接続、保存・再起動、パネル交換後のUndo、配布条件を[採否条件](design/gui-rendering/evaluation.md)で確認。未達なら該当部分を再選定 |
| M4 最初の作品 | M3 | 01・02。複数層、基本図形、平面、合成、発生、キーとカーブ、2D・3D、素材・プリセット、ノード概要 | 空から手動制作し、保存・再起動後にリングを保護して火花だけ変更。固定提案で比較・破棄・競合を確認 |
| M5 AI操作 | M4。共通命令の試験はM1から可能 | [Editor内と外部AI](design/ai-editing/api.md)の接続、許可、実モデル、提案と失効 | 空作品への初案、01の部分編集、混在提案の拒否、再接続と無許可操作の拒否。AI切断中も手動制作を完遂 |
| M6 空間と継続 | M4 | 03〜06。親子・履歴・端点・帯・連続発生・停止・反復。対応項目を編集辞書にも登録 | [参照時刻](design/effects/simulation.md)で順再生とシークを比較。端点の追従、尾、寿命を照合 |
| M7 外部素材と立体 | M6 | 07・08。連番、マスク、溶解、静的メッシュ、素材移動・復旧 | 煙と火花の独立編集、球面、破片、素材欠損の復旧を再読込後も確認 |
| M8 初版判定 | M5、M7 | Windowsのゲームエンジンなし環境で回帰試験。依存物、配布と負荷を確認 | [8作例×3 API](spec/gui-rendering/preview.md)の全24セル、[独立性](spec/architecture/independence.md)、手動とAIの試験をすべて通す |

## UIのローカライズ

- **Windows先行版**で[表示言語の仕様](spec/editor-ui/localization.md)を基に[翻訳方式](design/editor-ui/localization.md)からUTF-8 JSONを選択。言語選択、設定の保持、フォント、翻訳データのCI検査を先行導入。M2の描画単体試験は並行できる。
- **M3** でIME、実機DPI、エラーの詳細な理由コードと表示を検証する。選択と履歴を維持した切替を確認する。M4以降の画面とAI操作にも同じ規則を適用する。
- **M8** で配布版を使い、両言語で制作・保存・再読込と切替試験を行う。翻訳の欠落、表示崩れ、言語による作品差を残さない。

## 最初の実装PRの分け方

1. **M1a**　[MSBuildの製品構成](development/verification.md)を導入する。形式版1の候補と[ヒット](design/effect-data/hit.gee.json)を読み、層IDを解決し、決定的な順序で保存する。未知版と不正入力を試す。GUIや描画ライブラリをリンクしない。
2. **M1b**　同じデータに編集差分、履歴、ロック、版の検査を追加し、[部分編集](design/ai-editing/halve.json)と同じ入力で手動経路と提案経路を照合する。
3. **M1c**　誕生、補間、寿命のCPU評価を追加し、0.30秒、0.66秒、0.70秒を試す。M2の平面表示には固定の描画入力を使い、M3で実データに置き換える。

### M1 の実装状況

M1a の作品入出力に、[M1b の共通編集](design/architecture/editor-application.md#m1b)と [M1c の時刻評価](design/effects/simulation.md#m1c) を接続した。画面なしでの [回帰・統合試験](development/verification.md) と [CPU 基準測定](development/m1-baseline.md) が対象。実際の AI 接続、GUI、描画、帯は各後続段階で検証する。

### M2 の実装状況

[描画単体試験](../validation/rendering/README.md)で3 APIの固定入力、Compute と間接描画、提示前の色、リサイズを確認する。ソフトウェア描画の CI と実機記録を分ける。[PR #16](https://github.com/DarumaPPAP/GameEffectEngine/pull/16) で実機の3 API と D3D11 再選択の計208件を照合し、CPU 転送と Compute を比較した。今回の M3 着手条件から RenderDoc 検証を外す。内部の同期・命令列は未確認。

[Editor の GPU プレビュー](../Source/Editor/README.md#gpu-プレビュー)は実作品の CPU 評価結果を選択した API で描画する。一般作品の Compute 化は別に扱う。

### M3 1層の統合

[PR #17](https://github.com/DarumaPPAP/GameEffectEngine/pull/17) では Qt Widgets と DiligentCore を制作環境に使用する。新規設定と旧 CPU 表示設定は D3D12。作品に独自 UI や描画 SDK の型を持ち込まない。手動での IME 候補位置、異なる倍率の物理モニター間移動、実機 Editor 操作をマージ条件から分離した。[比較と判定範囲](design/gui-rendering/evaluation.md#m3-の採用判断)に従い、実機未確認の項目は初版判定までに確認する。

1層を作成し、個数・スケール・色を変更して保存する。別プロセスで読み込み、値と同じ時刻・視点の画像を照合する。日本語入力イベント、変換中の操作、150% と 200% の起動倍率も自動試験に含める。


パネルの配置と開閉状態をユーザー設定で保持する。別プロセスでの復元、閉じたパネルに対する Undo、標準配置への復帰と Redo を Windows CI で確認する。

### M4 最初の作品の実装と確認範囲

[作例01・02の制作手順](../Source/Editor/README.md#m4-の制作手順)で、作品形式版1のまま複数層を編集する。画像は単一 PNG、提案は通信しない固定入力を使う。

[Windows Editor の試験](../Tests/Editor/Smoke.cpp)は空作品からの制作、終了後の再読込、リング保護、火花の比較・破棄・失効・採用と履歴、扇形と反復円弧、PNG の割当・再読込を別プロセスで照合する。物理 GPU 上での床面の向きと手動制作の確認は自動試験と分ける。

### M5 AI 操作の実装と確認範囲

[Editor からの依頼と外部 MCP の手順](../Source/Editor/README.md#m5-の-ai-提案)を参照。Editor は Qt Network を使い、ループバックの Chat Completions と同一ユーザー用の名前付きパイプから共通の提案処理に渡す。通常起動での待受は無効。作品形式版は 1 を維持する。

[Windows の接続試験](../Tests/Editor/ProposalTest.cpp)は別プロセスの stdio ブリッジ、権限、ロック対象を含む混在操作、失効、再接続、切断後の編集・保存を検査する。HTTP は固定応答による送受信の検査。実モデルでの初案と部分修正は別に、モデル名、依頼文、受理結果、採用前後と Undo の差分を記録する。固定応答だけで実モデルの生成成功とは判定しない。

### M6 空間と継続の実装と確認範囲

[作例03〜06の制作手順](../Source/Editor/README.md#m6-の制作手順)と[帯の評価](design/effects/simulation.md#m6-の帯)を参照。形式版1の経路・履歴・端点、親、発生周期、放出後の座標系を使う。発生方式の切替と経路点列の置換は手動操作に限定する。

Windows CI では参照時刻、巻き戻し、辞書と単位、編集の取り消しを検査する。Editor の `--smoke-test --spatial` と `--smoke-test --spatial-load` は4作例の描画、再シーク、UV 移動、個別変更、一括追加の取り消し、保存と再起動後の再読込を照合する。各 API の `--gpu` 試験では揺れを変更して取り消し、画像を比較する。物理 GPU の性能と見た目の評価は別途行う。

### M7 外部素材と立体の実装と確認範囲

[作例07・08の制作手順](../Source/Editor/README.md#m7-の制作手順)を参照。形式版1の画像シート、マスク、ノイズによる溶解、球・円柱・円錐、三角形の静的 OBJ を扱う。外部素材は作品を保存した後に個別に取り込み、共有時も割り当ては層単位で保持する。

Windows CI は作例を生成し、各 API の `--gpu --materials` で煙と火花の独立編集、コマ速度、マスク、球面 UV、破片の描画と素材復旧を検査する。保存後に作品フォルダを移動し、別プロセスで再読込して同一 API の画像を照合する。実機での見た目・負荷と全8作例の判定は別途行う。

## 判定と見直し

各段階で対象コミット、実行環境、入力、期待値、実際の結果、ログまたはキャプチャ、未達項目を残す。自動試験の成功と実機操作の結果を別に記録する。性能目標と既定APIの見直しはM3の基準計測とM6〜M7の高負荷作例から提案し、M8前に判断する。未検証を合格に繰り上げない。

Editor完成後に限り、Unity 6・URP・Windowsで[専用ランタイムとVFX Graph変換](design/architecture/boundaries.md)を比較する。Shurikenは使用しない。Unreal Engine・Godotはさらに後続。いずれも制作の正本と操作体系を変更しない。


### UI の先行確認

M1 の編集と時刻評価を使い、M2 完了前に [Windows Editor 先行版](../Source/Editor/README.md)で配置・入力・保存を確認する。Qt の依存を Editor ターゲットに限定し、M3 で簡易表示を廃止した。
