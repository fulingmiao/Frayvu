# 轻帧录屏 QingFrame 1.5.0

轻帧是面向 Windows x64 的中文录屏工具。录制、剪辑、镜头调整和补帧全部在本机完成。配置有限时可以先录 30 帧/秒，结束后生成 60、90、120、144 帧/秒等副本。支持 16 个预设和 24 至 240 帧/秒的自定义整数目标。使用步骤见[使用说明](../使用说明.md)，实测数据、限制和校验值见[测试记录](docs/测试记录.md)。

| 录屏首页 | 录后编辑 |
| --- | --- |
| ![选择画面和声音](docs/home.png) | ![镜头和时间线](docs/combined.png) |

## 边录边讲

[画笔和白板实录](../轻帧-画笔与白板实录.mp4) · [屏幕标注](docs/pen.png) · [白板讲解](docs/whiteboard.png)

录制时点 **画笔** 标注屏幕，点 **白板** 开始板书。按 W 往返，两页保留独立的笔迹和历史。按 H 收起工具，按 Esc 回到屏幕操作鼠标。笔迹会随每帧写入原片，撤销和清空只改变后续画面。白板保留摄像头、声音和边框外的装饰背景。

![画笔、荧光笔、箭头、矩形、椭圆与橡皮](docs/barPen.png)

### 选择补帧目标

- 现有视频从首页 **补帧** 导入。录后编辑时点右下角的帧率，可临时选择、直接输入或设为默认值。**录制设置 → 补帧目标** 用于设置默认值，新配置默认 60 帧/秒。
- 自动处理跳过已达到目标的录制。手动处理可在原片达到默认值时建议约两倍帧率，最高 240 帧/秒。录制采集和 GIF 另有各自的帧率设置。
- [帧率面板](docs/ratesDark.png) · [编辑器](docs/rateStudio.png) · [导出进度](docs/progressDark.png) · [30 帧测试视频](../示例/转向训练场-30帧.mp4) · [120 帧测试结果](../示例/转向训练场-120帧.mp4)

### 界面与操作

首页可快速选择[浅色](docs/home.png)、[深色](docs/dark.png)或跟随 Windows。编辑器窗口支持缩放和跨屏调整，F11 最大化或还原，F 进入[大图预览](docs/cinemaGuide.png)。[时间线](docs/guide.png)在悬停时显示毫秒时间。原片、背景和鼠标图案的像素使用独立颜色，应用主题只改变控件。大图暂停后按需读取更清晰的画面，最长边上限 1920 像素。静音播放预览限制刷新频率，最终输出使用所选导出参数。

## 在其他电脑上使用

- 使用[当前用户安装包](../轻帧录屏-1.5.0-x64.msi)。中文安装向导会创建开始菜单项，可选择桌面快捷方式。安装结束能手动打开程序。再次运行同版安装包可以修复或卸载，保留用户的录制、工程、背景素材和偏好设置。此版本未做数字签名。
- 目标环境为 Windows 10 2004（19041）及以上或 Windows 11 x64，需要系统图形捕获、Direct3D 11 和媒体组件。已在 Windows 11 x64 上测试。摄像头和麦克风需要访问权限。使用内置引擎无需开发工具、浏览器内核、FFmpeg、网络、外部模型或 Lossless Scaling。
- 可将[带背景和鼠标的示例工程](../示例/自定义背景与鼠标.mp4.qfz)拖入应用，保留[原片](../示例/自定义背景与鼠标.mp4)和“轻帧素材”文件夹。参见[导出成片](../轻帧-录后选择预览.mp4)和[游戏转向对比](../轻帧-游戏转向对比.mp4)。

## 编译和打包

使用 Visual Studio 2022 的“使用 C++ 的桌面开发”、MSVC x64 和 Windows 11 SDK 10.0.26100。需要 SDK 自带的 C++/WinRT 头文件、`fxc.exe` 和 `rc.exe`。以本目录为当前目录，在 PowerShell 中运行以下命令。

```powershell
.\build.cmd
```

可用 `.\build.cmd "$PWD\build\release"` 指定输出目录。脚本通过 vswhere 定位工具链，编译 HLSL，嵌入图标、版本信息和清单，以 C++20、/O2、/MT 生成单个程序。该文件作为安装包的应用组件。可用 `.\tools\icon.ps1` 重新生成图标。

只有制作 MSI 时才需要 [WiX 工具集 3.14.1](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm)。将下面的示例目录换成包含 candle.exe、light.exe 和 WixUIExtension.dll 的目录。默认读取上面编译的 `build\QingFrame.exe`。

```powershell
.\tools\package.ps1 -CompilerFolder 'C:\Tools\wix314'
.\tests\installer.ps1 -Package '.\build\QingFrame-1.5.0-x64.msi'
```

检查脚本使用受限安装会话，验证系统版本条件、当前用户安装范围、快捷方式和升级时的默认值，检查完成页的用户启动操作。该按钮使用 [Windows Installer Type 18](https://learn.microsoft.com/en-us/windows/win32/msi/custom-action-type-18) 调用安装完成后的程序，只与完成页的[按钮事件](https://learn.microsoft.com/en-us/windows/win32/msi/doaction-controlevent)关联。测试不执行安装、注册或启动操作。要发布下一版本，请同步调整 `src/app.rc`、打包脚本版本号及安装测试里的预期值，更新 `tools/QingFrame.wxs` 的 Product Id，保留 UpgradeCode。需要签名时先签程序，再打包并签 MSI，最后重新计算校验值。

## 程序结构

| 所在文件 | 职责 |
| --- | --- |
| `src/main.cpp`、`ui.cpp`、`actions.cpp`、`views.cpp` | 单实例启动、消息循环、录制和导出状态、快捷键、托盘、拖入视频与工程及各页面交互 |
| `src/sketch.cpp`、`sketch.hpp`、`raster.hpp` | 录制画布、工具与按键、分块笔刷栅格化、两页独立历史和局部刷新 |
| `src/draw.cpp`、`picker.cpp` | Direct2D 和 DirectWrite 绘制，按显示器 DPI 缩放，选区使用物理像素坐标 |
| `src/recorder.cpp`、`graphics.cpp`、`screen.hlsl` | 采集帧池、时间调度、画面裁切、点击效果、镜头移动、画中画和 NV12 色彩转换 |
| `src/audio.cpp`、`camera.cpp` | WASAPI 回环与麦克风混音、重采样、限幅、异步读取摄像头 |
| `src/movie.cpp` | Media Foundation 封装 H.264 和 AAC，优先尝试 D3D11 表面，初始化或首帧失败时重试软件编码 |
| `src/smooth.cpp`、`audio_lead.hpp` | 按源时间戳映射所选的输出帧率、处理音频、导出暂停和取消、成片校验 |
| `src/flow.cpp`、`flow.hlsl`、`objects.hpp`、`rigid.hpp` | 切镜检测、跨尺度块匹配、滚动和局部前景追踪、估算中间画面 |
| `src/view_motion.hpp`、`turn.hlsl` | 相机旋转与视场角估计、屏幕固定元素、局部视差校正与透视重投影 |
| `src/ls_local.cpp` | 查找用户已安装的可选引擎，核对资源并调度 D3D11 计算 |
| `src/focus.cpp`、`studio.cpp`、`gif.hpp` | 独立指针轨道、轨迹和工程校验、镜头时间线、遮挡、预览、撤销重做与 GIF 生成 |
| `src/pointer.cpp` | 导入鼠标图案、校准热点、选择点击、记录默认图案 |
| `src/wallpaper.cpp`、`decor.cpp` | 本地文件和 Wallpaper Engine 素材检索、构图、画布设置和项目预览 |
| `src/files.cpp`、`editor.cpp` | 设备和窗口目标检查、偏好设置、视频预览、PNG、文件管理和 Windows.Media.Editing 精确裁剪 |
| `tests/` | 录制流程、画面合成、混音和补帧验证 |

### 绘画与录制合成

- 只有打开绘画工具时才创建分层窗口和画布。窗口坐标与被录区域的物理像素对齐。窗口录制会跟随位置和大小，标注的几何坐标按画面宽高归一化。退出绘画后，遗留的屏幕笔迹允许点击穿透。
- 用距离计算绘制带抗锯齿的圆头线段。活动笔画按需保存 64 × 64 像素块，用单笔最大覆盖率混合荧光笔。不同手势可以叠色。移动箭头、矩形或椭圆会先还原旧草图。每页历史超过 768 个操作或 18 万个采样点时，把较早内容合并为底图以控制占用。
- 悬浮条和画布窗口请求从 Windows 图形捕获中排除。画布的命中测试使用极低的非零透明度，导出前会移除空白处的命中标记。录制线程按需上传合并后的更新矩形，着色器在源画面内叠加笔迹，最后合成布局与摄像头。笔迹不依赖目标窗口支持绘画，不写入原应用。
- 白板提供不透明底色。绘画时暂停指针轨迹、点击和摄像机跟随的触发。标注写入 MP4，录后工程保持原有格式。停止时释放临时画布和历史。

### 录制时的资源使用

- 通过 Windows Graphics Capture 获取所选显示器或窗口的纹理。自定义区域在对应显示器上裁切，采样坐标限制在区域内。只保留最新帧并限制帧池大小。系统提供 [MinUpdateInterval](https://learn.microsoft.com/en-us/uwp/api/windows.graphics.capture.graphicscapturesession.minupdateinterval?view=winrt-26100) 时，为高刷新率设备设定最小取帧间隔。
- 画面合成和像素格式转换由 D3D11 完成。硬件编码路径尽量直接提交 NV12 表面。软件编码路径也使用图形管线合成。关闭“优先硬件编码”不会关闭 Direct3D。
- 以 100 纳秒为时基，把两个声音端点按时间戳对齐，每次混合 10 毫秒为 48 kHz 双声道。暂停会清空声音缓冲，恢复时调整起始时钟。若画面处理超时，时间戳随实际经过的时间前进，避免整段播放变慢。
- 原片和副本采用不同文件名。在同一文件夹内先写临时文件，再以不覆盖现有文件的方式发布。磁盘空间不足、设备断开时尝试结束录制并封装已有内容。没有实现异常断电恢复。

### 离线补帧

`Options::smoothFps` 持久化默认目标，`App::clipFps` 只跟随当前视频，开始导出后使用独立配置。把 29.97 与 30、59.94 与 60 等相近值视为同一档。普通剪辑、原帧率工程导出和 GIF 导出各自保留原有时间处理逻辑。

1. 独立打开已保存的 MP4。系统解码视频，按有效显示区域处理 H.264 解码器的行对齐填充。将首个可见视频样本归零，按输出序号计算目标时刻，避免逐帧累加四舍五入误差。
2. 对前后两张真实画面检测切镜和相同像素。相同画面复用纹理，明显切换与超过 250 毫秒的空档不跨帧混合。输出时间与源时间重合时使用真实画面。
3. 对需要插值的位置构建多层纹理，由粗到细寻找前后对应的图像块。对滚动窗口和小块独立运动补充位移候选，根据两侧颜色误差、邻近运动与遮挡情况进行局部取舍。没有足够证据时优先保留可信的原图细节。同一对源帧间有多个输出时刻时，内置引擎复用这对源帧的运动估计，按目标时刻计算不同的位移和相机姿态。
4. 重新编码画面。普通 AAC 尽量直接传递压缩包，对单一完整 AAC 包的起始补偿进行校正。其他可解码音轨尝试转为立体声 AAC。仅处理第一路视频及第一路音频。音频包和视频帧的时间粒度不同，容器时长可能相差少量毫秒。
5. 回读输出视频，检查可解码性、帧率、音轨存在性和容器时长，然后发布独立副本。取消会清理本次补帧的临时文件。暂停会保留当前进程的解码及编码状态，退出后无法断点续作。

### 游戏转向和可选引擎

- 内置引擎对分布在画面不同位置的特征进行匹配，拟合三维旋转和视场角变化。拟合可靠时结合邻近时刻的变化估计中间姿态，沿视线投影回原图。局部搜索修正近景视差，结合多帧一致性另行判断准星等固定元素。低置信度画面沿用普通运动估计。
- 对视差明显的转向，从前后两侧各估计一张位移图，在中间相机视角下检查对应关系。先按较低分辨率搜索，再细化到半分辨率。近景边缘两侧运动不一致时，分别检查前景与背景的候选位移，优先采用可见且双向匹配可靠的来源。纯旋转等视差较小的情况跳过额外搜索。
- 从 1.3 起利用邻帧的方向与角速度变化约束转向开始、结束和反向时的中间位置。场景中有多层运动、全局相机拟合不稳时，用多个尺度检查局部运动和静止区域，对独立移动的物体增加色彩匹配。转向保护会在可靠性不足时退回局部插值。对小字、半透明界面和遮挡边缘仍有误判。
- 额外两张历史纹理只用于补充新显露区域。超过 2,304,000 像素的输入对这两张纹理降采样，控制额外的显存占用。这一上限不包括解码、输出、运动估计及编码缓存。
- 默认使用内置引擎。可选 LSFG 仅在用户自行安装且资源兼容时启用。查找 Steam 安装位置或用户选择的目录，以数据资源方式打开 Lossless.dll，校验 25 段着色器的格式、长度和整体 SHA-256，匹配后在本进程创建计算着色器。轻帧自行调度多尺度计算，不运行该 DLL 的入口，不把资源写入文件。安装包和源码中均不附带第三方程序、DLL 或着色器。
- 目前验证过的本机版本是 Lossless Scaling 3.2.2.0。识别条件是资源指纹。选中 LSFG 后，“快速转向保护”默认继续由轻帧处理可靠识别的转向。关闭保护可以单独试用本机引擎，切镜、静止和长间隔保护依然生效。资源不兼容或初始化失败时会提示并使用内置方式。离线解码、色彩、帧调度及编码与官方应用实时运行时不同。

### 录后选择、鼠标和背景布局

1. 新配置默认使用[录后选择](docs/review.png)。旧的直接录制配置保留。录后模式将录制区内的归一化指针坐标、点击和手动标记写入原片旁的工程，暂停时间不计入轨迹。普通点击默认只作标记。精简生成限制普通点击的间隔，同一区域额外抑制重复触发。直接录制与实时放大不保存指针轨迹。
2. 工程时间线使用原片坐标，放大、指针、点击反馈和遮挡按导出时刻计算。点击瞬间保留真实坐标，平滑轨迹不跨越暂停或离开画面的间隔。遮挡优先。自定义鼠标导入后按比例缩至最长边 256 像素以内，以预乘透明度的 BGRA 像素、热点和缩放值嵌入工程。[校准面板](docs/importCursor.png)允许按像素调整。只有明确选择用于以后录制，才在设置目录保存 `pointer.qfp`。
3. 编辑模式以原片做运动估计，完成插值后再绘制剪裁后的画面、指针、遮挡和背景。视频背景按时间戳静音循环，成片跟随主视频音轨。自定义画布等比放置画面。录制布局在直接录制中合入原片。Windows 壁纸和 Wallpaper Engine 素材从本机读取。网页、场景等只读取可用的静态预览，不运行项目内容。
4. 原片 `demo.mp4` 与 `demo.mp4.qfz` 配对。外部背景另存至原片旁的“轻帧素材”目录。按文件内容和格式复用副本。工程存储摘要和格式编号，加载时从工程所在目录定位，打开时核对大小和采样指纹。缺失素材时应重新选择。裁剪可保留配套轨道和视频背景的时间偏移。
5. 兼容 1.1、1.2 和 1.3 工程。旧版写入画面的特效和游戏自己绘制的鼠标不能单独移除。新版工程应在 1.3 或更新版本编辑。保存工程不改动原片。**分享前检查导出的副本。原片、轨迹和素材原文件可能包含隐私。**

## 复现测试

在已登录的 Windows 桌面运行以下脚本。脚本在 `build\qa` 编译测试程序并保存日志。录制目标是测试进程创建的动画窗口，真实音频设备和摄像头开关均关闭。偏好写入单独的测试目录。用 `-BuildFolder` 可指定其他目录。测试目录内的固定文件名会复用。

```powershell
.\tests\run.ps1
.\tests\run.ps1 -Endurance
```

- 默认运行 basic、workflow、studio、layout、pointer、display、board、rates、ui，检查软硬件编码、录制暂停、合成、模拟混音、切镜、补帧、导出暂停与取消、裁剪、轨迹、镜头、工程和 GIF。ui 在 `build\qa\ui` 生成离屏界面图。
- display 在隔离桌面操作测试窗口，检查 DPI、外观、最大化、还原、时间线、键盘选帧率和实际导出。rates 验证全部 16 档预设、自定义 113 帧、工程合成、声音、软件编码、高帧率跳转和无效目标。
- board 录制测试进程自己的几何课件窗口，模拟画笔、箭头、椭圆、荧光笔和白板操作，解码原片检查遮挡及笔迹位置，检查鼠标轨迹与放大触发点。display 还在独立桌面验证透明区域命中、退出后穿透、窗口跟随、4K 画布与资源回收。
- `-Endurance` 额外录制一分钟 1280 × 720 的动态窗口，验证定时停止、30 → 60、原生 60 帧和软件编码。
- 将自备测试素材放入 `build\qa\test-clips\inputs` 后可运行 `.\tests\run.ps1 -Offline`。请使用扩展名为小写 .mp4 且帧率低于测试目标的素材。离线测试默认 60 帧/秒，可用测试进程的环境变量 `QF_TEST_TARGET_FPS` 指定目标，副本存入 `build\qa\test-clips\converted`。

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

录制工具的需求调研核对了 [Cap 0.7.1 的实时画笔说明](https://github.com/CapSoftware/Cap/blob/cap-v0.7.1/apps/desktop-gpui/src/live_draw.rs#L1-L49) 和 [Recordly 2.0.0 的录后标注类型](https://github.com/webadderallorg/Recordly/blob/v2.0.0/src/components/video-editor/types.ts#L445-L512)。轻帧的 Windows 画布、笔刷栅格化与录制合成独立实现。

参考 [Recordly 的演示效果说明](https://raw.githubusercontent.com/webadderallorg/Recordly/main/README.zh-CN.md) 和 [Cap Studio](https://cap.so/docs/recording/studio-mode) 的录制、缩放和编辑流程，独立编写界面、图标、录制、编辑与内置补帧代码。可选引擎的兼容思路参考了 [WinNative 的 LSFG 互操作说明](https://github.com/WinNative-Emu/WinNative/blob/main/docs/lsfg-frame-generation.md) 和 [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk)。轻帧仅处理用户选择的文件，无需对游戏进程进行操作。
