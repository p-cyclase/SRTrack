# SRTrack 異常系手動回帰テスト

`SRTrack-Diagnostics.aup2` は、PreviewとExporterが異常入力に対して理由を表示し、取得できる字幕の出力を継続できること、本文付きの最終0秒字幕を保持すること、時刻順でないSRTをPreviewで確認できることを確認するための24秒・30fpsプロジェクトです。通常のPreview／Exporter回帰は `../manual/SRTrack-Regression.aup2` を使います。

## 前提

- SRTrack の配布物を AviUtl2 へ導入済みであること。
- `../manual/fixtures/regression-video.mp4`、`regression-video.srt`、`fix.srt` を移動・改名しないこと。
- `fixtures/diagnostic-partial.srt` は Git 管理する。
- `fixtures/empty.srt` は開始・終了が同時刻の字幕を持つGit管理fixtureです。
- `fixtures/diagnostic-unordered.srt` は、時刻順でない字幕ブロックを持つGit管理fixtureです。
- `fixtures/diagnostic-missing.srt` は意図的に存在しない。作成しないこと。

## 基準出力

初期設定でシーン全体を出力します。出力は継続し、結果モーダルには警告3件・エラー0件を含む診断詳細が表示されます。SRTには `FIX-A`、`PARTIAL-VALID`、`DIAG-TXT` が含まれます。

| 区間 | ケース | 主な診断 |
| --- | --- | --- |
| 0〜3秒 | 正常なSRTrack Object (fix) | なし |
| 3〜6秒 | 存在しないSRT | `EXP-SRT-READ` 警告 |
| 6〜9秒 | 一部壊れたSRT | `EXP-SRT-PARSE` 警告 |
| 9〜12秒 | ループ動画と `全長 D=0` | `EXP-VIDEO-LOOP-DURATION` 警告 |
| 12〜15秒 | 上側に動画なし | `EXP-VIDEO-MISSING` 情報 |
| 15〜18秒 | txt Object | なし |
| 18〜21秒 | 開始・終了が同時刻のSRT | 焦点テストで`EXP-ZERO-DURATION` 警告 |
| 21〜24秒 | 時刻順でないSRTを参照するSRTrack Object | 23秒台で`LATE-A`、`LATE-B`をファイル内順序でPreview表示 |

詳細な操作は [checklist.md](checklist.md) を参照してください。
