# 12. 外部SRTの共通解釈

この文書は、`SRTrack Object`と`SRTrack Object (fix)`が参照する外部SRTを、PreviewとExporterが共通してどう解釈するかを定める。ObjectはSRTファイルへの参照を保持し、Importerはその参照を持つObjectを配置する。SRT本文と時刻行の解析、表示、出力時の診断は、実際に内容を利用するPreviewとExporterが担う。

## 12.1 対象と責務

対象は、SRTファイルを参照する`SRTrack Object`と`SRTrack Object (fix)`である。`SRTrack Object (txt)`は自由入力テキストを扱うため、この文書の対象外とする。

Importerは、外部SRTの正規性を取込可否に用いない。配置時に最大終了時刻を取得できる場合はObject長の初期値に使うが、取得できない場合も仮長でObjectを配置する。取込経路と仮長の扱いは[06-importer.md](06-importer.md)に従う。

Previewは、現在編集しているObjectについて読込・解析できない理由を画面内メッセージとして示す。Exporterは、読込・解析できない入力を診断へ記録し、取得できた他の字幕候補の出力を継続する。具体的な表示と診断は[07-preview.md](07-preview.md)、[04-export.md](04-export.md)、[05-errors-and-validation.md](05-errors-and-validation.md)に従う。

## 12.2 共通の解析結果

初期版はUTF-8を対象とする。BOMの有無、CRLF／LF、末尾空行、複数行本文を検証対象にする。各字幕は開始時刻、終了時刻（整数ミリ秒）、本文、元ファイル内順序へ解析する。内部区間は`[開始, 終了)`とする。

終了時刻が開始時刻と同じゼロ長字幕は、PreviewとExporterで同じく解析結果に保持する。Previewの表示判定は半開区間のためゼロ長字幕を画面には描画しないが、本文を解析段階で捨てない。

## 12.3 継続検討する入力

不正UTF-8、不正時刻、番号欠落・重複、時刻順でない字幕、重複区間、本文の空行やタグ、大きいファイル、相対パス、外部更新の扱いは継続検討する。曖昧な入力を黙って変更しない。
