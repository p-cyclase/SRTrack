# SRTrack 手動回帰テスト

`SRTrack-Regression.aup2` は、Preview と Exporter の手動回帰確認用プロジェクトである。Importer のドロップ試験は含めない。

## 前提

- SRTrack の配布物を AviUtl2 へ導入済みであること。
- `fixtures/regression-video.mp4`、`fixtures/regression-video.srt`、`fixtures/fix.srt` を移動・改名しないこと。
- プロジェクトは 1920×1080、30fps、214秒である。動画fixture自体は30秒であり、複数回参照する。

`regression-video.mp4` には、`regression-video.srt` の3秒ごとの区間に対応する基準表示を入れる。Previewの字幕と動画上の基準表示が同じ区間を指すことを、目視で確認するためである。動画を差し替える場合も、ファイル名・配置・30秒の長さ・30fpsと、SRTの区間に対応する基準表示を維持する。

## 配置済みのテストケース

| AviUtl2レイヤー | 区間 | 内容 |
| --- | --- | --- |
| Layer 1〜2 | 0〜8秒 | 通常速度の動画追従と基準SRT |
| Layer 2 | 10〜14秒 | 標準テキスト `TEXT-BASE` |
| Layer 2 | 16〜20秒 | キャラクターIDなしのセリフ準備 `DIALOGUE-BASE` |
| Layer 2 | 20〜22秒 | キャラクターIDと`<c>`を持つセリフ準備 `DIALOGUE-A`・`B` |
| Layer 1 | 22〜30秒 | ループする SRTrack Object (fix) と `fix.srt` |
| Layer 1 | 32〜36秒 | SRTrack Object (txt) の補足字幕 |
| Layer 2〜5 | 40〜46秒 | 同時開始する `SIM-A`〜`SIM-D` |
| Layer 1〜2 | 48〜56秒 | 動画追従SRTを `INTERRUPT` で中断 |
| Layer 1〜2 | 60〜68秒 | 再生開始位置 `P=10` 秒のケース |
| Layer 1〜2 | 70〜78秒 | 動画より3秒遅れて始まるObjectの開始位置差 |
| Layer 1〜2 | 90〜105秒 | 1つの動画 Object 内の中間点による速度変更（100%→50%） |
| Layer 2 | 110〜118秒 | フレーム範囲選択の開始時点で表示中の `RANGE-A`〜`C` と、開始直前に終了する `RANGE-D` |
| Layer 2 | 120〜128秒 | `<r>`と`<c>`による `CTRL-CLEAR` |
| Layer 2 | 130〜142秒 | `<r>`と`<w10>`による `CTRL-WAIT` |
| Layer 2 | 144〜156秒 | 連続する`<w>`と`<w*>`による `CTRL-WAIT-CHAIN` |
| Layer 2 | 158〜170秒 | 末尾`<w>`による `CTRL-WAIT-TRAIL` |
| Layer 2 | 172〜184秒 | `<c>`後の`<w10>`による `CTRL-CLEAR-WAIT` |
| Layer 2 | 186〜194秒 | ルビ・絵文字・装飾・コメント・Lua の変換 |
| Layer 2 | 196〜204秒 | 字幕結合時間・字幕延長時間による単独延長・結合・連鎖結合 |
| Layer 2 | 206〜214秒 | 空白補完時間による `GAP-A`・`GAP-B` |

正常系には、入力・設定・参照の問題による画面内メッセージや、条件付きの診断を発生させるObjectを置かない。`EXP-VIDEO-MISSING`などの診断は、`../diagnostics/SRTrack-Diagnostics.aup2`で確認する。

`.aup2` は AviUtl2 の保存形式に従い、現在の作業環境の絶対パスを保持する。別の場所で開く場合は、動画 Object の `ファイル`、SRTrack Object と fix Object の `SRT ファイル` をそれぞれ `fixtures/` 内の対応ファイルへ指定し直す。

詳細な項目は [checklist.md](checklist.md) を参照する。
