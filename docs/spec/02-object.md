# 2. SRTrack Object

この文書は、三種のSRTrack Objectの役割、保持する入力、Object範囲の意味を定める。時間変換、有効区間、参照動画の探索、ループの共通規則は[03-timing.md](03-timing.md)に、Previewの表示・診断は[07-preview.md](07-preview.md)に定める。

## 2.1 Object種別

SRTrackは、動画追従、独立したSRT、個別テキストを別のObjectとして扱う。`SRTrack Object`を主用途とし、`fix`と`txt`は補助的なObjectとする。

| Object | 時間変換の基準 | 主な用途 | 配布ファイル |
| --- | --- | --- | --- |
| SRTrack Object | 同じ時刻に自身よりLayer 1側で最も近い標準`動画ファイル`Object | レンダリング済み動画と対応するSRT | `SRTrackObject.obj2` |
| SRTrack Object (fix) | Object自身の再生開始位置・速度・ループ再生 | 動画と独立したSRTの配置 | `SRTrackObject(fix).obj2` |
| SRTrack Object (txt) | Object自身のタイムライン範囲 | SRTにだけ出力する補足・個別字幕 | `SRTrackObject(txt).obj2` |

`SRTrack Object`と`SRTrack Object (fix)`はSRTファイルを読み、`SRTrack Object (txt)`は自由入力テキストを読む。三者ともExporterの字幕ソースになる。

## 2.2 SRTrack Object

SRTrack Objectは、動画に付随する主用途の字幕側Objectである。保持する項目は`SRTファイル`、`全長 D`、`字幕プレビュー`とする。

`全長 D`は画面へ表示し、Importerが初回配置時に元動画の全長として設定する。取得不能時は`0`を設定する。`D`はループの周期だけに使い、移動・分割・伸縮では変更しない。AviUtl2のUI上で手動変更できる場合は動画との整合性が崩れうるため、変更は非推奨とする。

再生位置`P`、再生速度、ループ再生はSRTrack Objectに保存しない。動画参照と時間変換は[03-timing.mdの3.2](03-timing.md#32-srtrack-object)に従う。動画とSRTrack Objectのグループ化は、移動・分割・伸縮時に上下関係を保ちやすくする補助であり、参照の成立条件ではない。

`SRTファイル`は利用者が指定する独立した参照である。Importerは同名SRTを初期値として設定するだけで、動画ファイルの変更後にSRTパスを自動追従・差し戻ししない。別名の動画とSRTを組み合わせる手動利用を妨げない。

## 2.3 SRTrack Object (fix)

SRTrack Object (fix)は動画を参照しない補助的なObjectである。`SRTファイル`、再生開始位置`P`、再生速度、ループ再生、`全長 D`、`字幕プレビュー`とObject自身のタイムライン範囲を保持する。

ループ再生がオフなら、現在の再生位置と速度からSRT時刻を一方向に変換する。オンなら、正の`全長 D`を周期としてSRT時刻を先頭へ折り返す。`D`は動画の長さに限らず、ループの周期を表す値である。ループ再生時に`D`が`0`または取得不能なら、Previewは設定確認の画面内メッセージを表示し、Exporterは該当Objectを除外して他の出力を継続する。動画とのグループ関係は持たない。

SRTの最終字幕を過ぎた後は、非ループ時にはPreviewを表示せず、途中で終了したい場合はObjectの終端を使う。ExporterもSRTrack Objectと同じ対象設定でfix型を字幕ソースとして扱う。

## 2.4 SRTrack Object (txt)

SRTrack Object (txt)は、`テキスト`と`字幕プレビュー`だけを持つ補助的なObjectである。動画、SRTファイル、再生位置、再生速度、全長、ループ、グループ関係は持たない。

Objectの開始から終了まで、入力テキストを一つの字幕候補として扱う。空テキストは字幕候補を生成しない。PreviewはObjectの座標系を使い、利用者がObjectの座標を動かすとPreviewも同じ位置へ動く。Exporterはtxt型をSRTrack Object群の対象設定に含め、Object範囲をそのまま字幕区間として出力する。

## 2.5 Object追加メニュー

Object追加メニューでは、三つのObjectを`SRTrack`の下へまとめる。

- `SRTrack` → `SRTrack Object`
- `SRTrack` → `SRTrack Object (fix)`
- `SRTrack` → `SRTrack Object (txt)`

将来のObject種別変換は、[ロードマップ](../roadmap.md)で管理する。

## 2.6 外部SRTの入力

初期版はUTF-8を対象とする。BOMの有無、CRLF／LF、末尾空行、複数行本文を検証対象にする。各字幕は開始時刻、終了時刻（整数ミリ秒）、本文、元ファイル内順序へ解析する。内部区間は`[開始, 終了)`とする。

終了時刻が開始時刻と同じゼロ長字幕は、PreviewとExporterで同じく解析結果に保持する。Previewの表示判定は半開区間のためゼロ長字幕を画面には描画しないが、本文を解析段階で捨てない。

不正UTF-8、不正時刻、番号欠落・重複、時刻順でない字幕、重複区間、本文の空行やタグ、大きいファイル、相対パス、外部更新の扱いは継続検討する。曖昧な入力を黙って変更しない。
