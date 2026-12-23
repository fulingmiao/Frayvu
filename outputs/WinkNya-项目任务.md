# WinkNya 项目任务交接

整理于 2026 年 12 月 23 日，来自对话「设计轻便易用的录屏软件」。在[仓库根目录](../README.md)继续开发，录屏版和实时补帧版共用一个 Git 仓库。

## 从哪里接着做

| 工具 | 当前版本 | 开发与验证 | Windows x64 安装包 |
| --- | --- | --- | --- |
| WinkNya 录屏和剪辑 | `v1.11.0` | [构建方法](QingFrame/README.md) · [测试记录](QingFrame/docs/测试记录.md) | [WinkNya-1.11.0-x64.msi](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) |
| WinkNya Live 实时补帧 | `live-v1.4.0` | [构建方法](FrayvuLive/README.md) · [测试记录](FrayvuLive/docs/验证记录.md) | [WinkNyaLive-1.4.0-x64.msi](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) |

多语言版的源码与界面更新见 [GitHub 主分支](https://github.com/fulingmiao/WinkNya/tree/main)。仓库和反馈均为公开。发布目录的 `WinkNya-版本历史-v1.11.0.bundle` 可还原 Git 历史，[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) 包含编解码依赖源码。两个安装包和对应的校验文件已通过 [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases) 发布。原始录屏、工程和 Git 备份仅保存在本机。

## 用户确认的方向

- 以 Windows 轻量安装版为主，停止投入免安装版。参考 Recordly、Cap 的操作体验，独立实现功能。
- 普通录制悬浮条保持精简。白板有独立入口。界面留出间距，浅色模式用黑字，主色用蓝色。
- 低配置电脑可先稳定录制，再离线补帧。实时补帧保留为独立软件。内置引擎可独立使用，兼容的 Lossless Scaling 仅供已安装用户选用。
- 重点关注快速转向的画面边缘、固定游戏界面和细长彩色物体。对比时检查局部细节、连续播放和帧时间，避免仅凭全画面平均分判断效果。

## 已实现

- 录屏版和 Live 默认跟随系统语言，可在设置顶部选择 12 种语言，分别记忆，离线可用。[GitHub 首页](../README.md)提供相同的语言选项、对应界面和下载入口。语言表在两款应用各自的 src 目录中，共享[加载代码](FrayvuLive/src/language.hpp)。修改后可在仓库根目录运行 <code>py -3.12 outputs/FrayvuLive/tests/check_languages.py</code>。

- 原 Frayvu 现名 **WinkNya**。两款程序共用[眨眼猫图标](FrayvuLive/src/brand.hpp)。录屏版沿用原有偏好、保存位置和旧版工程，Live 沿用既有应用配置。

- 全屏、窗口、区域录制，独立白板与屏幕画笔，白板可导入图片、PPT、Word 和 PDF。开始与停止键可分别调整。
- 录后选择放大时间、鼠标图案、点击效果和背景，支持自定义指针和画面布局。具体入口见[使用说明](使用说明.md)。
- 录屏按方式、内容和开录日期归档，原片、工程和衍生副本默认放在一起。可设置固定主题、隐藏内容名或恢复平铺。旧文件保留原位。主要逻辑在 [storage.cpp](QingFrame/src/storage.cpp)，回归用例在 [storage.hpp](QingFrame/tests/storage.hpp)。
- 录制与导出可分别选择 H.264、HEVC、AV1。录后补帧已接入 Live 1.1 的运动估计。Live 支持目标帧率、倍率和补帧显卡选择。
- 两款程序共用内置的[取景插画](FrayvuLive/src/portrait.jpg)和[面板绘制代码](FrayvuLive/src/portrait.hpp)。录屏版在全屏、窗口、区域和白板入口显示，Live 在目标窗口、使用说明和上次表现中显示。两款程序各自打包，显示插画不需要联网。两款应用可直接打开[公开反馈表单](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml)。版本和链接由 [feedback.hpp](FrayvuLive/src/feedback.hpp) 管理，表单位于 [feedback.yml](../.github/ISSUE_TEMPLATE/feedback.yml)。

## 待验证与可继续改进

1. **画面边缘与彩色细节**　复查快速甩镜片段 `syn_snap` 与游戏实录 `mi00` 约 3.67 秒。后者紫色细节在横纵各 5 像素容差下覆盖率达到 86.7%，仍有偏移和多余色块。保留真实中间帧作为参考。
2. **动画与游戏回归**　录屏版 1.8 已完成 15 组功能测试和 4,758 个时刻的画质对照。动画组平均亮度误差从 5.322 升至 5.332，部分高运动游戏画面也有退步。使用[逐片段结果](QingFrame/docs/补帧回归-1.8.0.csv)定位样本，分开比较 2 倍与 4 倍。两款软件各有验证记录，分别对照。
3. **兼容性**　录屏版在本机已验证安装包解包和启动、编码回读及跨编码导出。第二台实体电脑上的安装与升级、AV1 硬件编码、真实麦克风与摄像头仍需验证。当前 MSI 未签名。

原始私人录屏和动画素材保留在本机。此清单只记录测试代号与结果。
