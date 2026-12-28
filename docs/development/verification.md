# ビルド・試験・レビュー

[開発規約](README.md) · [Windowsの開発基準](../design/gui-rendering/evaluation.md) · [ロードマップ](../roadmap.md)

## 製品ビルドの規則

Windows x64、Visual Studio 2026、MSVC v145（Build Tools 14.52以降）、Windows SDKを使用する。製品本体はMSBuildで直接管理する。独立版CMakeは導入せず、製品用CMakeLists.txtを生成しない。外部ライブラリの構築にCMakeが必要な場合はVisual Studio同梱版を優先し、その手順を製品本体のビルド設定から分ける。

### M1aで導入する構成

| 管理対象 | 役割 |
| --- | --- |
| ルートの `.slnx` | Visual StudioとGitHub Actionsが同じソリューションを使用する。x64のDebugとReleaseを用意する |
| 各 `.vcxproj` | ソース、プロジェクト参照、固有のインクルード先とリンク先を管理する。[配置・依存規則](architecture.md)に従う |
| ルートの `Directory.Build.props` | 自前のC++プロジェクトに共通の正式C++23、`/utf-8`、`/Zc:__cplusplus` を設定する。外部プロジェクトやCのソースにC++専用設定を強制しない |

プロジェクト定義はGitで管理し、ビルド出力と個人設定は含めない。依存取得はFetchContentを前提とせず、[依存追加の規則](cpp.md)に沿ってクリーンな環境から再現できる手順を記録する。

### 製品の検証手順

1. M1aでソリューションと画面なしテストを追加し、このページに実際のビルドコマンド、テスト名と実行方法を追記する。現段階では下記の試作のみ実行可能。
2. WindowsでMSBuildからDebug・Releaseをそれぞれビルドする。ツールチェーン導入・更新時にはMSBuild、ツールセット、コンパイラの完全な版と各自前プロジェクトの実コンパイル行を記録する。設定の上書きに注意し、`/std:c++23` または `-std:c++23` が有効なことを確認する。previewやlatestで代用しない。
3. 各構成でテスト実行ファイルを直接起動し、失敗時には非ゼロの終了コードを返す。テスト0件を成功扱いにせず、Releaseで無効になるassertだけで判定しない。製品テストにCTestを要求しない。
4. 製品用GitHub Actionsでは同じ手順を実行し、ビルドまたはテストの失敗をジョブに反映する。既存の試作CIの成功とは区別する。

## M0限定の技術試作（製品開発の前提外）

以下のCMake・CTest手順は既存試作の再現用。Windows x64、Visual Studio 2026、MSVC v145（14.52以降）、Windows SDK、VS 18ジェネレーターに対応したCMakeを使う。同梱のcmakeとctestを利用できるリポジトリ直下のPowerShellから次の手順で、外部GUI・描画依存のない技術試作だけを確認できる。

```powershell
cmake --version
if ($LASTEXITCODE -ne 0) { throw "CMakeの確認に失敗" }
cmake -S validation/editor-stack -B build/probe-core -G "Visual Studio 18 2026" -A x64 -T v145 -DPROBE_GUI=OFF -DPROBE_RHI=OFF
if ($LASTEXITCODE -ne 0) { throw "CMake構成に失敗" }
foreach ($config in 'Debug', 'Release') {
    cmake --build build/probe-core --config $config --verbose
    if ($LASTEXITCODE -ne 0) { throw "ビルド失敗 $config" }
    ctest --test-dir build/probe-core -C $config --output-on-failure --no-tests=error
    if ($LASTEXITCODE -ne 0) { throw "テスト失敗 $config" }
}
```

各構成でheadlessが1件成功すれば、この試作の検査は完了する。確認できるのは1層の変更・履歴・ロック・メモリ上の値の往復まで。GUIとRHIは[試作の手順](../../validation/editor-stack/README.md)と[Windows CI](../../.github/workflows/editor-stack.yml)を参照する。CIは試作フォルダと当該ワークフローの変更時に動く。文書や製品コードだけのPRでは自動実行されない。

## 変更に応じたテスト

対象の受け入れ条件と既存試験を照合する。修正前の不具合を検出できる試験がなければ、該当する失敗条件を再現する小さな試験を追加する。後続段階の試験はその機能を扱う段階で行う。

| 変更 | 確認すること |
| --- | --- |
| 文書・規約 | リンク先、分野別Index、現行のコマンド・実装・決定との整合。例示と実測を区別する |
| 作品・保存 | [ヒット作例](../design/effect-data/hit.gee.json)の往復、ID解決、未知版・重複・循環・欠損、失敗時に元ファイルを維持。構造検査と意味検査を区別する |
| 編集・AI | 選択内外とロック、仮操作の取消、複数変更の一括拒否、承認とUndoの件数、版を進めた後の応答。固定提案と実モデルを区別する |
| シミュレーション | 同じ時刻への順再生・巻き戻し、誕生・消滅の境界、再読込後の再現性。比較条件は[参照試験](../design/effects/simulation.md)に従う |
| GUI・描画 | 変更した入力・描画経路をWindowsで確認。IME、DPI、表示先の再接続、合成順など関連する項目を選ぶ。初版判定は[8作例と3 API](../spec/gui-rendering/preview.md)で行う |
| 最適化 | 同一入力で出力を照合し、CPU評価・描画準備・GPU・メモリ・表示待ちのうち対象指標を変更前後で比較。機材と条件を記録する |

## PRレビュー

1. 対象ブランチの最新差分を読み、依頼と受け入れ条件を満たすかを確認する。無関係な変更、旧形式の破壊、ライブラリ型の流出、許可範囲外の更新を優先して探す。
   - 新規の名前はフォルダの責務、型とファイルの接頭辞の違い、変数のPascalCase、boolのb、出力引数のOut、単位と境界条件を確認する。既存の保存キーや外部契約が意図せず変わっていないか照合する。
   - 新規C++ではタブ幅4、改行した波括弧、英語の識別子、日本語の宣言・実装コメント、型の明記、constとoverride、ヘッダーの自己完結性を確認する。EditorConfigが自動調整しない項目も差分で確認する。
2. 差分に対応する試験結果を確認する。提出前は未ステージとステージ済みをそれぞれ `git diff --check` と `git diff --cached --check` で確認し、新規ファイルも確認する。PR全体はベースとの比較でも検査する。
3. 指摘にはファイルと対象箇所、再現条件、実際の影響を示す。修正後は該当試験を再実行し、先頭コミットと結果を照合する。試作、コードの読解、実測を区別する。
4. PR本文に目的、対象範囲、影響する仕様、実行した試験と結果、未検証の理由を残す。マージ承認がある場合も未解決の重大な不具合や必須チェックの失敗を残したまま進めない。マージ後は対象ブランチの内容を照合する。
