# 表現の選定根拠と時刻評価の設計案

[総合Index](../../README.md) · [この分野の設計書一覧](README.md) · [対応する仕様](../../spec/effects/scope.md)

## 初版の選定

平面中心の案Aを技術試作に使い、空間演出まで扱う案Bを初版の目標にする。案Cは作例で不足を確認してから検討する。

| 案 | 制作できる範囲 | 実務上の限界 | 判断 |
| --- | --- | --- | --- |
| A　平面を中心にした短い演出 | 閃光、火花、リング、連番画像の爆発 | 曲がる軌跡、視点が回り込む立体、動く端点への追従が弱い | 最初の試作に使用 |
| B　ゲーム用の空間演出 | Aに加え、魔法陣、範囲予告、斬撃、弾道の残光、ビーム、立体バリア、常駐オーラ | 複雑な流体や破壊は素材が必要。地形やキャラクターとの相互作用は別途連携が必要 | **Editor初版の完成目標** |
| C　高度な映像合成とシミュレーション | 任意のレイヤー合成、流体、衝突、破壊、自由なシェーダー構築 | 制作画面、プレビュー、ゲーム向け変換のすべてで独自の実行規則と検証が必要 | Bの作例で不足を確認した領域から拡張 |

選定では、複数の作例に再利用できること、時刻を戻して検証できること、AIが一部分だけ変更できること、特定のゲームシーンに依存しないことを重視した。

## 指定した時刻の評価案

1. 作品時刻から各レイヤーの開始・反復区間と親の変形を求める。開始前には発生させない。
2. 一括発生または毎秒の発生数から各要素の誕生時刻を決める。同じ乱数条件と発生順から初期値を再現する。
3. 経過時間を寿命で割った値で粒ごとの色やサイズを評価する。作品時刻のキーと区別し、放出を止めた後も寿命の残った粒を評価する。
4. 平面の向き、帯の経路、メッシュの姿勢を求め、素材と合成方法を適用する。履歴が必要な尾は入力経路を再評価し、未来の位置を巻き戻し先に残さない。

例えば作品時刻0.30秒に放出する寿命0.40秒の火花は、寿命の最後の20%を使うと0.62秒から減衰する。放出を0.50秒にずらすと減衰開始は0.82秒になる。位置の経路と時間補間も別々に編集できるようにする。

### 連続発生と巻き戻し

作例06の繰り返しは発生規則に対して指定する。プレビューで再生範囲の先頭へ戻す操作と区別する。発生周期をまたいでも寿命の残った粒は保持し、途中の時刻を指定した場合も前の周期で生まれた粒を含めて評価する。

例えば周期1秒、寿命0.4秒で0.9秒に生まれた粒は、1.1秒でも表示される。1.0秒で放出を止めてもこの粒は1.3秒で寿命を迎える。順再生と1.1秒への巻き戻しで、同じ粒が同じ位置に残ることを確認する。

## 参考製品から取り入れた考え方

2026年12月28日の表現範囲の選定資料を基に整理した。製品間の互換性や同一の処理負荷を示すものではない。

調査対象はAfter Effectsの標準機能、Unreal Engine 5.9のNiagaraを中心とする公式資料、Unity 6世代のVisual Effect Graph 17.0系。外部プラグインの能力を標準機能に含めていない。参照番号は末尾の公式資料に対応する。

| 参照製品 | 資料で確認した機能 | Editorへの反映方針 |
| --- | --- | --- |
| After Effects | 時間補間と空間補間。線形、ベジェなどを使い分けられる [1] | どこを通るかと、いつ加速するかを別々に調整できるようにする |
| After Effects | 線と塗り、破線、パスの部分表示、変形を加えた反復複製 [2] | 円弧の描き出し、放射線や目盛りを生成できる小さな図形機能を優先 |
| After Effects | 別レイヤーの透明度や輝度による表示制御、ノイズ生成、Particle Playgroundのレイヤー利用 [3–5] | 初版は画像マスクと動くノイズ素材。任意レイヤーをマットにする合成や文字粒子は後段へ |
| Niagara | システム内の複数のエミッター、タイムライン、スプライト・メッシュ・リボン等の描画 [6–7] | 複数の発生源を編成し、同じ動きに異なる見た目を付けられるようにする |
| Niagara | ビームの始点・終点・接線、複雑な効果のFlipbookへの焼き込み [8–9] | 端点を指定する帯と、軌跡を残す帯を区別。初版は焼き込み済み素材の読込まで |
| VFX Graph | 発生、初期化、更新、出力の分離。UV、Flipbook、帯、メッシュ、乱流、Shader Graph連携 [12–16,19] | 発生規則・動き・見た目を分離。頻出の見た目は調整項目として提供し、自由なグラフ構築は先送り |

**仕様に持ち込む際の注意。** Niagaraの公式資料では従来のEvent HandlerにCPUシミュレーションの制約がある [11]。一方、VFX Graph 17.0ではGPU Event Contextは実験的機能で、消滅時や衝突時の発生も設定できる [12,17]。このため初版の連鎖演出は「0.15秒後に次の層を開始」までとする。実際の衝突時刻に合わせる機能を時間指定で代用したとは扱わない。

## 初版の後に検討する表現

- 作例で不足があった場合は、レイヤー間のマット、複合演出の再利用、簡易衝突、発生イベント、素材の焼き出しを検討する。外部ツールで補った工程と、再現できなかった表現を記録して優先順位を決める。
- 深度との交差をぼかす表現、地形投影、背景屈折、シーン衝突、動的照明はゲーム連携後に検証する。対象シーンで利用できる深度や背景色、描画順、負荷を確認する。

## 公式資料

1. [Adobe｜キーフレームの補間](https://helpx.adobe.com/after-effects/desktop/animate-in-after-effects/animation-keyframes/keyframe-interpolation.html)
2. [Adobe｜シェイプの塗り、線、パス操作](https://helpx.adobe.com/after-effects/desktop/drawing-painting-and-paths/shapes-and-shape-attributes/shape-attributes-paint-operations-path.html)
3. [Adobe｜トラックマット](https://helpx.adobe.com/after-effects/desktop/work-with-transparency-and-compositing/work-with-track-mattes-and-traveling-mattes/track-mattes-and-traveling-mattes.html)
4. [Adobe｜ノイズとグレイン](https://helpx.adobe.com/after-effects/desktop/apply-effects-and-animation-presets/list-of-effects/noise-grain-effects.html)
5. [Adobe｜シミュレーションとParticle Playground](https://helpx.adobe.com/after-effects/desktop/apply-effects-and-animation-presets/list-of-effects/simulation-effects.html)
6. [Epic｜Niagaraの構成とタイムライン](https://dev.epicgames.com/documentation/unreal-engine/overview-of-niagara-effects-for-unreal-engine?lang=en-US)
7. [Epic｜Niagaraのレンダラー](https://dev.epicgames.com/documentation/unreal-engine/render-module-reference-for-niagara-effects-in-unreal-engine?lang=en-US)
8. [Epic｜ビームの始点・終点・接線](https://dev.epicgames.com/documentation/en-us/unreal-engine/how-to-create-a-beam-effect-in-niagara-for-unreal-engine)
9. [Epic｜Flipbook Baker](https://dev.epicgames.com/documentation/unreal-engine/niagara-flipbook-baker-quick-start-guide-in-unreal-engine)
10. [Epic｜Niagaraの性能とスケーラビリティ](https://dev.epicgames.com/documentation/en-us/unreal-engine/scalability-and-best-practices-for-niagara)
11. [Epic｜Events and Event Handlers](https://dev.epicgames.com/documentation/unreal-engine/events-and-event-handlers-in-niagara-effects-for-unreal-engine?lang=en-US)
12. [Unity｜ContextsとGPU Event](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Contexts.html)
13. [Unity｜出力の共通設定・ブレンド・UV・ソート](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Context-OutputSharedSettings.html)
14. [Unity｜Output ParticleStrip Quad](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Context-OutputStripQuad.html)
15. [Unity｜Output Particle Mesh](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Context-OutputParticleMesh.html)
16. [Unity｜Turbulence](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Block-Turbulence.html)
17. [Unity｜Trigger Event](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Block-Trigger-Event.html)
18. [Unity｜URP Lit Decal](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/Context-OutputParticleURPLitDecal.html)
19. [Unity｜Shader Graphとの連携](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.0/manual/sg-working-with.html)
