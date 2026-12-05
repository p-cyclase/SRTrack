# SRTrack

SRTrackは、AviUtl2で編集した動画に対応するSRT字幕を出力するためのツールキットです。

動画を書き出すたびに対応するSRTファイルを保存しておけば、後から別プロジェクトに動画ファイルとセットでSRTファイル（SRTrack Object）を配置できます。複数の動画を結合・切り抜きした場合にも、編集結果に対応する字幕を再出力できます。

SRTrack Objectは編集画面でプレビューを表示でき、レンダリング時は動画に出力されない安心設計です。

## バージョン

- 最新公開版：[v0.2.0](https://github.com/p-cyclase/SRTrack/releases/tag/v0.2.0)（2026/12/05）
- 次回更新予定：v0.2.1では、Exporterの出力後画面を`出力結果`と`診断ログ`のタブに分け、保存したSRT本文と診断内容を確認しやすくします。あわせて、設定画面を`出力対象`、`テキストの整形`、`時間の整形`の三つのタブへ整理し、セリフ準備の台本形式と本文結合時の区切りを追加します。

## 試験版について

SRTrackはv0の試験段階にあるプラグインです。製作者自身の動画投稿上の必要に基づき、Codexによるバイブコーディングを中心に制作されました。

導入・利用は自己責任で行ってください。本プラグインの利用によって生じたいかなる不利益についても、作者は責任を負いません。導入前には、AviUtl2のデータフォルダと大切なプロジェクトファイルをバックアップしておくことを推奨します。

バグの改善や機能追加は、v1.0.0の完成を目標に継続します。以降の更新・保守を約束するものではありません。不具合報告、改善案、利用時の感想は[GitHub Issues](https://github.com/p-cyclase/SRTrack/issues)で受け付けます。設計の整理、テストの充実、コード改善を含む開発協力も歓迎します。報告・協力の方法は[開発・不具合報告について](CONTRIBUTING.md)を参照してください。

## 前提プラグイン

SRTrackはAviUtl2 / ExEdit2 2.1.13で動作確認しています。利用前に、次のプラグインを導入してください。いずれもSRTrackには同梱しません。

- GCMZDrops2
- L-SMASH Works

各プラグインは配布元の案内に従って導入してください。

## 導入方法

### AviUtl2カタログから導入

AviUtl2カタログで`SRTrack`を開き、`導入`を選びます。カタログの案内に従って導入してください。

### `.au2pkg.zip`を使う

1. [Releases](https://github.com/p-cyclase/SRTrack/releases)から利用したい版の`SRTrack-vX.Y.Z.au2pkg.zip`を取得します。
2. AviUtl2を起動し、ダウンロードした`.au2pkg.zip`をプレビュー画面へドラッグ＆ドロップします。
3. 表示される案内に従って導入します。初回はプラグインやスクリプトを信頼するか確認されるため、内容を確認したうえでSRTrackの読み込みを信頼します。

### 通常ZIPを手動で導入

1. [Releases](https://github.com/p-cyclase/SRTrack/releases)から利用したい版の`SRTrack-vX.Y.Z.zip`を取得します。
2. AviUtl2を終了します。
3. ダウンロードしたZIPを任意の場所へ解凍します。
4. 解凍してできたフォルダ内の`Plugin`フォルダと`Script`フォルダを、AviUtl2のデータフォルダへコピーします。既存ファイルの置換を確認された場合は置き換えます。
5. AviUtl2を起動します。初回はプラグインやスクリプトを信頼するか確認されるため、内容を確認したうえでSRTrackの読み込みを信頼します。

ZIPは次の構成です。フォルダ構造を保ったまま展開してください。

```text
Plugin/
  SRTrack/
    SRTrack.aux2
    SRTrack.lua
    SRTrackSrt.lua
    SRTrackSrtFix.lua
Script/
  SRTrack/
    SRTrack.mod2
    SRTrackObject.obj2
    SRTrackObject(fix).obj2
    SRTrackObject(txt).obj2
readme.txt  （読むだけ。コピー不要）
```

`readme.txt`は導入手順の控えです。AviUtl2のデータフォルダへコピーする必要はありません。

更新時は、導入に使った経路の案内に従ってください。手動導入で以前の版へ戻したい場合は、GitHub Releasesに保管されているその版のZIPを解凍し、`Plugin`フォルダと`Script`フォルダをコピーしてください。

## 主な機能

### Exporter

タイムライン上のテキスト、セリフ準備、SRTrack Objectを集め、編集結果に対応するSRTを出力します。`出力対象`、`テキストの整形`、`時間の整形`を指定できます。

### Importer

動画と同名のSRTがある場合、動画とSRTrack Objectをまとめて配置します。SRTファイル単体のドロップにも対応します。他プラグインのドロップ処理と干渉する可能性があるため、各取込機能は`SRTrack 設定`から個別にオフにできます。

### Object

SRTrack ObjectはSRTファイルを保持し、上位レイヤの動画オブジェクトの再生時間を参照して字幕を出力するオブジェクトです。編集画面でプレビューでき、動画には出力されません。

詳しい操作と設定は[ユーザーガイド](docs/user-guide.md)を参照してください。

現在の制約と、今後検討している機能は[既知の制約と今後の予定](docs/roadmap.md)にまとめています。

## 困ったとき・不具合報告

SRTが出力できない、SRTが期待した内容ではないなど、Exporterの問題についてはまず結果画面の診断情報を確認してください。
ファイルドロップなどImporterの問題については、`SRTrack 設定`の`診断ログ`タブをご確認ください。他プラグインとの干渉が疑われる場合は、安全のためImporter設定から個別の取込設定をオフにしてください。
オブジェクトに関するエラーや警告が表示されている場合は、該当オブジェクトのプレビューも併せてご確認ください。

表示されたメッセージに従っても解決しない場合は、[GitHub Issues](https://github.com/p-cyclase/SRTrack/issues)で報告を受け付けています。報告時には、再現手順、期待した結果、実際の結果、SRTrack・AviUtl2・前提プラグインの版を添えてください。診断情報のコピー方法と報告時の注意は、[開発・不具合報告について](CONTRIBUTING.md)を参照してください。

## 開発・仕様

- 現在の仕様：[`docs/spec/`](docs/spec/README.md)
- 利用者向けの操作説明：[`docs/user-guide.md`](docs/user-guide.md)
- 開発・ビルド・手動回帰テスト：[`docs/developer-guide.md`](docs/developer-guide.md)
- 変更履歴：[`CHANGELOG.md`](CHANGELOG.md)

初期公開版は**v0.1.0**です。今後は、互換性・境界条件・利用者フィードバックに基づく改善として育てていきます。

## ライセンス

SRTrackは[MIT License](LICENSE)で提供します。AviUtl2 Plugin SDKの同梱ヘッダーはSDK付属のMIT Licenseに従います。第三者の権利表記は[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)を参照してください。
