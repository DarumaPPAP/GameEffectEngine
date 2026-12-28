# 初版仕様の点検記録

[総合Index](README.md) · [実装順序](roadmap.md)

対象は [mainの基準版](https://github.com/DarumaPPAP/GameEffectEngine/tree/eb064b581884e5a11086817666f9c00cdbfc88d6) のMarkdown 29件（製品概要、総合Index、初版仕様、分野別Index 12件、仕様6件、設計8件）と標準画面SVG。分野間の責務、用語、操作結果、保存と復元、実装判定を照合した。外部参考資料そのものの再調査や製品実機試験は含めない。

## 矛盾と読み違いの修正

| 優先 | 既存記述の照合 | 解決方法と確認先 |
| --- | --- | --- |
| 高 | [参照設計](design/effect-data/references.md)ではカメラと時刻を編集セッション、[責務表](design/architecture/boundaries.md)ではプレビューが保持 | プレビューに統一。保存対象から外し、Dock交換と比較で維持する。M3 |
| 高 | [制作課題](editor.md)の「画像を割り当てる」と[01](spec/effects/scope.md)の「外部画像なし」 | 01は基本図形のみで成立させ、画像の取込・共有・差替を別試験に分離。M4、M7 |
| 高 | [画面のループ](spec/editor-ui/editing.md)と[06の反復](design/effects/evaluation.md)を混同すると境界で粒が消える | 作品シークと発生周期を区別し、前周期の生存粒を列挙。[境界値](design/effects/simulation.md)で確認。M6 |
| 高 | [AIの全件拒否](spec/ai-editing/proposals.md)に対して編集Undoや選択を戻した場合の通信上の識別が不足 | 版は単調増加、選択変更で依頼失効。比較と採用を分ける。[操作API](design/ai-editing/api.md)。M1、M5 |
| 中 | [画面図](design/editor-ui/workspace.svg)の回転速度の倍率は基準がなく、128→64と01の24→12は別作品 | 速度は度/秒。魔法陣とヒットの入力を分離。60 fpsは表示例。[パネル仕様](spec/editor-ui/operations.md)。M3、M4 |
| 中 | [技術選定](design/gui-rendering/evaluation.md)の試作予定とPRの成功範囲 | 個別ジョブと統合試験を区別。Factory取得を実描画に数えない。M2、M3 |

## 不足していた契約と残る判断

| 対応する要求 | 追加した設計・試験 | 未確定の判断 |
| --- | --- | --- |
| [標準画面](design/editor-ui/workspace.md)と[GUI交換](spec/architecture/independence.md) | [操作の確定、複製、親、カーブ、IME、取消](spec/editor-ui/operations.md) | 実機の入力・配布とライブラリの正式採用はM3 |
| [保存](spec/effect-data/document.md) | [形式版1案、実例、参照・欠損・置換](design/effect-data/format.md) | JSON＋素材は決定。拡張子、単位、座標、取込形式、形式版の固定はM1の往復試験後 |
| [AI操作](spec/ai-editing/proposals.md) | [操作集合、許可、外部接続、エラー、差分](design/ai-editing/api.md) | 外部操作は要求。MCPとローカル接続の方式、実モデルはM5で確認 |
| [作例01〜08](spec/effects/scope.md) | [発生、乱数、運動、履歴](design/effects/simulation.md)と[描画・色・順序](design/gui-rendering/frame.md) | 透明立体の見え方、性能目標、既定APIはM8前。GPU計算移行は実測次第 |
| [Windowsの判定](spec/gui-rendering/preview.md) | [実装順序と証拠](roadmap.md) | 24セルはすべて未検証。ゲーム側の再生方式は初版後 |

## 技術試作の証拠

[PR #4の検証コミット](https://github.com/DarumaPPAP/GameEffectEngine/tree/c252605a078ba64ba02548a0ee1ee8a978cbbfc2/validation/editor-stack)は基準版とは別。Windowsの[GUIジョブ](https://github.com/DarumaPPAP/GameEffectEngine/actions/runs/52305089255/job/161761331302)は各構成3件、[RHIジョブ](https://github.com/DarumaPPAP/GameEffectEngine/actions/runs/52305089255/job/161761331605)は各構成2件成功。前者はオフスクリーン操作と合成入力、後者は3 APIの静的リンクとFactory取得。両方に同じ画面なし試験を含む。実ファイル、IME、ネイティブ表示、QtとDiligentCoreの結合、実AIの証拠には使わない。
