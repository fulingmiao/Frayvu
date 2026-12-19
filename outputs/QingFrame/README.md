# 轻帧录屏 QingFrame 1.0.0

面向 Windows x64 的中文录屏工具。设计目标是用一套本地程序完成选择范围、录制、快速剪辑和离线补帧。用户可按 30 帧/秒采集，录制结束后自动或手动生成 60 帧/秒的副本。使用方法见上级目录的《使用说明.md》。

| 录屏首页 | 开启自动补帧 |
| --- | --- |
| ![首页](docs/home.png) | ![设置](docs/autoSettings.png) |

## 运行与构建

使用 Windows 11 x64、支持 Direct3D 11 的显卡和可用的系统媒体组件。已在 Windows 11 x64 验证。摄像头和麦克风需具备 Windows 访问权限。使用现成 EXE 无需 Visual Studio、浏览器内核、FFmpeg、网络服务或外部推理模型。

源码构建环境为 Visual Studio 2022 的“使用 C++ 的桌面开发”、MSVC x64 和 Windows 11 SDK 10.0.26100。需要 SDK 自带的 C++/WinRT 头文件、`fxc.exe` 和 `rc.exe`。在本目录的 PowerShell 运行下列命令。

```powershell
.\build.cmd
.\build\QingFrame.exe
```

可用 `.\build.cmd "$PWD\build\release"` 指定输出目录。脚本通过 vswhere 定位工具链，把 HLSL 编译为字节码头文件，把程序图标、版本信息和清单嵌入程序，再用 C++20、/O2 和 /MT 生成单个 EXE。交付版将 QingFrame.exe 改名为“轻帧录屏.exe”。当前版本没有代码签名。若修改图标，可用 `.\tools\icon.ps1` 从几何绘制脚本重新生成 `src\app.ico`。

## 程序结构

| 所在文件 | 职责 |
| --- | --- |
| `src/main.cpp`、`ui.cpp`、`actions.cpp`、`views.cpp` | 单实例启动、消息循环、录制和导出状态、快捷键、托盘、拖入 MP4 及各页面交互 |
| `src/draw.cpp`、`picker.cpp` | Direct2D 和 DirectWrite 绘制，按显示器 DPI 缩放，选区使用物理像素坐标 |
| `src/recorder.cpp`、`graphics.cpp`、`screen.hlsl` | 采集帧池、时间调度、画面裁切、点击效果、镜头移动、画中画和 NV12 色彩转换 |
| `src/audio.cpp`、`camera.cpp` | WASAPI 回环与麦克风混音、重采样、限幅、异步读取摄像头 |
| `src/movie.cpp` | Media Foundation 封装 H.264 和 AAC，优先尝试 D3D11 表面，初始化或首帧失败时重试软件编码 |
| `src/smooth.cpp`、`audio_lead.hpp` | 按源时间戳映射 60 帧时间线、处理音频、导出暂停和取消、成片校验 |
| `src/flow.cpp`、`flow.hlsl`、`objects.hpp`、`rigid.hpp` | 切镜检测、跨尺度块匹配、滚动和局部前景追踪、估算中间画面 |
| `src/files.cpp`、`editor.cpp` | 设备和窗口目标检查、偏好设置、视频预览、PNG、文件管理和 Windows.Media.Editing 精确裁剪 |
| `tests/` | 录制流程、画面合成、混音和补帧验证 |

### 录制时的资源使用

- 通过 Windows Graphics Capture 获取所选显示器或窗口的纹理。自定义区域在对应显示器上裁切，采样坐标限制在区域内。只保留最新帧并限制帧池大小。系统提供 [MinUpdateInterval](https://learn.microsoft.com/en-us/uwp/api/windows.graphics.capture.graphicscapturesession.minupdateinterval?view=winrt-26100) 时，为高刷新率设备设定最小取帧间隔。
- 画面合成和像素格式转换由 D3D11 完成。硬件编码路径尽量直接提交 NV12 表面。软件编码路径也使用图形管线合成。关闭“优先硬件编码”不会关闭 Direct3D。
- 以 100 纳秒为时基，把两个声音端点按时间戳对齐，每次混合 10 毫秒为 48 kHz 双声道。暂停会清空声音缓冲，恢复时调整起始时钟。若画面处理超时，时间戳随实际经过的时间前进，避免整段播放变慢。
- 原片和副本采用不同文件名。在同一文件夹内先写临时文件，再以不覆盖现有文件的方式发布。磁盘空间不足、设备断开时尝试结束录制并封装已有内容。没有实现异常断电恢复。

### 离线补帧

1. 独立打开已保存的 MP4。系统解码视频，按有效显示区域处理 H.264 解码器的行对齐填充。将首个可见视频样本归零，按输出序号计算目标时刻，避免逐帧累加四舍五入误差。
2. 对前后两张真实画面检测切镜和相同像素。相同画面复用纹理，明显切换与超过 250 毫秒的空档不跨帧混合。输出时间与源时间重合时使用真实画面。
3. 对需要插值的位置构建多层纹理，由粗到细寻找前后对应的图像块。对滚动窗口和小块独立运动补充位移候选，根据两侧颜色误差、邻近运动与遮挡情况进行局部取舍。没有足够证据时优先保留可信的原图细节。
4. 重新编码画面。普通 AAC 尽量直接传递压缩包，对单一完整 AAC 包的起始补偿进行校正。其他可解码音轨尝试转为立体声 AAC。仅处理第一路视频及第一路音频。音频包和视频帧的时间粒度不同，容器时长可能相差少量毫秒。
5. 回读输出视频，检查可解码性、帧率、音轨存在性和容器时长，然后发布独立副本。取消会清理本次补帧的临时文件。暂停会保留当前进程的解码及编码状态，退出后无法断点续作。

关键限制包括快速遮挡、运动模糊、透明叠层和极小文字可能出现伪影。60 帧输出只表示时间线采样率，无法恢复录制时没有采到的细节。剪辑与补帧都可能重新编码视频。画中画、涟漪和镜头运动在录制时直接合成，没有单独的后期编辑轨道。

## 复现测试

详见[本机验证记录](docs/测试记录.md)，包含运行环境、实测数字、未覆盖范围和交付文件校验值。

在已登录的 Windows 桌面，以本目录为当前目录运行下列脚本。脚本在 `build\qa` 下编译独立测试程序和保存日志。测试会短暂创建本程序自己的动画窗口及悬浮条。所有录制目标都是测试进程自己创建的窗口，真实声音和摄像头开关均关闭。测试偏好写到单独的 `test-config`。

```powershell
.\tests\run.ps1
.\tests\run.ps1 -Endurance
```

- 默认执行 basic、workflow、ui。包括 GPU 与软件编码、暂停排除、PNG 和方向色块、合成双声道、重采样与单独静音、模拟裁切及摄像头镜像、移动色块中点、切镜、剪辑、自动补帧、导出暂停和取消。ui 在 `build\qa\ui` 产生离屏界面图，供人工对照。
- `-Endurance` 额外录制一分钟 1280 × 720 的动态测试窗口，验证定时停止、30 → 60 导出、原生 60 帧和软件编码。不同显卡、驱动和并行任务会影响速度。
- 要验证自选素材，可把自备的普通 MP4 放入 `build\qa\test-clips\inputs`，运行 `.\tests\run.ps1 -Offline`。它将逐个处理其中扩展名为小写 .mp4 的文件，副本存入 `build\qa\test-clips\converted`。该选项要求至少一段素材。
- 按需指定 `-BuildFolder` 可把全部测试文件隔离在空目录。测试文件及日志会保留，便于复核。固定测试文件名会在该目录中复用。

## 参考范围与独立实现

交互思路参考了 [Recordly 对缩放和演示效果的说明](https://raw.githubusercontent.com/webadderallorg/Recordly/main/README.zh-CN.md) 以及 [Cap 的快速录制和编辑流程](https://cap.so/)。补帧方向参考了本机 Lossless Scaling 的倍帧设置和 [开发者公开的 LSFG 更新说明](https://store.steampowered.com/oldnews/?appgroupname=Lossless+Scaling&appids=993090&feed=steam_community_announcements&l=schinese)。

本项目的界面、图标、录制和补帧逻辑为独立编写。未使用这三款应用的源码片段、界面资源、可执行文件、模型或 DLL。轻帧采用文件到文件的处理方式，不注入游戏进程，不调用 Lossless Scaling，也不要求这些参考软件运行。

