# ソースの配置と依存規則

[開発規約](README.md) · [編集処理の境界](../design/architecture/editor-application.md) · [状態の所有者](../design/architecture/boundaries.md)

## フォルダの命名

- 製品は `Source/<モジュール名>/`、テストは `Tests/<対象モジュール名>/` に置く。各階層はPascalCaseとし、UIやAIは略称を維持する。
- モジュール外に公開するヘッダーはPublic、内部ヘッダーと実装はPrivateへ置く。例は `Source/Core/Public/EffectDocument.h` と `Source/Core/Private/EffectDocument.cpp`。他モジュールのPrivateをインクルードしない。
- 責務が独立するときだけ階層を増やす。型の接尾辞だけでManagersやControllersに集約しない。既存の文書・試作のパス、MSBuildのプロジェクト識別子、外部依存の名前は維持する。

## 配置と依存先

以下は新しい実装を置く場所。列の「参照先」は自分から直接使用できる製品側の責務を表す。フォルダは最初の実装時に作り、空の階層や責務ごとのライブラリを先に増やさない。

| 配置 | 担当 | 参照先 |
| --- | --- | --- |
| Source/Core/ | 作品、安定ID、値と単位、作品としての整合条件 | 他の製品層に依存しない |
| Source/Persistence/ | JSONの入出力、素材パスの解決、置換保存 | core |
| Source/Editing/ | 操作対象、権限、差分の検査 | core |
| Source/Application/ | 開いている作品、選択、ロック、版、履歴、仮変更、確定と保存の調停 | core、editing、persistence |
| Source/Simulation/ | CPUでの指定時刻評価と描画用の値 | core |
| Source/Rendering/ | 描画、シェーダー、API固有の資源と同期 | 評価結果の型、coreの値型 |
| Source/Preview/ | 表示時刻、カメラ、評価から提示までの調停 | simulation、rendering、coreの値型 |
| Source/UI/ | パネル、入力、表示、GUI固有の座標変換 | application、プレビュー操作、表示に必要な値型 |
| Source/AI/ | 外部AIとの接続、提案の受渡し、結果の変換 | applicationが公開する操作と値型 |
| Source/Editor/ | 起動、実装の組合せ、ネイティブ表示先の受渡し | 必要な各層。各層から起動処理を呼ばない |
| Tests/ | 対象の責務と対応する試験。例は Tests/Persistence/ | 試験対象と必要な依存のみ |
| validation/ | 技術比較用の独立試作 | 製品から参照しない |

M1aではルートの `.slnx` と `Directory.Build.props` を起点に、Source/Core/ の `gee_core`、Source/Persistence/ の `gee_persistence`、Tests/ の画面なしテストをそれぞれ `.vcxproj` で管理する。製品間の参照はテストから必要なライブラリへ、gee_persistenceからgee_coreへ向ける。テスト専用の依存を製品にリンクしない。個人のビルド出力はbuild/またはout/に分離する。

M1bで gee_editing（Coreのみ）と gee_application（Core、Editing、Persistence）を追加した。固定提案ファイルはテスト内で既存の yyjson を使って読み取る。製品での利用は引き続き Persistence 内に限定する。

M1c の gee_simulation は Core だけに依存する。評価用データは変換時に値を引き取り、セッションの版や履歴とは独立する。変更後の入力の選択と再変換は呼出側が行う。[測定プログラム](../../Tests/Simulation/Benchmark.cpp)は専用の実行ファイルに分離した。

### 境界を確認する具体例

- **ファイルを開く**　persistenceが入力を一時的な作品に復元し、coreで参照や値の整合性を検査する。読込成功後に呼出側が作品を交換する。構文エラーの位置は入出力層、参照先のない親IDは作品の規則として扱う。
- **値を変える**　UIとAIはapplicationへ操作を渡す。editingは作品全体の制約をcoreと共有し、選択・ロック・版に基づいて差分を検査する。applicationだけが現在の作品と履歴を確定する。未採用の比較には別の評価入力を渡す。
- **パネルを外す**　UIが消えても履歴と作品は残る。GUI型を編集命令に入れず、描画APIのハンドルを作品に保存しない。表示先の接続は起動・接続部分で行い、描画側が同じ領域に対して一度だけ画面提示する。
- **外部AIを切断する**　接続に結び付く候補と権限を失効させる。AIから作品ファイルを直接更新させない。切断後も手動編集と保存が成立する。

公開ヘッダー、プロジェクト参照とリンク先、起動時に必要な初期化の3点から依存を確認する。core、persistence、editing、application、CPU評価はGUI・描画SDK・モデル接続なしで構成、ビルド、実行できること。QtとDiligentCoreの正式採用は[選定条件](../design/gui-rendering/evaluation.md)で判断する。

## データ指向の適用

1. **編集時**　参照は安定IDで表す。名前や行番号は表示用とする。形式版、変更版、接続の識別子を混同しない。作品と素材参照を正本とし、GPU用の配置をデザイナーに指定させない。
2. **評価時**　IDを密な添字へ解決し、構造変更と毎時刻の計算を分ける。共有形状・素材、発生時の初期値、毎回更新する位置・色を読む順に整理する。親の評価順と透明合成順を独立させる。
3. **描画時**　同種の要素を連続して読み、表示順を維持できる範囲でまとめる。レイヤーごとに描画呼出を固定したり、粒ごとにUI部品やGPU資源を生成したりしない。
4. **最適化時**　開始前に削減したい処理と測定方法を決める。同じ作品・シード・時刻列・解像度で変更前後の出力と負荷を比較する。配列分割、並列化、GPU移行は測定したボトルネックに合わせて選ぶ。

[時刻評価の規則](../design/effects/simulation.md)と[合成規則](../design/gui-rendering/frame.md)を照合する。実行時の配置を変更しても保存形式、AIの項目ID、巻き戻した時刻の評価結果が変わらないことを確認する。
