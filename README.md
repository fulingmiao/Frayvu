# ![Frayvu](.github/assets/frayvu.svg)

<p align="center">
  <a href="https://github.com/fulingmiao/Frayvu/releases/download/v1.9.0/Frayvu-1.9.0-x64.msi"><strong>下载录屏版 1.9.0</strong></a> ·
  <a href="https://github.com/fulingmiao/Frayvu/releases/download/live-v1.2.0/FrayvuLive-1.2.0-x64.msi"><strong>下载 Live 1.2.0</strong></a> ·
  <a href="#获取程序">安装说明</a> ·
  <a href="outputs/使用说明.md">录屏指南</a> ·
  <a href="outputs/FrayvuLive/README.md">Live 指南</a> ·
  <a href="https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml">提交反馈</a>
</p>

**Frayvu** 是一款 Windows 录屏工具。先录下操作，再决定放大哪次点击、怎样显示鼠标，或把 30 帧视频补到 60 帧。想让正在运行的游戏或播放器画面更流畅，可以用 **Frayvu Live**。两款程序可独立安装，都在本机处理画面。

| 你想做什么 | 选哪款 | 得到什么 |
| --- | --- | --- |
| 录操作教程、演示软件、讲解课件 | **Frayvu** | MP4 原片，也可以保存工程继续编辑 |
| 给已有视频补帧 | **Frayvu** | 以原速播放的高帧率副本，保留原片 |
| 给游戏或播放器窗口实时补帧 | **Frayvu Live** | 在原窗口上显示补帧画面，不保存视频 |

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="outputs/QingFrame/docs/dark.png">
    <img src="outputs/QingFrame/docs/home.png" alt="Frayvu 录屏首页，可选择范围、声音和摄像头" width="41%">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="outputs/FrayvuLive/docs/home-dark150.png">
    <img src="outputs/FrayvuLive/docs/home150.png" alt="Frayvu Live 首页，选择目标窗口、固定 2 倍和自动画质" width="55%">
  </picture>
</p>

## Frayvu · 录完再选重点

录教程时点了十次鼠标，只想让观众看清其中一次？回放时选中那次点击就能单独放大。

1. **开录**　选择全屏、窗口或区域，保留「录后选择」。按 <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>R</kbd> 开始，再按一次停止并保存。快捷键可在设置里修改。
2. **选重点**　点选时间线上的圆点，按 **放大这次点击**。还可以加遮挡、替换[鼠标图案](outputs/使用说明.md#导入自己的鼠标图片)、调整点击效果和[画面背景](outputs/使用说明.md#导入背景和壁纸)。
3. **导出**　按原帧率导出，或选择 **60 帧/秒 → 补帧并导出**。导出会保留原片，支持 H.264、HEVC 和 AV1。已有视频也可从首页的 **补帧** 入口导入。

![录后编辑器示例，在时间线上选择一次点击，右侧设置镜头、鼠标图案和点击特效](outputs/QingFrame/docs/review100.png)

### 用白板讲课

从[白板](outputs/QingFrame/docs/boardHome100.png)导入图片、PDF、PowerPoint 或 Word，先备课，准备好再开录。每页的批注可以分别撤销，默认只录白板，桌面上的其他窗口不会入镜。课件以静态页面显示，复杂排版建议先转成 PDF。

[查看批注示例](outputs/QingFrame/docs/annotated.png) · [课件格式与翻页](outputs/使用说明.md#导入课件再录制) · [录屏保存位置](outputs/使用说明.md#录屏保存在哪里) · [补帧目标](outputs/QingFrame/README.md#选择补帧目标)

## Frayvu Live · 给正在运行的窗口补帧

以 30 帧/秒的窗口和 60 Hz 显示器为例，先试 **固定倍数 → 2× → 自动**。切到窗口化或无边框游戏、播放器，按 <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>G</kbd> 开始或停止。需要立即退出补帧时，按 <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>End</kbd>。

- 可选 **2×、3×、4×** 或目标帧率。多显卡电脑可以[指定补帧显卡](outputs/FrayvuLive/README.md#选择显卡)，并为不同应用记住配置。
- 左上角的 **30 → 60** 表示每秒捕获约 30 帧、向显示队列提交约 60 帧。实际显示数量取决于显卡负载和屏幕刷新率。
- 生成中间帧会增加显示延迟，游戏逻辑和输入采样速度保持不变。快速转向、遮挡或闪光时仍可能出现重影。独占全屏和受保护窗口可能无法捕获。

[设置界面](outputs/FrayvuLive/docs/settings.png) · [运行统计示例](outputs/FrayvuLive/docs/report.png) · [兼容性与限制](outputs/FrayvuLive/README.md#兼容性和限制)

## 获取程序

两款程序面向 **Windows x64**，支持 Windows 10（2004 版及以上）和 Windows 11，需要 Windows 图形捕获和 Direct3D 11。使用内置补帧功能无需另装模型或 Lossless Scaling。

| Windows x64 安装包 | 大小 | 版本说明 | 文件校验 |
| --- | ---: | --- | --- |
| [**Frayvu 1.9.0 · 录屏版**](https://github.com/fulingmiao/Frayvu/releases/download/v1.9.0/Frayvu-1.9.0-x64.msi) | 3.65 MiB | [录屏、白板与视频补帧](https://github.com/fulingmiao/Frayvu/releases/tag/v1.9.0) | [SHA-256](https://github.com/fulingmiao/Frayvu/releases/download/v1.9.0/Frayvu-1.9.0-x64.sha256) |
| [**Frayvu Live 1.2.0 · 实时补帧版**](https://github.com/fulingmiao/Frayvu/releases/download/live-v1.2.0/FrayvuLive-1.2.0-x64.msi) | 424 KiB | [实时窗口补帧](https://github.com/fulingmiao/Frayvu/releases/tag/live-v1.2.0) | [SHA-256](https://github.com/fulingmiao/Frayvu/releases/download/live-v1.2.0/FrayvuLive-1.2.0-x64.sha256) |

按需下载一个或两个 MSI，双击安装后从开始菜单打开。升级前请保存工作并退出旧版。安装只针对当前 Windows 用户。**这两个安装包尚未做数字签名**，版本说明里有 SHA-256 校验方法。

### 源码与构建

自行构建录屏版时，请保留完整仓库目录。[完整源码包](https://github.com/fulingmiao/Frayvu/releases/download/v1.9.0/Frayvu-1.9.0-source.zip)另含媒体库的五份依赖源码，附有[源码包校验值](https://github.com/fulingmiao/Frayvu/releases/download/v1.9.0/Frayvu-1.9.0-source.sha256)。

| 应用 | 版本源码 | 构建说明 | 验证记录 |
| --- | --- | --- | --- |
| Frayvu | [1.9.0](https://github.com/fulingmiao/Frayvu/tree/v1.9.0) | [编译和打包](outputs/QingFrame/README.md#编译和打包) · [媒体库](outputs/QingFrame/codecs/README.md) | [录制与导出](outputs/QingFrame/docs/测试记录.md) |
| Frayvu Live | [1.2.0](https://github.com/fulingmiao/Frayvu/tree/live-v1.2.0) | [构建与测试](outputs/FrayvuLive/README.md#构建与测试) | [窗口补帧](outputs/FrayvuLive/docs/验证记录.md) |

[项目进度](outputs/Frayvu-项目任务.md) · [版本历史与回退](docs/版本管理.md)

## 提交反馈

在 Frayvu 首页右下角或 Frayvu Live 顶部点 **反馈**，浏览器会打开中文表单并填好产品名和版本。也可以直接选择[录屏版反馈](https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml&build=Frayvu%201.9.0&title=%5BFrayvu%5D%20)或[实时补帧版反馈](https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml&build=Frayvu%20Live%201.2.0&title=%5BFrayvu%20Live%5D%20)，用 GitHub 账号提交，或[查看已有问题](https://github.com/fulingmiao/Frayvu/issues)。

**反馈内容公开可见。** 软件不会自动上传日志、录屏、工程或设备信息。附图或视频前请遮住私人信息。
