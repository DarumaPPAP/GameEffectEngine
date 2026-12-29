# M2 描画単体試験

[ロードマップ](../../docs/roadmap.md) · [合格条件](../../docs/design/gui-rendering/frame.md) · [Windows CI](../../.github/workflows/rendering.yml)

Windows x64 の固定入力で、D3D11・D3D12・Vulkan に同じ HLSL を渡す。製品 Editor の起動、既定の3D表示、作品ファイルに影響しない。各 API はプロセス起動時に選択し、失敗しても他の API に自動変更しない。

## 実機での再現

VS 2026 の Developer PowerShell で、新しい作業コピーのルートから実行する。v145、Windows SDK、ATL、Git、VS 同梱の CMake を使用。CMake の対象は外部の DiligentCore DLL のみ。製品と試験本体は MSBuild でビルドする。既に依存がある場合は別の作業コピーを使い、既存の変更を保持する。

```powershell
$dep = "validation/editor-stack/deps/DiligentCore"
git clone --no-checkout https://github.com/DiligentGraphics/DiligentCore.git $dep
git -C $dep checkout --detach 1c36f1a32231c13ca4020b4caff2d7188c5813bc
git -C $dep submodule update --init --recursive
cmake -S validation/rendering/engines -B build/sdk -G "Visual Studio 18 2026" -A x64 -T v145
cmake --build build/sdk --config Release --parallel 4
New-Item build/engines -ItemType Directory -Force
Get-ChildItem build/sdk -Recurse -Filter 'GraphicsEngine*_64r.dll' | Copy-Item -Destination build/engines
msbuild validation/rendering/Rendering.vcxproj /m /p:Configuration=Release /p:Platform=x64
git rev-parse HEAD
Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion
Push-Location build/rendering
foreach ($api in 'D3D11','D3D12','Vulkan','D3D11') {
    ./Rendering.exe $api | Tee-Object -FilePath "$api.log" -Append
    "$api exit=$LASTEXITCODE"
}
Pop-Location
```

既定ではソフトウェア描画を拒否する。終了値は 0 が一致、1 が起動引数・ウィンドウ、2 がローダー、3 がデバイス・表示先・間接描画の非対応、4 が実機条件外、5 が寸法変更、6 が照合または資源作成の失敗。再選択は引数を替えて再起動する。CI では `--allow-software` を指定し、Vulkan ではランナーにある SwiftShader を優先する。CI の判定を実機欄に転記しない。

## 検査する内容

- 320×192 とリサイズ後の 256×160 で、平面の四隅、赤と青を半透明で重ねる通常・加算合成、深度 0.5 の通過と棄却を確認する。深度試験は専用パスだけに適用する。線形 RGBA32F と提示直前の sRGB 8 bit を別々に照合する。検査色の sRGB 値は丸め差 1 まで許容する。
- 1層 m、周期0、平面領域 1.6×1.2 m、上向き 0.5 m/s、World の一括発生に限定する。固定寿命 0.40 秒、seed 42 の 0・24・1,000・100,000 候補に対し、0.29 → 0.30 → 0.66 → 0.70 → 0.30 秒で 0 → 全数 → 全数 → 0 → 全数。24候補は誕生・消滅の各1 ns前も検査する。寿命 0.25〜0.50 秒、seed 12345 の10万候補は 0.675 秒で 50,058 件。100,001 候補では超過を報告し、部分描画しない。容量は試験用。
- 256 候補単位で生存数を求め、最大391群の先頭位置と描画引数を計算し、生存粒を通番順に格納する。グループ内の累積和で書込先を確定する。描画前の CPU 読み戻しはない。2粒を同位置に重ねて順序を色でも確認し、直後に0件を再試験する。
- 間接描画発行後に限り、M1 の FSimulation と照合する。引数・通番・誕生時刻は完全一致、全生存粒の XY・色・不透明度は絶対誤差 1e−6 以内。描画は先頭粒の中心付近を検査し、空の場合は全画素の黒を検査する。

## データ配置

| バッファ | 先頭からの位置と幅 |
| --- | --- |
| CPU → GPU の共有値 | 48 B。0〜31 は候補数・時刻 ns・発生 ns・寿命 ns・seed・容量・可変寿命・群数の各 uint32、32〜47 は float4 色 |
| 群の件数と先頭 | 各 391 × 4 B |
| 生存粒 | 32 B/件。0 に float2 位置、8 に uint32 通番、12 に uint32 誕生 ns、16 に float4 色 |
| 描画引数 | 32 B 確保。0 から頂点数4・生存数・始点0・開始インスタンス0、16 に超過フラグ。各 uint32 |
| 検証専用 | 引数32 B ＋ 生存数 × 32 B、線形画素16 B/px と提示画素4 B/px。行間の余白は除く |

## 実機判定に残す記録

コミット、Windows、GPU、ドライバー、API、ログ、API 再選択後の結果、キャプチャを揃える。計算書込みから頂点読取りと間接引数読取りへの遷移、単一の間接描画、提示を確認する。画像の読み戻しと完了待ちを含む本試験の実行時間はフレーム性能に使えない。CPU 経路との負荷比較は[計測条件](../../docs/design/gui-rendering/frame.md#合格条件と計測)に従い別途行う。
