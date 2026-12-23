<p align="center">
  <img src=".github/assets/cover.webp" width="100%" alt="WinkNya · 屏幕录制、白板讲解与实时补帧">
</p>

<p align="center">
  <strong>简体中文</strong> · <a href="docs/README.zh-TW.md">繁體中文</a> · <a href="docs/README.en.md">English</a> · <a href="docs/README.ja.md">日本語</a> · <a href="docs/README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="docs/README.fr.md">Français</a><br>
  <a href="docs/README.de.md">Deutsch</a> · <a href="docs/README.es.md">Español</a> · <a href="docs/README.pt-BR.md">Português&nbsp;(Brasil)</a> · <a href="docs/README.ru.md">Русский</a> · <a href="docs/README.it.md">Italiano</a> · <a href="docs/README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>简洁轻便的 Windows 录屏与补帧工具</strong><br>
  一键启停 · 按需安装 · 本机处理
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src=".github/assets/download-recorder.svg" width="328" alt="下载录屏版 1.11.0 · WinkNya · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src=".github/assets/download-live.svg" width="328" alt="下载 Live 1.4.0 · 实时补帧版 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="#获取程序">安装说明</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">反馈</a>
</p>

**12 种界面语言**　两款应用默认跟随 Windows 显示语言。打开设置，点击顶部的地球图标，选择语言后立即生效。录屏版和 Live 分别记住你的选择，选「跟随系统」可恢复默认设置。

[查看录屏版语言菜单](outputs/QingFrame/docs/languages.png) · [查看 Live 设置](outputs/FrayvuLive/docs/settings.png)

## <a href="outputs/使用说明.md"><img src=".github/assets/recorder.svg" width="28" align="absmiddle" alt="录屏指南"></a> WinkNya · 录后选重点

只想放大一次点击？开录前保留「录后选择」，回放时选中时间线上的圆点，点 **放大这次点击**。

<p align="center">
  <picture>
    <source media="(max-width: 560px) and (prefers-color-scheme: dark)" srcset="outputs/QingFrame/docs/dark.png">
    <source media="(max-width: 560px)" srcset="outputs/QingFrame/docs/home.png">
    <source media="(prefers-color-scheme: dark)" srcset=".github/assets/recorder-dark.webp">
    <img src=".github/assets/recorder-light.webp" width="100%" alt="WinkNya 录屏首页与录后编辑器。时间线标记了点击位置，可选择放大的时段。">
  </picture>
</p>

- **录屏**　选全屏、窗口或区域，按 <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> 开始或停止。系统声音、麦克风和摄像头可单独开关。
- **白板**　[导入图片、PDF、PowerPoint 或 Word](outputs/使用说明.md#导入课件再录制)，逐页讲解和批注。默认仅录白板，其他窗口不会入镜。
- **录后补帧**　用 30 帧录制，再选 **60 帧/秒 → 补帧并导出**，保留原片。已有视频可从首页的 **补帧** 导入。

[录屏指南](outputs/使用说明.md) · [编辑器](outputs/QingFrame/docs/review.png) · [白板示例](outputs/QingFrame/docs/annotated.png) · [换鼠标](outputs/使用说明.md#导入自己的鼠标图片) · [换背景](outputs/使用说明.md#导入背景和壁纸)

## <a href="outputs/FrayvuLive/README.md"><img src=".github/assets/live.svg" width="28" align="absmiddle" alt="Live 指南"></a> WinkNya Live · 边玩边补帧

游戏稳定在 30 帧，屏幕是 60 Hz？选 **固定倍数 → 2× → 自动**，切回窗口化或无边框游戏，按 <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> 启停。Live 只在窗口上显示补帧画面，不保存视频。

<p align="center">
  <picture>
    <source media="(max-width: 560px) and (prefers-color-scheme: dark)" srcset="outputs/FrayvuLive/docs/home-dark150.png">
    <source media="(max-width: 560px)" srcset="outputs/FrayvuLive/docs/home150.png">
    <source media="(prefers-color-scheme: dark)" srcset=".github/assets/live-dark.webp">
    <img src=".github/assets/live-light.webp" width="100%" alt="WinkNya Live 选中固定 2 倍和自动画质，旁边是上次表现的示例数据。">
  </picture>
</p>

- **调节流畅度**　选择 2×、3×、4× 或指定目标帧率。多显卡电脑可以[选择显卡](outputs/FrayvuLive/README.md#选择显卡)，也能为各应用记住配置。
- **读懂帧率**　图中 **30.1 → 59.9 FPS** 是捕获与提交帧率的示例。实际显示帧率受显卡负载和刷新率影响。
- **紧急停止**　按 <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd>。实时补帧会增加显示延迟，快速转向或遮挡时可能出现重影。

[Live 指南](outputs/FrayvuLive/README.md) · [设置](outputs/FrayvuLive/docs/settings.png) · [运行统计](outputs/FrayvuLive/docs/report.png) · [兼容性与限制](outputs/FrayvuLive/README.md#兼容性和限制)

## 获取程序

两款程序**独立安装，本机处理**。首页的取景插画已内置，离线也能显示。程序不会把插画添加到录制或补帧画面中。

需要 Windows 10（2004 版起）或 Windows 11 x64、Windows 图形捕获和 Direct3D 11。内置补帧无需另装模型或 Lossless Scaling。

| Windows x64 安装包 | 更新说明 | 文件校验 |
| --- | --- | --- |
| [**WinkNya 录屏版**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) | [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live 实时补帧版**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) | [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

这两个安装包**尚未做数字签名**。可按更新说明核对校验值，再双击 MSI 为当前用户安装。两款应用的安装向导均为简体中文，安装后可在应用设置里切换语言。

**从旧版升级**　先保存工作并退出旧版，用同一 Windows 账户运行对应的安装包。包括 Frayvu 在内的旧版录屏、工程素材和快捷键可继续使用，Live 也会保留各应用的配置。

<details>
<summary><strong>常见问题</strong>　录屏位置、视频格式和课件排版</summary>

**录好的视频在哪？** 新用户默认保存在「视频 → WinkNya」，升级用户沿用原来的位置。视频按录制方式、内容和日期分类。点首页底部的文件夹即可打开，也可以[隐藏文件名中的窗口标题](outputs/使用说明.md#录屏保存在哪里)。

**视频发给别人，选哪种格式？** 初次使用建议保留默认的 H.264。录制和导出还支持 [HEVC 和 AV1](outputs/使用说明.md#录制和导出编码)。可以[自定义补帧目标](outputs/QingFrame/README.md#选择补帧目标)，导出副本会保留原片。

**课件能播动画吗？** 白板按静态页显示。旧版 PPT 和 DOC 需要本机安装相应的 Office 应用，复杂版式建议先转成 PDF。演示动画时可直接录制放映窗口。

</details>

<details>
<summary><strong>开发者入口</strong>　源码、构建和测试记录</summary>

自行构建录屏版时，请保留完整仓库目录。[完整源码包](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip)另含媒体库的五份依赖源码，附有[源码包校验值](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)。

| 应用 | 版本源码 | 构建说明 | 验证记录 |
| --- | --- | --- | --- |
| WinkNya | [1.11.0](https://github.com/fulingmiao/WinkNya/tree/v1.11.0) | [编译和打包](outputs/QingFrame/README.md#编译和打包) · [媒体库](outputs/QingFrame/codecs/README.md) | [录制与导出](outputs/QingFrame/docs/测试记录.md) |
| WinkNya Live | [1.4.0](https://github.com/fulingmiao/WinkNya/tree/live-v1.4.0) | [构建与测试](outputs/FrayvuLive/README.md#构建与测试) | [窗口补帧](outputs/FrayvuLive/docs/验证记录.md) |

[项目进度](outputs/WinkNya-项目任务.md) · [版本历史与回退](docs/版本管理.md)

</details>

## 提交反馈

[录屏版反馈](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [Live 反馈](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [查看已有问题](https://github.com/fulingmiao/WinkNya/issues)

点录屏版首页右下角或 Live 顶部的 **反馈**，浏览器会填好产品名和版本。**提交内容公开可见**，附图前请先遮住私人信息。软件不会自动上传日志、录屏、工程或设备信息。

<p align="center">
  联合作者 · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
