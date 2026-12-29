# GameEffectEngine 開発規約

[製品概要](../../README.md) · [仕様書・設計書](../README.md) · [実装順序](../roadmap.md) · [AGENTS.md](../../AGENTS.md)

本規約は人と開発エージェントが共有する。製品が満たす条件は仕様書、実現方法の候補は設計書、リポジトリでの実装と確認方法はこのフォルダに置く。

| 規約 | 主な判断 |
| --- | --- |
| [C++コーディング規約](cpp.md) | 名前、記述形式、所有権、エラー、コメント、依存追加 |
| [ソースの配置と依存規則](architecture.md) | 変更を置く場所、状態の所有者、データ指向の適用箇所 |
| [ビルド・試験・レビュー](verification.md) | Windowsの再現手順、変更別の試験、PRの確認項目 |

## C++規約の参照元と適用範囲

新規C++にはEpic公式の[Epic C++ Coding Standard](https://dev.epicgames.com/documentation/en-us/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine)を基準に、命名、書式、コメント、クラス構成、型、APIとヘッダー依存の規則を適用する。具体的な判定には[本製品の規約](cpp.md)を使う。UE固有の名前空間・マクロ接頭辞はGEEに置き換える。フォルダのPascalCase、SourceとTests、拡張子 .h と .cpp はEpicの用例を基に本製品で統一する。独立EditorのためC++23、標準ライブラリ、MSBuildを維持する。UE固有のコンテナ、リフレクション、ビルドツール、Epicの著作権表記は導入しない。

## 最初の製品実装 M1a

[形式版1案](../design/effect-data/format.md)の往復を検証する。JSONと素材フォルダを正本とする方針は決定済み。スキーマや拡張子は試作で検証する。Windowsの作業端末ではリポジトリのルートを開き、[現在の試験](verification.md)でツールチェーンを確認できる。

1. [作品スキーマ](../design/effect-data/document.schema.json)、[ヒット作例](../design/effect-data/hit.gee.json)、[識別と参照](../design/effect-data/references.md)を照合する。JSONの構造と、IDの一意性・参照・時間範囲など作品全体の制約を分ける。
2. [MSBuildの構成](verification.md)で作品・入出力・画面なしのテストを構築する。重複メンバー名の列挙、倍精度値の復元、再出力の一致、MITライセンスを確認し、[yyjson 0.13.0](../../ThirdParty/yyjson/README.md) を採用した。依存はgee_persistence内部に限定する。試作のSessionや文字列の往復処理は流用しない。
3. 作例のコピーを一時領域で読み、同名層や並べ替えでもIDで解決できることを試す。保存して新しい読込処理で開き、値・ID・順序を照合する。さらに同じ入力条件で再保存し、初回出力とバイト単位で比較する。元の作例は変更しない。
4. 不正入力と書込失敗で開いている作品と既存の保存先が保たれることを試す。対応した形式の範囲と未対応の項目を記録する。未対応項目を捨てて保存に成功した扱いにしない。

M1aの素材対応はID、相対パス、欠損・復旧、参照整合性までとする。PNG・OBJの本格的な取込と内容検証は後続に分け、未検査の条件を形式版1の検証済み範囲に含めない。

[M1bの編集と履歴](../design/architecture/editor-application.md#m1b)は実装済み。[M1c の CPU 評価](../design/effects/simulation.md#m1c)と[Release 基準測定](m1-baseline.md)を追加した。M2の描画試作とは並行可能で、M1aに描画SDKやGUIの導入を要求しない。
