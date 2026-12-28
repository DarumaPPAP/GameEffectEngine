# GameEffectEngine 開発規約

[製品概要](../../README.md) · [仕様書・設計書](../README.md) · [実装順序](../roadmap.md) · [AGENTS.md](../../AGENTS.md)

本規約は人と開発エージェントが共有する。製品が満たす条件は仕様書、実現方法の候補は設計書、リポジトリでの実装と確認方法はこのフォルダに置く。

| 規約 | 主な判断 |
| --- | --- |
| [C++コーディング規約](cpp.md) | 名前、記述形式、所有権、エラー、コメント、依存追加 |
| [ソースの配置と依存規則](architecture.md) | 変更を置く場所、状態の所有者、データ指向の適用箇所 |
| [ビルド・試験・レビュー](verification.md) | Windowsの再現手順、変更別の試験、PRの確認項目 |

## 命名規約の参照元

UnityKBの[変数・関数の命名](https://github.com/DarumaPPAP/UnityKB/blob/e51d88087781b9f3af31ca846c03d5cf178ec86e/development/coding-standards.md)と[フォルダ配置の考え方](https://github.com/DarumaPPAP/UnityKB/blob/e51d88087781b9f3af31ca846c03d5cf178ec86e/development/architecture-standards.md)を参考にした。参照元はdraft。GameEffectEngineで適用する範囲は上記のC++規約と配置規則に記載する。C++の型・ファイル名は既存規約を維持し、C#固有の型接頭辞は導入しない。

## 最初の製品実装 M1a

[形式版1案](../design/effect-data/format.md)の往復を検証する。JSONと素材フォルダを正本とする方針は決定済み。スキーマや拡張子は試作で検証する。Windowsの作業端末ではリポジトリのルートを開き、[現在の試験](verification.md)でツールチェーンを確認できる。

1. [作品スキーマ](../design/effect-data/document.schema.json)、[ヒット作例](../design/effect-data/hit.gee.json)、[識別と参照](../design/effect-data/references.md)を照合する。JSONの構造と、IDの一意性・参照・時間範囲など作品全体の制約を分ける。
2. [MSBuildの構成](verification.md)で作品・入出力・画面なしのテストに必要なプロジェクトだけを追加する。JSONはyyjson 0.13.0を第一候補とし、重複メンバー名の検出、数値の往復、決定的出力、ライセンスを確認してから採否を決める。依存はgee_persistence内部に限定する。試作のSessionや文字列の往復処理は流用しない。
3. 作例のコピーを一時領域で読み、同名層や並べ替えでもIDで解決できることを試す。保存して新しい読込処理で開き、値・ID・順序を照合する。さらに同じ入力条件で再保存し、初回出力とバイト単位で比較する。元の作例は変更しない。
4. 不正入力と書込失敗で開いている作品と既存の保存先が保たれることを試す。対応した形式の範囲と未対応の項目を記録する。未対応項目を捨てて保存に成功した扱いにしない。

M1aの素材対応はID、相対パス、欠損・復旧、参照整合性までとする。PNG・OBJの本格的な取込と内容検証は後続に分け、未検査の条件を形式版1の検証済み範囲に含めない。

履歴とロックはM1b、誕生・補間・寿命の評価はM1cの課題。M2の描画試作とは並行可能で、M1aに描画SDKやGUIの導入を要求しない。
