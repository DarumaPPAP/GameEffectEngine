# Windows Editor 技術検証

[選定条件](../../docs/design/gui-rendering/evaluation.md) · [依存バージョンとCI手順](../../.github/workflows/editor-stack.yml)

製品にリンクしない独立した試作。VS 2026 v145、MSVC 14.52以降、CMakeのVS 18ジェネレーター、Windows SDK、ATLを使用する。リポジトリ直下でCIと同じ位置に依存を配置し、QtのbinをPATH、インストール先をCMAKE_PREFIX_PATHに設定する。

```powershell
cmake -S validation/editor-stack -B build -G "Visual Studio 18 2026" -A x64 -T v145 -DPROBE_GUI=ON -DPROBE_RHI=ON
cmake --build build --config Release --parallel 3
ctest --test-dir build -C Release --output-on-failure
```

CIはGUIとRHIを別々にDebugとReleaseで検査する。両オプションを省略すると外部依存なしで編集部分だけ試せる。

| 対象 | 自動試験 | この試験で保証しないこと |
| --- | --- | --- |
| headless | 1層の個数変更、履歴1件の復元と再適用、ロック、サイズと色を含むメモリ上の文字列往復 | 実ファイル、再起動、複数操作の履歴 |
| Qt Base 6.12.1 | WidgetsのDock移動、ボタンから数値変更、スライダー値、画面破棄後の編集 | IME、実表示、DPI移動 |
| Dear ImGui 1.93.1 docking | 合成マウス入力、描画データ生成、Context破棄後の編集 | OS入力、フォント、GPU描画 |
| DiligentCore | D3D11、D3D12、Vulkanの静的リンクとFactory取得 | デバイス、画面提示、性能 |

実機では build/Release/rhi_probe.exe に D3D11、D3D12、Vulkan を個別に渡す。終了値0は指定したデバイスと即時コンテキストの生成成功。引数なしの成功と区別する。

GUI の試験では半減後の履歴を複製して操作を検査し、元のセッションでサイズと色をボタンから変更する。各 GUI の保存ファイルは作業ディレクトリ内で分け、CTest の restore 試験で別プロセスから読み戻す。形式は試作専用。製品の JSON と画像の照合は Editor 側で行う。

## 採用判断

Qtを制作画面の第一候補とする。パネル移動と数値編集を標準部品で試せる。ImGuiは比較用に限定し、初期製品で2系統の入力やフォーカス管理を抱えない。編集データにはどちらの型も持たせない。DiligentCoreは3 API用の第一候補。M3 の判断と実機で残る確認は[選定記録](../../docs/design/gui-rendering/evaluation.md#m3-の採用判断)を参照。以下は試作時の比較項目。

- 同じテクスチャ付き平面を各APIで単独表示し、次にQt内で表示。Dock移動、サイズ変更、表示先再生成後の復帰と重なりを記録する。
- 両GUIで日本語変換と確定、倍率変更、ドラッグ追従、色とサイズの編集、保存と再起動後の復元を同一条件で比較する。
- [Qt](https://doc.qt.io/qt-6/licensing.html)のCore、Gui、Widgets、プラットフォームプラグインの配布方式と許諾条件を確認する。[ImGui](https://github.com/ocornut/imgui/blob/144727fad6ded3055d388dadc4072c9c25ee1891/LICENSE.txt)はMIT、[DiligentCore](https://github.com/DiligentGraphics/DiligentCore/tree/1c36f1a32231c13ca4020b4caff2d7188c5813bc)はApache-2.0。最終バイナリの推移依存と同梱表記も別途確認する。この試作の CI ではバイナリ配布は行わない。
