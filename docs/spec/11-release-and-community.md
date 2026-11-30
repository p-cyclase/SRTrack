# 11. リリースとコミュニティ

## 11.1 目的

SRTrack は初期版完成後も、互換性確認、境界条件、利用者からのフィードバックを通じて継続的に改善する。公開リポジトリでは、ソースと利用者向け情報を分け、各版の配布物を GitHub Releases に保全する。

初回の正式公開版は、2026/11/18 に公開した **v0.1.0** とする。配布 ZIP、Git タグ、GitHub Release、診断ログ、各 Object の情報欄は、この版番号を利用者が確認できる場所として扱う。

## 11.2 確認済み環境と前提プラグイン

確認済みの動作環境は Windows x64、AviUtl2 / ExEdit2 2.1.13 とする。SRTrack の前提プラグインは GCMZDrops2 と L-SMASH Works とし、いずれも SRTrack には同梱しない。利用者は各権利者の配布条件に従って導入する。

## 11.3 GitHub Release

各公開版には Git タグと対応する GitHub Release を作成し、次を添付する。

- `SRTrack-vMAJOR.MINOR.PATCH.zip`
- `SRTrack-vMAJOR.MINOR.PATCH.au2pkg.zip`
- その版の変更内容

公開済みの Release asset は置き換えず、後続版は新しいタグと ZIP を追加する。これにより利用者が過去版へ戻れるよう、版ごとの配布物を保全する。

## 11.4 配布 ZIP の構成

ZIP のルートには、次だけを置く。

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
readme.txt
```

テストプロジェクト、SRT fixture、動画 fixture、ビルド中間物、ソースコードは配布 ZIP に含めない。利用者は ZIP を AviUtl2 のデータフォルダへ展開する。更新・ロールバックの際は AviUtl2 を終了してから対象版の ZIP を展開する。

同じ版に、AviUtl2 のパッケージ形式である `.au2pkg.zip` も添付する。このZIPのルートには `Plugin/`、`Script/`、`package.ini`、`package.txt` だけを置く。`package.ini` の識別子は `p_cyclase.SRTrack` とし、専用の `Plugin/SRTrack`、`Script/SRTrack` 以外を一括削除する設定は使わない。利用者は `.au2pkg.zip` を AviUtl2 のプレビュー画面へドラッグ＆ドロップして導入できる。

## 11.5 生成と公開前確認

リリース作業は次の順で行う。

1. `build.cmd` を実行し、単体テストを通す。
2. 正常系・診断系の手動回帰テストと、Importer の空シーン確認を行う。
3. `CHANGELOG.md` に版の変更内容を記録し、公開日を確定する。
4. README の現在のバージョンと最終更新日を確定した公開内容へ更新する。
5. `tools/package-release.ps1 -Version X.Y.Z` を実行して通常ZIPと `.au2pkg.zip` を生成する。
6. 両方のZIPの内容が本仕様の構成だけであることを確認する。
7. Git タグと GitHub Release を作成し、生成した両方のZIPと変更内容を公開する。

生成先 `dist/` は Git 管理しない。公開済みの ZIP は GitHub Releases を正本とする。

## 11.6 不具合報告と診断

不具合報告には GitHub Issue のテンプレートを用いる。報告者には、再現手順、期待した結果、実際の結果、SRTrack 版、AviUtl2 版、前提プラグインの版、可能なら診断ログを求める。

Exporter の警告・エラーは結果画面の `共通ログをコピー`、Importer を含む共通ログは `SRTrack 設定` の `診断ログ` タブから取得できる。Preview の実行時詳細は共通ログに含まれないため、Preview の問題では設定パネルで `Preview の診断情報を表示する` をオンにし、編集画面の診断表示と再現手順を添える。Preview 診断表示は動画・SRT・共通診断ログには含まれない。診断ログは絶対パス、SRT 本文、動画名を記録しない。投稿者には、送信前に内容を確認し、公開したくない情報は伏せるよう案内する。

## 11.7 開発協力

SRTrack は、製作者の実際の動画編集で必要になった機能を起点にしたプラグインである。公開後は、不具合報告や利用上の知見に加え、実装の整理、テストの改善、互換性検証などの開発協力を歓迎する。

協力者向けのビルド、テスト、提案・不具合報告の手順はリポジトリ直下の `CONTRIBUTING.md` に置く。実装の整理や大きな変更は、先に GitHub Issue で目的・影響範囲・確認方法を共有する。テスト用 `.aup2` は開発資料であり、ローカル動画 fixture が必要であることを明記する。初期検討資料は履歴として残し、現行の判断は `docs/spec/` を正とする。
