<p align="center">
  <img src="../.github/assets/cover-global.webp" width="100%" alt="WinkNya · Windows 向けの軽量な画面録画・フレーム補間ツール">
</p>

<p align="center">
  <a href="../README.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.en.md">English</a> · <strong>日本語</strong> · <a href="README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="README.fr.md">Français</a><br>
  <a href="README.de.md">Deutsch</a> · <a href="README.es.md">Español</a> · <a href="README.pt-BR.md">Português&nbsp;(Brasil)</a> · <a href="README.ru.md">Русский</a> · <a href="README.it.md">Italiano</a> · <a href="README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>Windows 向けの軽量な画面録画・フレーム補間ツール</strong><br>
  ショートカットで開始・停止 · 必要なアプリだけインストール · 映像は PC 内で処理
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src="../.github/assets/i18n/ja/download-recorder.svg" width="328" alt="録画版をダウンロード · WinkNya 1.11.0 · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src="../.github/assets/i18n/ja/download-live.svg" width="328" alt="Live をダウンロード · WinkNya Live 1.4.0 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0">更新内容</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">フィードバック</a>
</p>

**12 言語から選択**

初期設定では Windows の表示言語を使用します。どちらのアプリでも「設定」を開き、上部の地球アイコンから言語を選べます。変更はすぐに反映され、アプリごとに保存されます。「システムに合わせる」で元に戻せます。

[WinkNya · 設定](../.github/assets/i18n/ja/recorder-settings.png) · [WinkNya Live · 設定](../.github/assets/i18n/ja/live-settings.png) · [12 言語から選択](../.github/assets/i18n/en/languages.png)

<p align="center">
  <a href="../.github/assets/i18n/ja/recorder.png"><img src="../.github/assets/i18n/ja/recorder.png" width="41%" alt="WinkNya · 日本語"></a>
  <a href="../.github/assets/i18n/ja/live.png"><img src="../.github/assets/i18n/ja/live.png" width="55%" alt="WinkNya Live · 日本語"></a>
</p>

## <img src="../.github/assets/recorder.svg" width="28" align="absmiddle" alt=""> WinkNya · 録画したあとで、見せたい操作を拡大

画面全体、ウィンドウ、範囲のいずれかを選び、<kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> で録画を開始・停止します。システム音声、マイク、カメラは個別に切り替えられます。

- 録画前に「録画後に編集 · 軌跡を保存」を選びます。録画後にタイムラインのクリック位置を選び、**クリックを拡大** を押します。カーソル画像やクリック効果の変更、マスクの追加、背景の差し替えもできます。
- ホワイトボードには画像、PDF、PowerPoint、Word を読み込み、ページごとに書き込めます。標準ではボードだけを録画します。
- 30 fps で録画し、**60 fps → 補間して出力** を選ぶと、元動画を残したまま滑らかなコピーを作成できます。既存の MP4 はホームの「フレーム補間」から開けます。

## <img src="../.github/assets/live.svg" width="28" align="absmiddle" alt=""> WinkNya Live · ゲームや動画をリアルタイムで補間

60 Hz の画面でゲームが 30 fps なら、**固定倍率 → 2× → 自動** を試してください。ウィンドウまたはボーダーレスのゲームに戻り、<kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> で開始・停止します。Live は補間結果を表示するだけで、動画を保存しません。

- 2×、3×、4× または「目標 FPS」を選択できます。複数の GPU があれば処理に使う GPU を指定でき、設定はアプリごとに記憶できます。
- 緊急停止は <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd> です。補間で表示の遅延が増え、急な視点移動で残像が出ることがあります。実際の表示はリフレッシュレートと GPU 負荷に左右されます。

## Windows にインストール

Windows 10 バージョン 2004 以降または Windows 11 の x64 版、Windows Graphics Capture、Direct3D 11 が必要です。内蔵エンジンには追加モデルや Lossless Scaling は不要です。

| Windows x64 · MSI | 更新内容 · チェックサム |
| --- | --- |
| [**WinkNya**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · 3.95 MiB | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) · 624 KiB | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

インストーラーは未署名です。インストール前に SHA-256 を下のチェックサムと照合してください。

旧版を終了し、同じ Windows アカウントで MSI を実行します。録画、プロジェクト、ショートカット、Live のアプリ別設定は引き継がれます。

インストーラーは簡体字中国語です。**安装**（インストール）を押し、終了後に **完成**（完了）を押します。スタートメニューからアプリを開きます。

<details>
<summary><strong>よくある質問</strong></summary>

**録画の保存先は？** 初期設定は「ビデオ → WinkNya」です。更新時は以前の保存先を引き継ぎます。ホーム下部のフォルダーから開けます。録画方法、内容、日付で分類され、保存設定でウィンドウ名を隠せます。

**動画形式は何を選べばいい？** 共有には標準の H.264 が便利です。録画・出力ともに HEVC と AV1 にも対応します。補間先は 24～240 fps の範囲で元の動画より高く設定します。

**スライドのアニメーションは再生できる？** ホワイトボードでは各ページを静止画として表示します。古い PPT と DOC には対応する Office アプリが必要です。複雑なレイアウトは PDF に変換し、アニメーションを見せる場合はスライドショーのウィンドウを録画してください。

</details>

<details>
<summary><strong>ソースコードと開発資料</strong></summary>

完全版のソースには 5 つのメディア関連ライブラリのソースが含まれます。ビルド手順と詳細なテスト記録は中国語です。

[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)

- **WinkNya 1.11.0** · [ビルド](../outputs/QingFrame/README.md#编译和打包) · [テスト](../outputs/QingFrame/docs/测试记录.md)
- **WinkNya Live 1.4.0** · [ビルド](../outputs/FrayvuLive/README.md#构建与测试) · [テスト](../outputs/FrayvuLive/docs/验证记录.md)

[使い方 (简体中文)](../outputs/使用说明.md) · [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases)

</details>

## フィードバック

[WinkNya](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [WinkNya Live](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [既存の Issue](https://github.com/fulingmiao/WinkNya/issues)

アプリの「ご意見」から製品名とバージョンを入力済みの GitHub フォームを開けます。**投稿内容は公開されます。** 画像の個人情報を隠してから送信してください。録画、ログ、プロジェクトや機器情報が自動で送信されることはありません。

<p align="center">
  共同作者 · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
