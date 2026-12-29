# GameEffectEngine Editor 先行版

Windows x64。ZIP を空のフォルダへ全展開し、GameEffectEngine.exe を起動する。DLL、platforms、Localization は同じ配置を維持する。SolarBurst.gee.json が必要なのは「サンプルを開く」を使うときだけ。署名なしの開発用ビルド。

- 環境設定 → 表示言語 / Language から日本語と English を切り替える。英語画面では Preferences → Language / 表示言語。設定は Windows のユーザーごとに保存する。レイヤー名は作品のデータなので翻訳しない。
- 起動時は作品を読み込まない。新規プロジェクト（Ctrl+N）で名前、幅、高さ、fps、長さ、乱数シードを入力し、「作成」でレイヤー0件、再生位置0から始める。初期値は1920×1080、60fps、5秒、シード0。最初の保存時に保存先を指定する。
- 開く（Ctrl+O）または最近使用したプロジェクトから既存作品を開く。開いた作品と新しい保存先は端末の利用者設定に最大8件保持する。サンプルは履歴に追加せず、編集後は別名で保存する。
- 新規作成・読込時は3D透視表示で開始する。プレビューの左ドラッグで原点を中心に視点を回転し、左ダブルクリックで角度を戻す。下部の「2D 正面」で正投影に切り替える。視点は履歴にも作品にも保存しない。
- Space で再生・停止し、時間軸の目盛りをクリックまたはドラッグして移動する。菱形は秒単位のキーで、寿命比のキーは含めない。下の行で層を選び、右の「発生」「外観」の見出しで設定を折りたためる。中央下の倍率はプレビュー専用。右で名前、表示、ロック、一括発生数、発光、RGB の基準値を変更する。キー付きの値は再生時にキーが優先される。
- 左の検索欄で表示名を絞り込める。プリセットを押すと選択行の上（未選択なら最上段）に層を1件追加する。内蔵プリセットは作例から独立し、時刻0から開始する。作品が短いときは終了時刻を作品の長さに合わせる。Ctrl+Z と Ctrl+Y で履歴を移動する。
- 「発生数を半分にする」は通信しない固定提案。「変更前を見る」「提案を見る」で同じ時刻の表示を比較し、適用または破棄する。保存対象は確定済みの値だけ。
- 最初の保存は新規ファイルに行う。既存作品は「開く」から読み込む。別名保存は新しいパス専用。外部素材の複製は行わない。
- これは UI 操作確認用。CPU 評価の3D透視表示と2D正面表示を QPainter で近似し、円・リングと速度方向の平面を中心に表示する。画像・マスク、メッシュ、深度テスト、正確な合成や GPU 描画の評価には使わない。10万候補を超えるフレームは表示を中止する。AI 接続・カーブ編集・ノード画面は未実装。

## 開発環境

Visual Studio 2026、MSVC v145、x64、C++23、Qt Base 6.12.1 MSVC 2022 x64 キット。QTDIR を bin、include、lib、plugins の親に設定する。VS 開発者コマンドプロンプトでリポジトリのルートから以下を実行する。

```bat
msbuild Source\Editor\gee_editor.vcxproj /m /p:Platform=x64 /p:Configuration=Release
build\bin\x64\Release\gee_editor\GameEffectEngine.exe
```

Qt が不要な既存の GameEffectEngine.slnx はそのまま利用できる。Editor は独立した MSBuild ターゲット。CI のみ /p:GeeSmoke=true を指定して --smoke-test でサンプルなしでの起動、新規作成、空作品の保存と履歴からの再読込、プリセット追加、日英の画面の撮影、言語設定の保持、ロック、編集、提案、Undo、Redo を確認する。IME、実機 DPI、Dock 再接続、実 GPU は別途確認する。

## 同梱物

Qt Core、Gui、Widgets、プラットフォームプラグインは Qt Group と貢献者の著作物。Qt Base 6.12.1 を変更せず動的リンクする。LGPL v3 に基づきライブラリを交換できる。変更のデバッグのためのリバースエンジニアリングを妨げない。ライセンス本文は LGPL-3.0-only.txt と GPL-3.0-only.txt を参照。

- [Qt Base 6.12.1 対応ソースと第三者告知](https://github.com/qt/qtbase/tree/5af1a37e31a869cd6eb8a73d82e2c71a450e6634)
- [Qt のソース配布](https://download.qt.io/archive/qt/6.12/6.12.1/submodules/)
- yyjson は MIT。yyjson-LICENSE.txt を参照。Visual C++ ランタイムは Microsoft の再頒布用 DLL を使用。

- Windows 用 ZIP は [BIZ UDPGothic](https://github.com/google/fonts/tree/6ce172f74aa355ea43eb964fa4a91570a4d3064d/ofl/bizudpgothic) Regular と OFL.txt を同梱する。ユーザー環境へのインストールは不要。
