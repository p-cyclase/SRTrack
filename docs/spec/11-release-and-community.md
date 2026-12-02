# 11. リリースとコミュニティ

## 11.1 目的

SRTrackは、v1.0.0の完成まで、互換性確認、境界条件、利用者からのフィードバックを通じて継続的に改善する。公開リポジトリでは、ソースと利用者向け情報を分け、各版の配布物をGitHub Releasesに保全する。

## 11.2 確認済み環境と前提プラグイン

確認済み環境、前提プラグイン、導入手順はREADMEに従う。互換性の対象は[09-errors-and-validation.md](09-errors-and-validation.md)、Importerが利用する前提プラグインと公開APIの範囲は[06-importer.md](06-importer.md)に従う。公開時には、READMEのこれらの案内を配布内容と一致させる。

## 11.3 GitHub Release

各公開版には Git タグと対応する GitHub Release を作成し、次を添付する。

- `SRTrack-vMAJOR.MINOR.PATCH.zip`
- `SRTrack-vMAJOR.MINOR.PATCH.au2pkg.zip`
- その版の変更内容

公開済みのRelease assetは置き換えない。新しい版は新しいタグとZIPで公開する。同じ版の導入経路を補うassetは、同じReleaseへ追加できる。これにより利用者が過去版へ戻れるよう、版ごとの配布物を保全する。

### リリース本文

リリース本文は、`CHANGELOG.md`を基に利用者向けに作成する。次の書式を基本とする。

```md
## SRTrack vX.Y.Z

この版で利用者に影響する変更の要約。

### 追加

- 新しい機能

### 変更

- 既存機能、設定、名称、案内の変更

### 修正

- 不具合修正
```

`追加`、`変更`、`修正`には該当する項目だけを置く。各項目は利用者から見た機能・設定・挙動を記載し、必要な場合だけ下位の箇条書きで補足する。内部実装だけの変更や未確認の効果は記載しない。GitHub Releaseの公開日時が版の日時を示すため、本文へ日付を重ねて記載する必要はない。

### AviUtl2カタログ

AviUtl2カタログはGitHub Releaseと並ぶ公式の導入経路とする。カタログの掲載情報は、GitHubリポジトリ、公開Release、[aviutl2-catalog.md](../aviutl2-catalog.md)と整合させる。

新版を公開する際は、先にGitHub Releaseと配布assetを確定する。その後、カタログ上の版、説明、導入経路が公開内容へ反映されたことを確認する。カタログ側の反映には時間差があり得るため、GitHub Releaseを配布物の正本とする。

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
2. 正常系・異常系の手動回帰テストと、Importer の空シーン確認を行う。
3. `CHANGELOG.md` の `Unreleased` を対象版へ確定し、変更内容と公開日を記録する。
4. `src/version.h`、README、[aviutl2-catalog.md](../aviutl2-catalog.md)、`CHANGELOG.md`の版番号・版へのリンクを、公開対象の版へそろえる。`tools/package-release.ps1 -Version X.Y.Z`の引数、Gitタグ、Release見出しも同じ版とする。
5. `tools/package-release.ps1 -Version X.Y.Z` を実行して通常ZIPと `.au2pkg.zip` を生成する。
6. 両方のZIPの内容が本仕様の構成だけであることを確認する。
7. GitタグとGitHub Releaseを作成し、生成した両方のZIPと変更内容を公開する。
8. 公開後にReleaseページでタグ、本文、両方のZIPが対象版に対応していることを確認する。カタログの反映後は、版、説明、導入経路も確認する。

生成先 `dist/` は Git 管理しない。公開済みの ZIP は GitHub Releases を正本とする。

## 11.6 不具合報告と診断

不具合報告にはGitHub Issueのテンプレートを用いる。報告者には、再現手順、期待した結果、実際の結果、利用した版、必要に応じて診断情報を求める。報告手順と診断情報の取得方法はREADMEおよび`CONTRIBUTING.md`に従う。

診断情報を共有する際は、送信前に内容を確認し、公開したくない情報を伏せる。記録対象とプライバシー方針は[09-errors-and-validation.md](09-errors-and-validation.md)に従う。

## 11.7 開発協力

SRTrackは、不具合報告や利用上の知見に加え、実装の整理、テストの改善、互換性検証などの開発協力を歓迎する。

協力者向けのビルド、テスト、提案・不具合報告の手順はリポジトリ直下の`CONTRIBUTING.md`に従う。現行の設計判断は`docs/spec/`を正とする。
