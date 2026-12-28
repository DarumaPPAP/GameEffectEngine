# ビルド・試験・レビュー

[開発規約](README.md) · [Windowsの開発基準](../design/gui-rendering/evaluation.md) · [ロードマップ](../roadmap.md)

## 現在実行できる試験

Windows x64、Visual Studio 2026、MSVC v145（14.52以降）、Windows SDK、VS 18ジェネレーターに対応したCMakeを使う。リポジトリ直下のPowerShellから次の手順で、外部GUI・描画依存のない技術試作だけを確認できる。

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

## 製品ビルドの規則

- 製品のルートCMakeLists.txtと製品テストはM1aで導入する。導入したPRで、このページに実行可能な製品用コマンドと期待するテスト名を追記する。試作用と製品用のビルドディレクトリを共有しない。
- 自前の各C++ターゲットに CXX_STANDARD 23、CXX_STANDARD_REQUIRED ON、CXX_EXTENSIONS OFF を指定。MSVCでは /utf-8 と /Zc:__cplusplus を指定する。インクルード先、リンク、コンパイル設定はターゲット単位とし、外部プロジェクトの設定を一括で変更しない。
- ツールチェーンを導入・更新した場合はCMake、ジェネレーター、ツールセット、コンパイラの完全な版と実際のコンパイル行を確認する。DebugとReleaseの両方で自前のコードに /std:c++23 または -std:c++23 が有効であること。previewやlatestを正式モードの代用にしない。差分ビルドで行が出なければ新しい出力先で確認する。
- 製品テストはCTestから実行できるようにする。テスト0件を成功扱いにしない。Releaseで無効になるassertだけで合否を判定しない。端末固有パス、認証情報、生成物をコミットしない。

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
2. 差分に対応する試験結果を確認する。提出前は未ステージとステージ済みをそれぞれ `git diff --check` と `git diff --cached --check` で確認し、新規ファイルも確認する。PR全体はベースとの比較でも検査する。
3. 指摘にはファイルと対象箇所、再現条件、実際の影響を示す。修正後は該当試験を再実行し、先頭コミットと結果を照合する。試作、コードの読解、実測を区別する。
4. PR本文に目的、対象範囲、影響する仕様、実行した試験と結果、未検証の理由を残す。マージ承認がある場合も未解決の重大な不具合や必須チェックの失敗を残したまま進めない。マージ後は対象ブランチの内容を照合する。
