# WinkNya 1.11.0

[下载 Windows x64 安装包](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · [版本说明与校验](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [编译步骤](#编译和打包) · [测试记录](docs/测试记录.md)

> 示例视频和工程链接对应本机交付目录。使用自己的素材即可录制与编辑。

WinkNya 是支持 12 种界面语言的 Windows x64 录屏工具。录制、剪辑、镜头调整和补帧全部在本机完成。配置有限时可以先录 30 帧/秒，录完后生成 60、90、120、144 帧/秒等副本。支持 16 个预设和 24 至 240 帧/秒的自定义整数目标。使用步骤见[使用说明](../使用说明.md)，实测数据、限制和校验值见[测试记录](docs/测试记录.md)。

| 录屏首页 | 录后编辑 |
| --- | --- |
| ![选择画面和声音](docs/home.png) | ![镜头和时间线](docs/combined.png) |

## 切换语言

打开首页右上角的齿轮，点设置顶部的地球图标，选择[界面语言](docs/languages.png)。切换后立即生效。选择「跟随系统」可重新使用 Windows 显示语言，遇到未支持的语言时显示英语。录屏版和 [Live](../FrayvuLive/README.md) 分别保存选择。

可选简体中文、繁體中文、English、日本語、한국어、Français、Deutsch、Español、Português (Brasil)、Русский、Italiano 和 Bahasa Indonesia。语言包随应用一起安装，可离线切换。原有录屏、工程路径和文件名保持不变，最近文件列表会翻译识别出的录制方式和导出类型。安装向导沿用简体中文，系统对话框由 Windows 决定语言。

## 录制与编辑界面

新版从开始菜单打开 **WinkNya**。亮蓝底的眨眼猫和红点代表录屏，深蓝底的飞行猫代表 [WinkNya Live](../FrayvuLive/README.md)。

- [全屏](docs/100.png)、[窗口](docs/windowHome.png)、[区域](docs/areaHome.png)与[白板](docs/boardHome100.png)共用项目首页的人物插画，窗口边框、选区和画纸随模式变化。点卡片可以选择录制目标。图片内置在应用中，无需联网，也不会叠加到白板或视频里。
- [录制](docs/settings100.png)、[补帧](docs/autoSettings.png)和[通用](docs/moreDark.png)设置增加了分项图标，补帧页并列显示录制帧率和目标值。
- [录后编辑](docs/review100.png)里，蓝色轨道用于放大，橙色轨道用于遮挡。播放头增加了描边。预览下方可直接点 **加镜头** 或 **加遮挡**。

## 反馈问题或建议

从首页右下角、**设置 → 通用** 或操作失败页面点 **反馈**，也可以[直接在 GitHub 填写](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20)。浏览器使用你自己的 GitHub 账号。软件只打开包含产品名和版本号的草稿，是否提交由你决定。Issue 公开可见，上传截图前请遮住个人信息。

## 分类保存和编码

- **设置 → 通用 → 保存与分类** 默认按录制方式、开录时的内容和本地日期分目录。可指定录制主题、隐藏内容名或选择平铺保存。[最近文件](docs/library18.png)会同时列出分类录屏和旧文件。
- **设置 → 录制 → 视频编码** 为录制和导出分别选择 H.264、HEVC 或 AV1。容器为 MP4。原片和副本默认使用 H.264，优先尝试硬件编码。
- 录后补帧共用 Live 1.1 引入的运动估计，并在转向时结合后续帧。安装时无需额外下载模型或安装 WinkNya Live。

| 保存与分类 | 视频编码 |
| --- | --- |
| ![示例路径](docs/storage.png) | ![录制与导出编码](docs/encoding.png) |

## 普通录制与白板

![普通录制悬浮条](docs/bar.png)

**全屏、窗口、区域** 使用精简悬浮条。点红底白方块停止并保存。需要在屏幕上圈画时，右键悬浮条或通知区域图标，选择 **屏幕画笔**。点 **完成标注** 或按 Esc 继续操作原程序。

**白板** 在首页单独进入，默认 **仅录白板**。可直接开录，也可以点 **先写** 准备内容，按 Ctrl+S 保存图片，或从当前板书开始录制。需要操作其他应用时，请在开录前选 **白板与屏幕切换**，录制时用 **切到屏幕**、**白板** 或 W 切换。工具可按 H 收起。

| 独立白板入口 | 自由书写 |
| --- | --- |
| ![白板首页](docs/boardHome.png) | ![先写、保存图片、开始录制](docs/boardDesk.png) |

先写后录实例（本地 `Frayvu-白板先写后录.mp4`） · 白板与课件切换实例（本地 `Frayvu-画笔与白板实录.mp4`） · [屏幕标注帧](docs/pen.png) · [板书成片帧](docs/solution.png)

### 讲解图片与文档

点 **白板 → 导入文件**，也可拖入图片、PPT、PPTX、DOC、DOCX 或 PDF。导入后先在白板预览，用 Ctrl + O 追加文件，左右方向键或 Page Up / Page Down 翻页。每页保存各自的笔迹与撤销历史，橡皮只擦除批注，Ctrl + S 将当前页另存为 PNG。需要保留图片的各页可在开录前分别保存。录制中可翻页与批注。

三页课件白板实录（本地 `Frayvu-课件白板实录.mp4`） · [多页工具条](docs/materials.png) · [带批注的例图](docs/annotated.png) · [纵向 PDF 页面](docs/portrait.png)

图片和 PDF 通过 Windows 组件显示。旧版 PPT、DOC 需要本机的 PowerPoint、Word。新版 PPTX、DOCX 支持内置简易排版。课件以静态页显示，复杂图表、特殊字体及分页建议先在原程序中导出 PDF。

### 开始和停止快捷键

**设置 → 通用 → 全局快捷键** 可修改开始、停止、暂停、放大和截图。默认 **Ctrl + Alt + R** 开始，再按同一组合键停止并保存。可用[不同的开始和停止键](docs/keysSplit.png)，也可改回共用键。倒计时中按停止键取消。快捷键被其他应用占用时，点[首页提示里的“修改”](docs/shortcutNotice.png)进入设置。停止键无法使用时，录制会保留可见的停止入口。

## 选择补帧目标

- 现有视频从首页 **补帧** 导入。录后编辑时点右下角的帧率，可临时选择、直接输入或设为默认值。**设置 → 补帧 → 补帧目标** 用于设置默认值，新配置默认 60 帧/秒。
- 自动处理跳过已达到目标的录制。手动处理可在原片达到默认值时建议约两倍帧率，最高 240 帧/秒。录制采集和 GIF 另有各自的帧率设置。
- [帧率面板](docs/ratesDark.png) · [编辑器](docs/rateStudio.png) · [导出进度](docs/progressDark.png) · 30 帧测试视频（本地 `示例/转向训练场-30帧.mp4`） · 120 帧测试结果（本地 `示例/转向训练场-120帧.mp4`）

## 界面与操作

在 **设置 → 通用 → 界面外观** 可选择[浅色](docs/home.png)、[深色](docs/dark.png)或跟随 Windows。浅色使用黑字，深色使用白字。选中项和开关使用蓝色，录制与停止使用红色。[编辑器](docs/editing.png)按可用屏幕空间调整初始大小，可手动缩放和跨屏调整。[更多菜单](docs/studioMore.png)收纳截图、GIF 和原片位置。F11 最大化或还原，F 进入[大图预览](docs/cinemaGuide.png)。[时间线](docs/guide.png)在悬停时显示毫秒时间。原片、背景和鼠标图案的像素使用独立颜色，应用主题只改变控件。大图暂停后按需读取更清晰的画面，最长边上限 1920 像素。静音播放预览限制刷新频率，最终输出使用所选导出参数。

## 在其他电脑上使用

- 使用[当前用户安装包](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi)。中文安装向导会创建开始菜单项，可选择桌面快捷方式。安装结束能手动打开程序。再次运行同版安装包可以修复或卸载，保留用户的录制、工程、背景素材和偏好设置。此版本未做数字签名。
- 目标环境为 Windows 10 2004（19041）及以上或 Windows 11 x64，需要系统图形捕获、Direct3D 11 和媒体组件。已在 Windows 11 x64 上测试。摄像头和麦克风需要访问权限。安装包自带编码库。使用内置引擎无需另装 FFmpeg、开发工具、浏览器内核、外部模型或 Lossless Scaling，可离线运行。
- 可将带背景和鼠标的示例工程（本地 `示例/自定义背景与鼠标.mp4.qfz`）拖入应用，保留原片（本地 `示例/自定义背景与鼠标.mp4`）和“Frayvu Assets”文件夹。参见导出成片（本地 `Frayvu-录后选择预览.mp4`）和游戏转向对比（本地 `Frayvu-游戏转向对比.mp4`）。

- WinkNya 由 Frayvu（原轻帧录屏）更名而来，沿用原有 MSI 升级标识。新用户的设置在 `%LOCALAPPDATA%\WinkNya`，已有用户继续使用旧配置目录。兼容“Frayvu_”和“轻帧_”开头的录制，可读取旧工程的“Frayvu Assets”和“轻帧素材”文件夹。工程源码目录和测试程序名沿用 QingFrame，方便直接检出旧版进行比对。

## 编译和打包

[语言表](src/strings.tsv)采用 UTF-8，每行按[语言列表](../FrayvuLive/src/language.hpp)的顺序填写 12 列。第一列也是查找键。用 <code>\n</code> 表示换行，用 <code>\s</code> 保留末尾空格。请先从仓库根目录运行 <code>py -3.12 outputs/FrayvuLive/tests/check_languages.py</code>，检查两款程序的文案、介绍页和下载链接。该检查仅使用 Python 标准库。

使用 Visual Studio 2022 的“使用 C++ 的桌面开发”、MSVC x64 和 Windows 11 SDK 10.0.26100。需要 SDK 自带的 C++/WinRT 头文件、`fxc.exe` 和 `rc.exe`。保留同级的 `../FrayvuLive/src` 目录。完整构建还需要 Git for Windows、Python、CMake 和 Ninja。以本目录为当前目录，在 PowerShell 中运行以下命令。

```powershell
.\codecs\build.ps1 -WorkFolder 'C:\WinkNyaBuild'
.\build.cmd
```

首次构建需要下载依赖或指定本地源码缓存。完整[源码归档](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip)含编进媒体库的依赖源码，构建工具另备。详情见[媒体库的构建说明](codecs/README.md)。已有 `build\media` 后可直接重编应用。只有 H.264 的开发构建无法制作正式安装包。

可用 `.\build.cmd "$PWD\build\release"` 指定输出目录。脚本通过 vswhere 定位工具链，编译 HLSL，嵌入图标、版本信息和清单，以 C++20、/O2、/MT 生成主程序。正式包还包含 `WinkNyaMedia.dll` 和 `ThirdParty.txt`。运行 `.\tools\icon.ps1` 可用标题栏的同一份矢量图形重新生成 10 档尺寸的 Windows 图标。此脚本默认构建测试程序，已有最新测试程序时可以传入 `-TestBinary`，通过 `-Output` 可指定其他输出路径。添加 `-Live` 生成实时补帧版图标。

只有制作 MSI 时才需要 [WiX 工具集 3.14.1](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm)。将下面的示例目录换成包含 candle.exe、light.exe 和 WixUIExtension.dll 的目录。默认读取上面编译的 `build\WinkNya.exe`。

```powershell
.\tools\package.ps1 -CompilerFolder 'C:\Tools\wix314'
.\tests\installer.ps1 -Package '.\build\WinkNya-1.11.0-x64.msi'
```

检查脚本使用受限安装会话，验证系统版本条件、当前用户安装范围、快捷方式和升级时的默认值，检查完成页的用户启动操作。该按钮使用 [Windows Installer Type 18](https://learn.microsoft.com/en-us/windows/win32/msi/custom-action-type-18) 调用安装完成后的程序，只与完成页的[按钮事件](https://learn.microsoft.com/en-us/windows/win32/msi/doaction-controlevent)关联。测试不执行安装、注册或启动操作。要发布下一版本，请同步调整 `src/app.rc`、`src/app.manifest`、`../FrayvuLive/src/feedback.hpp` 的版本常量、打包脚本版本号及安装测试里的预期值，更新 `tools/QingFrame.wxs` 的 Product Id，保留 UpgradeCode。需要签名时先签程序，再打包并签 MSI，最后重新计算校验值。

## 程序结构

| 所在文件 | 职责 |
| --- | --- |
| `src/main.cpp`、`ui.cpp`、`actions.cpp`、`views.cpp` | 单实例启动、消息循环、录制和导出状态、快捷键、托盘、拖入视频与工程及各页面交互 |
| `src/sketch.cpp`、`sketch.hpp`、`raster.hpp` | 录制画布、工具与按键、分块笔刷栅格化、两页独立历史和局部刷新 |
| `src/draw.cpp`、`illustration.cpp`、`picker.cpp` | Direct2D 和 DirectWrite 绘制，按显示器 DPI 缩放，选区使用物理像素坐标 |
| `src/recorder.cpp`、`graphics.cpp`、`screen.hlsl` | 采集帧池、时间调度、画面裁切、点击效果、镜头移动、画中画和 NV12 色彩转换 |
| `src/audio.cpp`、`camera.cpp` | WASAPI 回环与麦克风混音、重采样、限幅、异步读取摄像头 |
| `src/storage.cpp` | 安全命名、取开录时的主题与日期、关联导出副本、合并读取旧版与分类目录 |
| `src/movie.cpp`、`src/codec.cpp` | 选择录制与导出编码，优先尝试 D3D11 表面，在编码初始化或首帧失败时尝试其他路径 |
| `codecs/media.cpp`、`codecs/api.hpp` | 独立媒体库，处理 HEVC、AV1、AAC 和 MP4 封装、定位与回读 |
| `src/smooth.cpp`、`audio_lead.hpp` | 按源时间戳映射所选的输出帧率、处理音频、导出暂停和取消、成片校验 |
| `src/flow.cpp`、`flow.hlsl`、`objects.hpp`、`rigid.hpp`、`../FrayvuLive/src/gpu.cpp` | 切镜检测、跨尺度块匹配、滚动和局部前景追踪、估算中间画面 |
| `src/view_motion.hpp`、`turn.hlsl` | 相机旋转与视场角估计、屏幕固定元素、局部视差校正与透视重投影 |
| `src/ls_local.cpp` | 查找用户已安装的可选引擎，核对资源并调度 D3D11 计算 |
| `src/focus.cpp`、`studio.cpp`、`gif.hpp` | 独立指针轨道、轨迹和工程校验、镜头时间线、遮挡、预览、撤销重做与 GIF 生成 |
| `src/pointer.cpp` | 导入鼠标图案、校准热点、选择点击、记录默认图案 |
| `src/wallpaper.cpp`、`decor.cpp` | 本地文件和 Wallpaper Engine 素材检索、构图、画布设置和项目预览 |
| `src/handout.cpp`、`office.cpp`、`openxml.cpp` | 通过系统组件读取图片及 PDF、只读转换本机 Office 文档、对 PPTX 和 DOCX 做简易排版 |
| `src/files.cpp`、`editor.cpp` | 设备和窗口目标检查、偏好设置、视频预览、PNG、文件管理和 Windows.Media.Editing 精确裁剪 |
| `tests/` | 录制流程、画面合成、混音和补帧验证 |

### 绘画与录制合成

- `src/board.cpp` 负责白板入口、显示器选择、自由书写、保存 PNG 和悬浮条尺寸。普通录制、仅录白板、允许切屏这三种会话分开判断。普通录制的悬浮条高 54 个逻辑像素，关闭所有录音、只开系统声音、启用麦克风三档宽度分别为 260、286 和 322。普通录制与白板使用相同的 36 × 36 停止图标。
- 只有打开绘画工具时才创建分层窗口和画布。窗口坐标与被录区域的物理像素对齐。窗口录制会跟随位置和大小，标注的几何坐标按画面宽高归一化。退出绘画后，遗留的屏幕笔迹允许点击穿透。
- 用距离计算绘制带抗锯齿的圆头线段。活动笔画按需保存 64 × 64 像素块，用单笔最大覆盖率混合荧光笔。不同手势可以叠色。移动箭头、矩形或椭圆会先还原旧草图。每页历史超过 768 个操作或 18 万个采样点时，把较早内容合并为底图以控制占用。
- 在采集屏幕时，悬浮条和画布窗口请求从 Windows 图形捕获中排除。画布的命中测试使用极低的非零透明度，导出前会移除空白处的命中标记。录制线程按需上传合并后的更新矩形，着色器在源画面内叠加笔迹，最后合成布局与摄像头。笔迹不依赖目标窗口支持绘画，不写入原应用。
- **仅录白板** 以纯白纹理作为图形源，跳过 Windows 图形捕获会话及帧池。自由书写不创建录制线程，开录时保留已有笔迹，每次初始化编码器都重新提交完整的第一帧。保存 PNG 时使用实际画板像素和不覆盖同名文件的写入流程。
- **白板与屏幕切换** 从白板起录，允许在所选显示器上标注。切换时两页各自保留历史。录制中显示器失效时会结束录制，直到编码完成才清理画布。倒计时期间若显示器失效，会取消开录并保留草稿。
- 普通录制中，绘画时暂停指针轨迹、点击和跟随放大的触发。白板录制保持声音与摄像头设置，临时关闭背景、镜头跟随、点击效果和指针工程。两种录制的笔迹都写入 MP4，停止时释放临时画布和历史。

### 课件读取与翻页

- 文件读取和页面渲染在独立工作线程。页面就绪后整体替换画板底图，读入失败或取消时保留原页。每次导入最多 128 个文件，白板最多 4096 页。画板按需渲染，缩放时保持纵横比，空白处填白。
- 常规图片使用 WIC。PDF 使用 Windows.Data.Pdf 与 Direct3D 11 离屏表面，纵横页面可混排。批注和课件分开合成，橡皮与清空不会改变底图。批注只在本次会话保留。
- 本机 Office 以只读模式打开符合条件的文件，强制禁用文档宏，导出临时 PDF。检测到已有文档或可见的共享实例会放弃该路径。网络或带下载标记的文件不交给 Office 自动打开。内置简易阅读使用 Windows OPC 与 XmlLite 读取文档内部内容，不调用外部链接、宏或 OLE。
- 开始和停止共用快捷键时只注册一次，分开时独立处理。更改前检查保留键、重复分配与系统占用，失败恢复原值，旧设置中的单键自动用于开始及停止。隐藏悬浮条前检查停止键。

### 录制时的资源使用

- 通过 Windows Graphics Capture 获取所选显示器或窗口的纹理。自定义区域在对应显示器上裁切，采样坐标限制在区域内。只保留最新帧并限制帧池大小。系统提供 [MinUpdateInterval](https://learn.microsoft.com/en-us/uwp/api/windows.graphics.capture.graphicscapturesession.minupdateinterval?view=winrt-26100) 时，为高刷新率设备设定最小取帧间隔。
- 画面合成和像素格式转换由 D3D11 完成。硬件编码路径尽量直接提交 NV12 表面。软件编码路径也使用图形管线合成。关闭“优先硬件编码”不会关闭 Direct3D。
- 以 100 纳秒为时基，把两个声音端点按时间戳对齐，每次混合 10 毫秒为 48 kHz 双声道。暂停会清空声音缓冲，恢复时调整起始时钟。若画面处理超时，时间戳随实际经过的时间前进，避免整段播放变慢。
- 原片和副本采用不同文件名。在同一文件夹内先写临时文件，再以不覆盖现有文件的方式发布。磁盘空间不足、设备断开时尝试结束录制并封装已有内容。没有实现异常断电恢复。

### 离线补帧

`Options::smoothFps` 持久化默认目标，`App::clipFps` 只跟随当前视频，开始导出后使用独立配置。把 29.97 与 30、59.94 与 60 等相近值视为同一档。普通剪辑、原帧率工程导出和 GIF 导出各自保留原有时间处理逻辑。

1. 独立打开已保存的 MP4。H.264 使用系统解码器，按有效显示区域处理行对齐填充。HEVC 和 AV1 使用内置解码器。将首个可见视频样本归零，按输出序号计算目标时刻，避免逐帧累加四舍五入误差。
2. 先比较原始采样和低分辨率画面，结合亮度变化方向与结构相关性区分切镜和闪光。相同画面复用纹理，明显切换与超过 250 毫秒的空档不跨帧混合。输出时间与源时间重合时使用真实画面。
3. 对需要插值的位置构建多层纹理，由粗到细寻找前后对应的图像块。对滚动窗口和小块独立运动补充位移候选，根据两侧颜色误差、邻近运动与遮挡情况进行局部取舍。没有足够证据时优先保留可信的原图细节。同一对源帧间有多个输出时刻时，内置引擎复用这对源帧的运动估计，按目标时刻计算不同的位移和相机姿态。
4. 重新编码画面。普通 AAC 尽量直接传递压缩包，对单一完整 AAC 包的起始补偿进行校正。其他可解码音轨尝试转为立体声 AAC。仅处理第一路视频及第一路音频。音频包和视频帧的时间粒度不同，容器时长可能相差少量毫秒。
5. 回读输出视频，检查可解码性、帧率、音轨存在性和容器时长，然后发布独立副本。取消会清理本次补帧的临时文件。暂停会保留当前进程的解码及编码状态，退出后无法断点续作。

### 游戏转向和可选引擎

- 内置引擎对分布在画面不同位置的特征进行匹配，拟合三维旋转和视场角变化。拟合可靠时结合邻近时刻的变化估计中间姿态，沿视线投影回原图。局部搜索修正近景视差，结合多帧一致性另行判断准星等固定元素。低置信度画面沿用普通运动估计。
- 对视差明显的转向，从前后两侧各估计一张位移图，在中间相机视角下检查对应关系。先按较低分辨率搜索，再细化到半分辨率。近景边缘两侧运动不一致时，分别检查前景与背景的候选位移，优先采用可见且双向匹配可靠的来源。纯旋转等视差较小的情况跳过额外搜索。
- 从 1.3 起利用邻帧的方向与角速度变化约束转向开始、结束和反向时的中间位置。场景中有多层运动、全局相机拟合不稳时，用多个尺度检查局部运动和静止区域，对独立移动的物体增加色彩匹配。转向保护会在可靠性不足时退回局部插值。对小字、半透明界面和遮挡边缘仍有误判。
- 额外两张历史纹理只用于补充新显露区域。超过 2,304,000 像素的输入对这两张纹理降采样，控制额外的显存占用。这一上限不包括解码、输出、运动估计及编码缓存。
- 默认使用内置引擎。可选 LSFG 仅在用户自行安装且资源兼容时启用。查找 Steam 安装位置或用户选择的目录，以数据资源方式打开 Lossless.dll，校验 25 段着色器的格式、长度和整体 SHA-256，匹配后在本进程创建计算着色器。WinkNya 自行调度多尺度计算，不运行该 DLL 的入口，不把资源写入文件。安装包和源码中均不附带 Lossless Scaling 程序、DLL 或着色器。
- 早期测试的本机版本为 Lossless Scaling 3.2.2.0。识别条件是资源指纹。选中 LSFG 后，“快速转向保护”默认继续由 WinkNya 处理可靠识别的转向。关闭保护可以单独试用本机引擎，切镜、静止和长间隔保护依然生效。资源不兼容或初始化失败时会提示并使用内置方式。离线解码、色彩、帧调度及编码与官方应用实时运行时不同。

### 录后选择、鼠标和背景布局

1. 新配置默认使用[录后选择](docs/review.png)。旧的直接录制配置保留。录后模式将录制区内的归一化指针坐标、点击和手动标记写入原片旁的工程，暂停时间不计入轨迹。普通点击默认只作标记。精简生成限制普通点击的间隔，同一区域额外抑制重复触发。直接录制与实时放大不保存指针轨迹。
2. 工程时间线使用原片坐标，放大、指针、点击反馈和遮挡按导出时刻计算。点击瞬间保留真实坐标，平滑轨迹不跨越暂停或离开画面的间隔。遮挡优先。自定义鼠标导入后按比例缩至最长边 256 像素以内，以预乘透明度的 BGRA 像素、热点和缩放值嵌入工程。[校准面板](docs/importCursor.png)允许按像素调整。只有明确选择用于以后录制，才在设置目录保存 `pointer.qfp`。
3. 编辑模式以原片做运动估计，完成插值后再绘制剪裁后的画面、指针、遮挡和背景。视频背景按时间戳静音循环，成片跟随主视频音轨。自定义画布等比放置画面。录制布局在直接录制中合入原片。Windows 壁纸和 Wallpaper Engine 素材从本机读取。网页、场景等只读取可用的静态预览，不运行项目内容。
4. 原片 `demo.mp4` 与 `demo.mp4.qfz` 配对。外部背景另存至原片旁的“WinkNya Assets”目录。按文件内容和格式复用副本。工程存储摘要和格式编号，加载时从工程所在目录定位，打开时核对大小和采样指纹。缺失素材时应重新选择。裁剪可保留配套轨道和视频背景的时间偏移。
5. 兼容 1.1、1.2 和 1.3 工程。旧版写入画面的特效和游戏自己绘制的鼠标不能单独移除。新版工程建议在 WinkNya 中继续编辑。保存工程不改动原片。**分享前检查导出的副本。原片、轨迹和素材原文件可能包含隐私。**

## 复现测试

在已登录的 Windows 桌面运行以下脚本。脚本在 `build\qa` 编译测试程序并保存日志。录制目标是测试进程创建的窗口或测试白板，真实音频设备和摄像头开关均关闭。偏好写入单独的测试目录。用 `-BuildFolder` 可指定其他目录。测试目录内的固定文件名会复用。

```powershell
.\tests\run.ps1
.\tests\run.ps1 -Endurance
```

- 默认运行 basic、storage、workflow、studio、layout、pointer、display、board、standalone、rates、motion、codecs、record-codecs、ui，检查软硬件编码、录制暂停、合成、模拟混音、切镜、补帧、导出暂停与取消、裁剪、轨迹、镜头、工程和 GIF。ui 在 `build\qa\ui` 生成离屏界面图。
- storage 覆盖命名、重复时间、标题清洗、隐藏内容、长路径和旧版兼容。codecs 通过合成画面和音频验证三种编码互转。record-codecs 录制受控窗口，带暂停、工程和跨编码补帧。
- ui 还会检查不含媒体的页面在两种外观下的颜色，防止控件出现意外的蓝绿色偏色。测试程序的 `icon` 参数可同时渲染并检查两款应用各 10 档图标。
- display 在隔离桌面操作测试窗口，检查 DPI、外观、最大化、还原、时间线、键盘选帧率和实际导出。rates 验证全部 16 档预设、自定义 113 帧、工程合成、声音、软件编码、高帧率跳转和无效目标。
- board 先录白板，再切至测试进程创建的几何课件，绘制标注、回到白板写答案、再返回课件。display 还会生成三角形练习图和两页 PDF，测试导入、翻页、擦除、独立历史、倒计时、快捷键及成片。standalone 使用纯白源，先写题目再开始录制，解码首帧和答案帧确认笔迹顺序。
- display 还会从首页进入自由书写，检查原录制范围、保存 PNG、取消倒计时、模拟显示器变化、首帧板书、无鼠标采样和两次独立录制。另检查透明区域命中、退出后穿透、窗口跟随、4K 画布及资源回收。
- `-Endurance` 额外录制一分钟 1280 × 720 的动态窗口，验证定时停止、30 → 60、原生 60 帧和软件编码。
- 将自备测试素材放入 `build\qa\test-clips\inputs` 后可运行 `.\tests\run.ps1 -Offline`。请使用扩展名为小写 .mp4 且帧率低于测试目标的素材。离线测试默认 60 帧/秒，可用测试进程的环境变量 `QF_TEST_TARGET_FPS` 指定目标，副本存入 `build\qa\test-clips\converted`。

### 可选的补帧逐帧对照

在测试程序的工作目录建立 `test-clips\quality.lst`，使用 UTF-8 无 BOM 文本，每行填写 `片段代号 宽 高 输入帧数 Y或RGB "输入.bgra" "原速参考.raw"`。代号用英文、数字、横线或下划线。用 `QingFrameTests.exe quality` 进行 2 倍对照，或用 `QingFrameTests.exe quality4` 对同一份数据做 4 倍对照。两种模式都会覆盖当前目录中的 `test-clips\quality.csv`，请分目录运行。

- 输入取自参考序列的第 0、2、4……帧，每像素 4 字节 BGRA，逐行紧密排列。输入 n 帧时参考至少需要 2n − 1 帧。参考文件为单通道 8 位有限范围 Y 或每像素 3 字节 RGB。使用相同画幅和帧序，均不带文件头。
- 测试程序复用录屏版的补帧代码，在编码前比较留出的时刻。2 倍每次使用相邻输入，4 倍每次跨两张输入、计算三个中间时刻。只评估源帧之间的输出，具体误差定义和分组见[验证记录](docs/测试记录.md)。[1.8.0 逐片段结果](docs/补帧回归-1.8.0.csv)只保留匿名指标。

### 可选的三维转向基准

先运行默认测试以生成 `QingFrameTests.exe`。这组测试还需要 Python、OpenGL 3.3 驱动和微软雅黑字体。五组测试分别使用空目录，建议预留 10 GB 空间。以下 Python 包只用于生成和评分。

```powershell
py -m pip install numpy pillow av moderngl
py -B .\tests\benchmarks\game.py "$PWD\build\arena" --tests "$PWD\build\qa\QingFrameTests.exe"
py -B .\tests\benchmarks\harbor.py "$PWD\build\harbor" --tests "$PWD\build\qa\QingFrameTests.exe"
py -B .\tests\benchmarks\trail.py "$PWD\build\trail" --tests "$PWD\build\qa\QingFrameTests.exe"
py -B .\tests\benchmarks\depot.py "$PWD\build\depot" --tests "$PWD\build\qa\QingFrameTests.exe"
py -B .\tests\benchmarks\desktop.py "$PWD\build\desktop" --tests "$PWD\build\qa\QingFrameTests.exe"
py -B .\tests\benchmarks\regions.py "$PWD\build\arena"
```

脚本独立渲染 60 帧/秒的 RGB 参考帧，取偶数帧编码成 30 帧/秒 MP4，调用离线测试并对最新输出逐帧评分，写入 `scores.csv`。用 `--reuse` 跳过场景生成。用 `--reuse --grade` 只重算已有输出。`regions.py` 额外渲染遮挡物的物体标记，用于计算贴近障碍物时的区域误差。可对照[逐帧分数](docs/转向评分.csv)。详细统计方法见[测试记录](docs/测试记录.md)。包内只提供当前版本的代码。

### 高帧率与转向测试

下面的命令用相同的 6 条三维相机轨迹生成 30 帧/秒输入，分别验证 120、144 和 240 帧输出。对每个需要插值的时刻重新渲染参考图，排除已有源帧及超出最后一个源帧的时刻。每次运行需使用新的空目录。结果写入各目录的 `phases.csv`，可与[本机测试数据](docs/高帧率转向评分.csv)对照。最后一条命令生成供手动试播的 8 秒原片。

```powershell
foreach ($fps in @(120, 144, 240)) {
    py -B .\tests\benchmarks\highrate.py "$PWD\build\fps-$fps" --tests "$PWD\build\qa\QingFrameTests.exe" --fps $fps
}
py -B .\tests\benchmarks\demo.py "$PWD\build\training.mp4"
```

## 参考范围与独立实现

录制工具的需求调研核对了 [Cap 0.7.1 的实时画笔说明](https://github.com/CapSoftware/Cap/blob/cap-v0.7.1/apps/desktop-gpui/src/live_draw.rs#L1-L49) 和 [Recordly 2.0.0 的录后标注类型](https://github.com/webadderallorg/Recordly/blob/v2.0.0/src/components/video-editor/types.ts#L445-L512)。WinkNya 的 Windows 画布、笔刷栅格化与录制合成独立实现。

参考 [Recordly 的演示效果说明](https://raw.githubusercontent.com/webadderallorg/Recordly/main/README.zh-CN.md) 和 [Cap Studio](https://cap.so/docs/recording/studio-mode) 的录制、缩放和编辑流程，独立编写界面、图标、录制、编辑与内置补帧代码。可选引擎的兼容思路参考了 [WinNative 的 LSFG 互操作说明](https://github.com/WinNative-Emu/WinNative/blob/main/docs/lsfg-frame-generation.md) 和 [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk)。WinkNya 仅处理用户选择的文件，无需对游戏进程进行操作。
