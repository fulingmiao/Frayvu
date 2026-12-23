# WinkNyaMedia 1.10.1

`WinkNyaMedia.dll` 为 WinkNya 提供本地 HEVC 和 AV1 编解码、AAC 处理与 MP4 读写。主程序通过 `api.hpp` 声明的接口按需加载同目录下的库，入口为 `WinkNyaMedia`。主程序和库各自管理内存，视频时间戳采用 100 纳秒单位。常规 H.264 录制直接使用 Windows 媒体组件。

## 构建与替换

在 Windows x64 安装 Visual Studio 2022 的桌面 C++ 工具链、Windows 11 SDK、CMake、Ninja、Git for Windows（默认目录）、Python 3 和 pip。以下命令在 `outputs\QingFrame` 执行。MSYS 和 MSVC 混合构建使用不含空格的 ASCII 工作路径，建议首次使用空目录。

```powershell
.\codecs\build.ps1 -WorkFolder 'C:\WinkNyaBuild'
.\build.cmd
.\tests\run.ps1 -BuildFolder "$PWD\build\qa"
```

- 脚本优先读取仓库根目录的 `vendor`，可以用 `-ArchiveFolder` 指定缓存。缺少的源文件和工具会按 `build.ps1` 里的版本下载并核对 SHA-256。Meson 1.9.1 通过 pip 装入工作目录。NASM 和 GNU Make 只参与编译。
- `dav.cmd` 构建 dav1d，`core.cmd` 构建 libaom 与 Kvazaar，`codecs.cmd` 调用 `build-ff.sh` 编译 FFmpeg，`link.cmd` 生成独立媒体库，`notices.ps1` 汇总许可文本。构建日志保存在工作目录的 `dav.log`、`aom.log`、`kvz.log` 和 `ffbuild.log`。
- 完整源码包保留原始依赖压缩包。`build-ff.sh` 复制并调整 FFmpeg 的 configure 脚本以识别本地化 MSVC 输出，禁用网络、命令行程序和无关组件。`pkg-lite` 为固定的本地库提供编译参数。
- 修改 `media.cpp` 后可以复用前一次的静态库，按下面的命令重新链接。使用其他实现时需保留相同 ABI，或同步更新 `api.hpp`、`src/codec.cpp` 与版本号。替换前退出程序，在开发构建目录中保存并替换同名 DLL，随后运行编码测试。运行时无需依赖源码、编译工具或开发机路径。

```powershell
.\codecs\link.cmd 'C:\WinkNyaBuild\stage' "$PWD\build\media"
.\codecs\notices.ps1 -Source 'C:\WinkNyaBuild'
.\build.cmd
```

## 依赖与许可

WinkNyaMedia 按 GNU LGPL 2.1 或更新版本分发。完整许可和版权说明在安装目录的 `ThirdParty.txt` 中，依赖各自的许可文本保留在所附原始源码内。允许为调试修改而对该库进行逆向工程。可参阅 [FFmpeg 的许可说明](https://ffmpeg.org/legal.html)。

| 本次使用的组件 | 功能 |
| --- | --- |
| [FFmpeg 9.1](https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz) | MP4、AAC、HEVC 解码、颜色转换和编码接口 |
| [Kvazaar 2.3.2](https://github.com/ultravideo/kvazaar/tree/v2.3.2) | HEVC 软件编码 |
| [libaom 3.15.3](https://aomedia.googlesource.com/aom/) | AV1 软件编码，8 位实时配置 |
| [dav1d 1.5.5](https://code.videolan.org/videolan/dav1d) | AV1 解码 |
| [nv-codec-headers 13.0.19.0](https://github.com/FFmpeg/nv-codec-headers/tree/n13.0.19.0) | NVIDIA 硬件编码接口声明 |

[WinkNya-1.10.1-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.10.1/WinkNya-1.10.1-source.zip) 包含本版应用、媒体库及上述五个依赖的对应源码，可核对 [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.10.1/WinkNya-1.10.1-source.sha256)。应用、库和各第三方依赖的许可范围分别以各自声明为准。
