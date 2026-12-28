# yyjson 0.13.0

[公式タグ](https://github.com/ibireme/yyjson/tree/0.13.0) のコミット `6447536015f3d600f3d65323b10976103b337ca7` から以下の3ファイルを変更せず収録。配布物には [MITライセンスと著作権表示](LICENSE) を含める。

| 取得元 | SHA-256 |
| --- | --- |
| src/yyjson.c | D2D58EF0A3B2267862DC363832C4F3185FD375AEA933D5D3419D1A940D6ECE2E |
| src/yyjson.h | EF803CDA5C06B8962FACE6DFA39C3284B3BCF3E73F4D7317664690CC779679CA |
| LICENSE | 45E384D3D52C73CBA3A64D6E6C25D47CD738CD8A55C30629E3201046EDA62947 |

gee_persistence が yyjson.c を C として直接コンパイルする。作品の正本には型付きの値を使い、DOM の寿命は変換中に限定する。
更新時は上流のタグ、変更点、ライセンスとハッシュを照合し、Debug と Release で不正 UTF-8、重複名、倍精度値、再保存結果、実コンパイル行を再確認する。
