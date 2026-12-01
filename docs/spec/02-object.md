# 2. SRTrack Object

この文書は、三種のSRTrack Objectの役割、保持する値、Object範囲の意味を定める。時間変換、有効区間、参照動画の探索、ループの共通規則は[03-timing.md](03-timing.md)に、外部SRTの共通解釈は[04-external-srt.md](04-external-srt.md)に、Previewの表示・診断は[07-preview.md](07-preview.md)に定める。

## 2.1 Object種別

SRTrackは、動画追従、独立したSRT、個別テキストを別のObjectとして扱う。`SRTrack Object`を主用途とし、`fix`と`txt`は補助的なObjectとする。

| Object | Exporterが解釈する基準 | 主な用途 | 配布ファイル |
| --- | --- | --- | --- |
| SRTrack Object | 同じ時刻に自身よりLayer 1側で最も近い標準`動画ファイル`Object | レンダリング済み動画と対応するSRT | `SRTrackObject.obj2` |
| SRTrack Object (fix) | Object自身の再生開始位置・速度・ループ再生 | 動画と独立したSRTの配置 | `SRTrackObject(fix).obj2` |
| SRTrack Object (txt) | Object自身のタイムライン範囲 | SRTにだけ出力する補足・個別字幕 | `SRTrackObject(txt).obj2` |

`SRTrack Object`と`SRTrack Object (fix)`はSRTファイルを読み、`SRTrack Object (txt)`は自由入力テキストを読む。三者ともExporterの字幕ソースになる。

## 2.2 SRTrack Object

SRTrack Objectの目的は、利用者が動画と対応するSRTをタイムライン上で扱い、動画を編集した後にも対応する字幕を得られるよう、編集作業を助けることである。

SRTrack Objectの役割は、SRT参照、Object範囲、全長などの値をExporterへ渡すことである。Exporterは、Objectが保持する値と上側にある参照動画の再生設定を解釈して字幕候補を生成する。Previewも同じ値を編集時の補助表示に利用する。

保持する項目は`SRTファイル`、`全長 D`、`字幕プレビュー`とする。

`SRTファイル`は利用者が指定する独立した参照である。Importerは同名SRTを初期値として設定する。Objectの編集用設定パネルに表示する。利用者は、必要に応じて別名の動画とSRTを組み合わせられる。

`全長 D`はループの周期として使用する。Importerが動画オブジェクトとSRTrack Objectをセットで配置するときは動画ファイルの全長から、SRT単体を配置するときはSRTファイルから取得した最大終了時刻から設定する。対応する長さを取得できない場合は`0`を設定する。SRTrack Object自身の移動・分割・伸縮によって変更されない。Objectの編集用設定パネルに表示する。利用者が手動で変更する場合は、参照元動画との整合性を利用者が確認する。

再生位置`P`、再生速度、ループ再生は保持せず、Exporterが出力時に参照動画から取得することを想定する。動画参照と時間変換は[03-timing.mdの3.2](03-timing.md#32-srtrack-object)に従う。

Importerは動画ペア取込時に、編集操作を補助するため動画とSRTrack Objectをグループ化する。
両者のグループ化の有無は、[03-timing.mdの3.2.1](03-timing.md#321-参照動画と有効区間)で定める参照動画の探索条件に影響しない。

## 2.3 SRTrack Object (fix)

SRTrack Object (fix)は動画オブジェクトを参照しない独立したObjectである。`SRTファイル`、`全長 D`、`字幕プレビュー`に加えて、再生開始位置`P`、再生速度、ループ再生の値も保持する。Exporterは動画オブジェクトを探索せず、これらの値を直接参照する。Previewも同じ値を編集時の補助表示に利用する。

動画を伴わないSRTをタイムライン上で扱う場合や、動画の再生設定と独立して字幕の時刻を指定したい場合に使う。Importerは、SRTファイル単体を読み込む際の作成先としても選択肢にする。

時間変換、有効区間、ループ再生、`全長 D`、SRTの最終字幕以降の扱いは[03-timing.mdの3.3](03-timing.md#33-srtrack-object-fix)に従う。Exporterでの対象設定と字幕候補化は[05-export.md](05-export.md)に、Previewの表示と診断は[07-preview.md](07-preview.md)に従う。

## 2.4 SRTrack Object (txt)

SRTrack Object (txt)は、`テキスト`と`字幕プレビュー`だけを持つ補助的なObjectである。SRTファイル、再生位置、再生速度、全長、ループの値は持たない。動画オブジェクトの参照も想定しない。

Objectの開始から終了まで、入力テキストを一つの字幕候補として扱う。空テキストは字幕候補を生成しない。Exporterはtxt型をSRTrack Object群の対象設定に含め、Object範囲をそのまま字幕区間として出力する。Previewも同じ値を編集時の補助表示に利用する。

## 2.5 Object追加メニュー

Object追加メニューでは、三つのObjectを`SRTrack`の下へまとめる。

- `SRTrack` → `SRTrack Object`
- `SRTrack` → `SRTrack Object (fix)`
- `SRTrack` → `SRTrack Object (txt)`

将来のObject種別変換は、[ロードマップ](../roadmap.md)で管理する。
