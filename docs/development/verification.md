# ビルド・試験・レビュー

[開発規約](README.md) · [Windowsの開発基準](../design/gui-rendering/evaluation.md) · [ロードマップ](../roadmap.md)

## 製品ビルドの規則

Windows x64、Visual Studio 2026、MSVC v145（Build Tools 14.52以降）、Windows SDKを使用する。製品本体はMSBuildで直接管理する。独立版CMakeは導入せず、製品用CMakeLists.txtを生成しない。外部ライブラリの構築にCMakeが必要な場合はVisual Studio同梱版を優先し、その手順を製品本体のビルド設定から分ける。

### 製品の構成

| 管理対象 | 役割 |
| --- | --- |
| ルートの `.slnx` | Visual StudioとGitHub Actionsが同じソリューションを使用する。x64のDebugとReleaseを用意する |
| 各 `.vcxproj` | ソース、プロジェクト参照、固有のインクルード先とリンク先を管理する。[配置・依存規則](architecture.md)に従う |
| ルートの `Directory.Build.props` | 自前のC++プロジェクトに共通の正式C++23、`/utf-8`、`/Zc:__cplusplus` を設定する。外部プロジェクトやCのソースにC++専用設定を強制しない |

プロジェクト定義はGitで管理し、ビルド出力と個人設定は含めない。依存取得はFetchContentを前提とせず、[依存追加の規則](cpp.md)に沿ってクリーンな環境から再現できる手順を記録する。

### 製品の検証手順

1. リポジトリのルートで下記を実行する。[製品CI](../../.github/workflows/product-windows.yml)も同じソリューションと作例を使う。出力は `build/bin/<Platform>/<Configuration>/<Project>/`、中間ファイルは同じ構成の `build/obj/` に分離する。
2. WindowsでMSBuildからDebug・Releaseをそれぞれビルドする。ツールチェーン導入・更新時にはMSBuild、ツールセット、コンパイラの完全な版と各自前プロジェクトの実コンパイル行を記録する。設定の上書きに注意し、`/std:c++23` または `-std:c++23` が有効なことを確認する。previewやlatestで代用しない。
3. 各構成でテスト実行ファイルを直接起動し、失敗時には非ゼロの終了コードを返す。テスト0件を成功扱いにせず、Releaseで無効になるassertだけで判定しない。製品テストにCTestを要求しない。
4. 製品用GitHub Actionsでは同じ手順を実行し、ビルドまたはテストの失敗をジョブに反映する。既存の試作CIの成功とは区別する。

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (!$msbuild) { throw 'VS 2026のMSBuildが見つかりません' }
& $msbuild -version
New-Item -ItemType Directory -Force build | Out-Null
foreach ($config in 'Debug','Release') {
    & $msbuild GameEffectEngine.slnx /m /t:Rebuild /p:Platform=x64 /p:Configuration=$config /v:detailed *> "build/product-$config.log"
    if ($LASTEXITCODE) { throw "ビルド失敗 $config" }
    Select-String -Path "build/product-$config.log" -Pattern 'CL\.exe /c '
    & ".\build\bin\x64\$config\gee_tests\gee_tests.exe"
    if ($LASTEXITCODE) { throw "試験失敗 $config" }
}
```

ローカルのSDKを明示するときはMSBuildに `/p:WindowsTargetPlatformVersion=10.0.26100.0` を渡す。yyjson.c の行は `/TC` で、C++規格と `/Zc:__cplusplus` は含めない。

| 主な試験名 | 判定 |
| --- | --- |
| Core.DuplicateNamesAfterReorder、Core.MixedRibbonParentCycle、Core.DeepCycle | 表示名・順序に依存せず、親と帯をまたぐ循環も拒否 |
| IO.HitRoundTrip、IO.Deterministic、IO.NumbersAndOrdering | 火花だけを24から12に変更し、再読込した作品と再保存したバイト列を照合 |
| IO.EscapedDuplicate、IO.Version、IO.UnknownField | デコード後の重複、未知版、未対応項目を拒否 |
| Assets.RelocateAndReplace、Assets.Missing、Assets.Recovery | 共有素材の片側の変更、フォルダ移動、欠損の警告と復旧 |
| Save.LockedDestination、Save.SameSizeAndTimestampConflict、Save.ExternalDeletion | 置換失敗、同じサイズ・日時の外部変更、削除で上書きを止める |
| Assets.RejectNewMissingPreservesBytes、Assets.AddWhileExistingMissing | 登録済みの欠損と新規素材の欠損を区別し、拒否時は原文を維持 |
| Core.NegativeStart、Core.EqualTimes、Core.ZeroPeriod | 時刻のエラー位置と理由が違反項目に対応する |

M1b は同じ実行ファイルで [hit.gee.json](../design/effect-data/hit.gee.json) と [halve.json](../design/ai-editing/halve.json) を使用する。Edit.* で手動と固定提案の一致、一括拒否、保存済み位置と分岐、100回の仮変更、複製・参照、キー・素材、失効を確認する。置換境界専用の実行ファイルでは従来の Core と Persistence の試験だけを行う。

置換境界の追加試験は製品CIのDebugジョブ末尾の手順を使う。Debugのビルド後に、リポジトリ直下のx64開発者コマンドプロンプトで `mkdir build\boundary` 以降を実行する（作成済みならmkdirは省略）。試験用に `WindowsFileReplacement.cpp` だけに `/FIReplacementBoundary.h` を適用する。最終照合直後の外部書込みと、置換直後の退避版の読み取り専用化には実際の ReplaceFileW を使う。エラー1177は旧版の移動と戻り値だけを模擬する。

### M1c の評価と結合

通常の gee_tests で Sim.* と Integration.* を実行する。ヒットの5時刻、固定乱数、キー境界、周期をまたぐ生存、抵抗、親の追従、メモリ予算不足、編集から再読込までを検査する。個数・ID・順序は完全一致。連続値の参照値には絶対・相対各 1e−6 の大きい方を使う。同一計算を繰り返す試験は完全一致も確認する。

両構成で出力を照合する場合は、ビルド後に以下を実行する。ヒットの0秒と5時刻、計79要素の全出力を17桁で比較する。同一端末上の追加検査であり、異機種間のビット一致は保証しない。

```powershell
foreach ($config in 'Debug','Release') {
    & ".\build\bin\x64\$config\gee_tests\gee_tests.exe" --reference
    if ($LASTEXITCODE) { throw "試験失敗 $config" }
    Copy-Item build/Reference.txt "build/Reference-$config.txt" -Force
}
if ((Get-FileHash build/Reference-Debug.txt).Hash -ne (Get-FileHash build/Reference-Release.txt).Hash) {
    throw '評価結果を時刻・ID・通番ごとに確認してください'
}
```

[専用計測のビルドと実測](m1-baseline.md)には通常の Release ライブラリを使う。

### 形式版1の対応範囲

層、発生、運動、形状・帯、表面、素材参照、キーと制御点を型付きで復元する。構造と作品の意味を別々に検査する。整数項目は符号なし32ビットの整数表記で受け取る。素材は作品と同じディレクトリの `assets/` に用意する。再解析ポイントを経由する素材参照は拒否する。入出力の検査対象に画像の寸法、OBJの内容、補間・再生結果は含めない。

[LoadDocument と SaveDocument](../../Source/Persistence/Public/DocumentIO.h) は作品と別に保存元の絶対パス、原文、検証済みの素材相対パスを保持する。新規保存は素材が揃い、保存先が存在しない場合だけ許す。上書き時には直近の成功結果の Snapshot をそのまま渡す。登録済みの欠損素材は参照を残し、警告を返す。追加した素材が欠損している場合は上書きも拒否する。

同じフォルダの一時ファイルを再読込し、出力バイトと作品を照合する。置換直前に旧JSONの全バイトを比較し、不一致なら `Conflict` で中止する。比較から置換までの排他は保証できないため、[ReplaceFileW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-replacefilew) が退避した版も比較する。一致した場合だけ同じハンドルで削除を要求する。

次の3件ではエラーの Location に保存先と同じフォルダの退避名を返す。自動復元や再試行をせず、本体と退避先を確認し、必要な版を別名にコピーして再読込する。素材群を含む原子的な保存や電源断時の復旧は保証しない。

| エラー | 本体と旧版 |
| --- | --- |
| OriginalMovedToBackup | 置換失敗（1177）。旧版は退避先に移動済みで、本体名に新版はない |
| ConflictAfterReplacement | 本体は更新済み。退避版が不一致または確認不能で、削除しない |
| BackupCleanup | 本体は更新済み。退避版は一致したが削除に失敗 |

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
| 表示言語 | [切替試験](../spec/editor-ui/localization.md)で日本語と英語、IME、狭いパネル、高DPI、作品・履歴・提案の維持を確認する |
| 最適化 | 同一入力で出力を照合し、CPU評価・描画準備・GPU・メモリ・表示待ちのうち対象指標を変更前後で比較。機材と条件を記録する |

### 翻訳データの検査（Windows先行版）

リポジトリ直下で `python Tests/Editor/CheckLocalization.py` を実行する。M2 rendering から呼び出す Windows Editor Preview でもビルド前に実行する。

- CIでは画面から参照するキーと両言語のリソースを照合する。キーの重複、欠落、空の訳文、置換引数の不足・余分・型違いを失敗にし、言語と対象キーを示す。重複は読み込み時に上書きされる前に検出する。
- 順序の異なる同じ引数は許容する。正常な対訳に加え、キー欠落・重複・引数不一致を意図的に含む試験で検査自体を確認する。
- 実行時の代替表示は欠落させた試験用リソースで確認する。CIの合否と、Windowsの配布版で確認した書体・表示幅・操作結果を分けて記録する。

## PRレビュー

1. 対象ブランチの最新差分を読み、依頼と受け入れ条件を満たすかを確認する。無関係な変更、旧形式の破壊、ライブラリ型の流出、許可範囲外の更新を優先して探す。
   - 新規の名前はフォルダの責務、型とファイルの接頭辞の違い、変数のPascalCase、boolのb、出力引数のOut、単位と境界条件を確認する。既存の保存キーや外部契約が意図せず変わっていないか照合する。
   - 新規C++ではタブ幅4、改行した波括弧、英語の識別子、日本語の宣言・実装コメント、型の明記、constとoverride、ヘッダーの自己完結性を確認する。EditorConfigが自動調整しない項目も差分で確認する。
2. 差分に対応する試験結果を確認する。提出前は未ステージとステージ済みをそれぞれ `git diff --check` と `git diff --cached --check` で確認し、新規ファイルも確認する。PR全体はベースとの比較でも検査する。
3. 指摘にはファイルと対象箇所、再現条件、実際の影響を示す。修正後は該当試験を再実行し、先頭コミットと結果を照合する。試作、コードの読解、実測を区別する。
4. PR本文に目的、対象範囲、影響する仕様、実行した試験と結果、未検証の理由を残す。マージ承認がある場合も未解決の重大な不具合や必須チェックの失敗を残したまま進めない。マージ後は対象ブランチの内容を照合する。
