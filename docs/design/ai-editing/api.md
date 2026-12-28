# Editorと外部AIの操作API設計案

[設計一覧](README.md) · [検証と履歴](validation.md) · [提案の構造](proposal.schema.json) · [24個から12個への提案](halve.json)

## 接続と操作の境界

外部AIから操作できることを初版の要件に加える。最初の入口としてローカルMCPを提案する。Editor内のアシスタントは同じ操作を直接使う。外部ツールのプラグインはMCPクライアントとして接続でき、Editor内に任意DLLを読み込む機能は要求しない。モデルやSDKは固定しない。

1. 利用者がEditorで外部接続を有効化。MCPホストが専用の小さなブリッジを子プロセスとして起動する。ホストとブリッジ間はstdio。ブリッジは開いているEditorに接続するだけで、別の編集状態を持たない。
2. WindowsではEditorが同一ユーザー限定のローカル名前付きパイプを作成する案。接続先はEditorが表示するインスタンスIDで指定する。別文書を推測して開かない。Editorで接続と対象文書、共有する選択・素材情報を明示して許可する。IDの所持だけでは許可しない。
3. 共有は接続・セッション単位。作品を閉じる、接続解除、許可取消でその接続の依頼と未採用候補を破棄。再接続時は再許可。モデルには絶対パス、素材バイト、他作品、履歴、資格情報を渡さない。作品名・層名はデータとして扱う。
4. 参照用のMCP仕様は [2025-11-25 初期化](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle)、[stdio](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)、[Tools](https://modelcontextprotocol.io/specification/2025-11-25/server/tools)。initializeで版とtools能力を交渉し、initialized通知後にtools/list、tools/callを扱う。stdoutは改行区切りのJSON-RPCメッセージ専用。診断はstderr。非対応版は接続を終える。作品形式版、提案形式版、MCPの版を別々に扱う。

## 公開するツール

| 名前 | 入力 | 成功結果 |
| --- | --- | --- |
| gee_context | 空オブジェクト | 許可した作品のdocumentId、revision、選択IDと名前、ロック状況、利用可能な操作モード、共有可能な素材ID・種類 |
| gee_begin | mode が create または edit | Editor発行のrequestId、基準版、対象の現在値・キー、選択ごとの編集可能な項目ID・型・単位・範囲、利用可能な素材ID。createでは新規層の構造と既定例も返す |
| gee_propose | [提案オブジェクト](proposal.schema.json) | proposalId、status=pending、検査済みの差分（target、property、unit、before、after）。追加はbefore、削除はafterがnull。作品は未変更 |
| gee_status | proposalId | 同じ接続のpending、applied、discarded、expiredのいずれかと現在版。提案が見つからなければunknownProposal |

入力に余分な項目は許可しない。tools/listのinputSchemaには参照先をローカル定義へ展開して含め、クライアントのファイルアクセスに依存しない。結果はstructuredContentと同内容のJSONテキスト。未知ツール・引数構造の誤りはプロトコルエラー。業務上の拒否はisError=trueとcode、operationIndex（0始まり、該当時）、target、property、reasonを返す。許可外の現在値は返さない。

## 提案の命令

- **create** は空作品へのaddだけを許す。layerは[作品の層](../effect-data/document.schema.json)と同じ形。提案内IDは仮ID。Editorが全層のIDを一度だけ予約し、親・帯の参照も変換してから比較する。前方参照可。重複、未解決、循環は全件拒否。素材は許可済みIDに限る。空の素材一覧でも基本図形で生成できる。
- **edit** は依頼時の選択層だけにset、putKey、removeKey、removeを許す。対象の選択変更、鍵解除、素材実体の更新、任意パス、ファイル操作、履歴操作、採用操作は公開しない。removeは外部からの参照が残る場合に拒否。表示や移動で子の見え方が変わる場合は影響先を差分欄に併記する。
- **set** は項目辞書にある葉または素材参照の単一置換。対象型の切替、ID、tracks全体の置換は禁止。valueは数値・文字列・真偽値のいずれかに限定し、各項目の型とunitは依頼時の辞書で検査。例は emit.count=count、emit.rate=perSecond、shape.radius=m、surface.opacity=ratio、transform.rotation.z=deg、surface.image=assetId。自動単位変換や文字列から数値への暗黙変換はしない。キー付き属性の変更はputKeyを使う。
- **putKey** はproperty、axis、unitとkeyを渡す。既存IDなら移動・更新、新規なら仮IDを割り当て直す。異なる軸への変更や同一時刻の衝突は拒否。**removeKey** はpropertyとkeyIdで指定。最終キーを消したらトラックを除く。
- 同一対象・項目への複数のset、同じ項目へのsetとキー操作の混在、同一キーの二重操作、同じ層の変更と削除の混在は拒否。別キーへの操作は同時に評価。提案全体を仮適用後に参照、値域、時刻、ロックと共有素材の存在を再検査。差分ゼロならnoChangeで依頼を終了する。失敗時は一部も確定しない。

## 外部から新規生成する手順

1. Editorで空作品を作り、外部接続を許可する。ホストはgee_contextで作品と許可を確認し、gee_beginに {"mode":"create"} を渡す。選択は不要。
2. [ヒット作例](../effect-data/hit.gee.json)のlayers各要素を順に {"op":"add","layer":層オブジェクト} に包み、1件のoperations配列として返す例を試す。最初のaddを最前面とする。作品名やseedは現在の空作品のまま。既存IDを要求文の名前から推定しない。
3. 3層の候補を比較し、破棄なら空のまま。再依頼して採用したら1回のUndoで空に戻る。Redoで復元した層を選択し、そのIDはgee_contextから読み直す。文書を閉じた後は同じ接続許可を転用しない。

## 具体例と競合

[ヒット作品](../effect-data/hit.gee.json)のringをロックし、sparksだけを選択。版18でgee_beginに {"mode":"edit"} を渡した例。応答抜粋は次の通り。

```json
{"requestId":"r18","revision":18,"targets":[{"id":"sparks","properties":[{"id":"emit.count","value":24,"type":"integer","unit":"count","min":0,"max":4294967295}]}]}
```

```json
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"gee_propose","arguments":{"version":1,"requestId":"r18","operations":[{"op":"set","target":"sparks","property":"emit.count","unit":"count","value":12}]}}}
```

Editorは比較用の候補を表示し、利用者が「適用」した時点で再検査、版19、履歴+1となる。Undoは版20で24個に戻す。破棄なら版18・履歴不変。保存しても未採用提案は含まれない。

| 事象 | 処理と次の操作 |
| --- | --- |
| 空でない作品でcreate、未選択のedit | invalidScope。Editorで対象を確認してから再依頼 |
| ロック、選択外、不正値、素材不足、参照切れ | locked、outOfScope、invalidValue、missingAsset、invalidReference。拒否した依頼を終了して再依頼可能にする |
| 依頼中の編集・Undo、対象やロック変更、許可素材の更新 | staleRequest。元に戻しても依頼は再有効化しない。視点変更や再生だけなら継続 |
| 新しい依頼、二重送信、比較中の手動操作 | 同一文書で未完了の依頼または候補は1件。新規開始時は既存を上書きせずbusy。中止後は旧IDを失効。受理済みIDの再送はalreadySubmitted。手動確定を優先し候補は失効 |
| 未確定ドラッグ中の採用 | busy。仮変更の終了を待ち、確定で版が進んだら失効、取消なら再検査可能 |
| 切断・AI失敗 | 手動制作を維持。接続由来の候補を除き現行に戻す。再接続後に自動再送しない |

実装試験ではAPI単独の固定応答、MCPホスト経由の往復、実モデルの空作品生成と部分修正を別々に記録する。実モデルが構造を誤った場合も、無効な編集を通して成功扱いにしない。
