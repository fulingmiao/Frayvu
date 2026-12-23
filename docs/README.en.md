<p align="center">
  <img src="../.github/assets/cover-global.webp" width="100%" alt="WinkNya · Lightweight screen recording and frame interpolation for Windows">
</p>

<p align="center">
  <a href="../README.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <strong>English</strong> · <a href="README.ja.md">日本語</a> · <a href="README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="README.fr.md">Français</a><br>
  <a href="README.de.md">Deutsch</a> · <a href="README.es.md">Español</a> · <a href="README.pt-BR.md">Português&nbsp;(Brasil)</a> · <a href="README.ru.md">Русский</a> · <a href="README.it.md">Italiano</a> · <a href="README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>Lightweight screen recording and frame interpolation for Windows</strong><br>
  One shortcut to start or stop · Install each app separately · All processing stays on your PC
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src="../.github/assets/i18n/en/download-recorder.svg" width="328" alt="Get the recorder · WinkNya 1.11.0 · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src="../.github/assets/i18n/en/download-live.svg" width="328" alt="Get Live · WinkNya Live 1.4.0 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0">Release notes</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">Send feedback</a>
</p>

**12 interface languages**

Both apps follow the Windows display language by default. Open **Settings**, select the globe at the top and choose a language. Each app remembers its own choice and switches immediately. Select **System default** to follow Windows again.

[WinkNya · Settings](../.github/assets/i18n/en/recorder-settings.png) · [WinkNya Live · Settings](../.github/assets/i18n/en/live-settings.png) · [12 interface languages](../.github/assets/i18n/en/languages.png)

<p align="center">
  <a href="../.github/assets/i18n/en/recorder.png"><img src="../.github/assets/i18n/en/recorder.png" width="41%" alt="WinkNya · English"></a>
  <a href="../.github/assets/i18n/en/live.png"><img src="../.github/assets/i18n/en/live.png" width="55%" alt="WinkNya Live · English"></a>
</p>

## <img src="../.github/assets/recorder.svg" width="28" align="absmiddle" alt=""> WinkNya · Record now, choose your zooms later

Select a screen, window or area and press <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> to start or stop. Toggle system audio, microphone and camera independently.

- Keep **Edit later · Cursor saved** enabled before recording. In the editor, select a click on the timeline and choose **Zoom to click**. You can also import a cursor, adjust click effects, mask a region or change the background.
- Open the whiteboard to annotate images, PDF, PowerPoint or Word pages. By default, only the board is captured.
- Record at 30 fps, then choose **60 fps → Interpolate & export** to save a smoother copy. The original stays intact. For an existing MP4, choose **Boost FPS** on the home screen.

## <img src="../.github/assets/live.svg" width="28" align="absmiddle" alt=""> WinkNya Live · Smoother games and video in real time

For a game running at 30 fps on a 60 Hz display, try **Fixed multiplier → 2× → Auto**. Switch back to the windowed or borderless game and press <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> to toggle Live. It displays the extra frames without saving a video.

- Choose 2×, 3×, 4× or **Target FPS**. On a PC with multiple GPUs, pick one for interpolation and save a profile for each app.
- Press <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd> for an emergency stop. Frame generation adds latency and can produce ghosting during fast turns. Display refresh rate and GPU load affect the result.

## Install on Windows

Use Windows 10 (version 2004 or newer) or Windows 11 on x64, with Windows Graphics Capture and Direct3D 11. The built-in engine works without extra models or Lossless Scaling.

| Windows x64 · MSI | Release notes · Checksum |
| --- | --- |
| [**WinkNya**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · 3.95 MiB | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) · 624 KiB | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

These installers are unsigned. Compare the SHA-256 hash with the linked checksum before installing.

Close the previous version and run the MSI with the same Windows account. Your recordings, projects, shortcuts and Live profiles stay in place.

The installer is in Simplified Chinese. Select **安装** (Install), then **完成** (Finish). Open the app from the Start menu.

<details>
<summary><strong>Common questions</strong></summary>

**Where are my recordings?** The default is Videos → WinkNya. Upgrades keep your previous location. Click the folder on the home screen to open it. Files are organized by mode, subject and date. You can hide window titles in storage settings.

**Which format should I use?** H.264 is the default for easy sharing. Recording and export also support HEVC and AV1. The interpolation target is adjustable from 24 to 240 fps and must exceed the source frame rate.

**Can slides play animations?** The whiteboard displays static pages. Older PPT and DOC files require the corresponding Office app. Use PDF for complex layouts or record the slideshow window for animations.

</details>

<details>
<summary><strong>Source and developer resources</strong></summary>

The full source archive includes five media dependencies. The build guides and detailed test reports are in Chinese.

[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)

- **WinkNya 1.11.0** · [Build](../outputs/QingFrame/README.md#编译和打包) · [Tests](../outputs/QingFrame/docs/测试记录.md)
- **WinkNya Live 1.4.0** · [Build](../outputs/FrayvuLive/README.md#构建与测试) · [Tests](../outputs/FrayvuLive/docs/验证记录.md)

[User guide (简体中文)](../outputs/使用说明.md) · [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases)

</details>

## Send feedback

[WinkNya](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [WinkNya Live](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [Browse issues](https://github.com/fulingmiao/WinkNya/issues)

Choose **Feedback** in either app to open GitHub with the product and version filled in. **Issues are public.** Hide private details before sharing screenshots. WinkNya never attaches recordings, logs, projects or device information automatically.

<p align="center">
  Co-authors · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
