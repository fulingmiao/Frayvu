# Frayvu

Windows x64 录屏、白板讲解和实时窗口补帧。两款程序各自安装，均可在本地独立运行。

[提交反馈](https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml) · [已有问题](https://github.com/fulingmiao/Frayvu/issues) · [使用说明](outputs/使用说明.md) · [录屏版构建](outputs/QingFrame/README.md) · [实时补帧版构建](outputs/FrayvuLive/README.md) · [开发进度](outputs/Frayvu-项目任务.md)

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="outputs/QingFrame/docs/dark.png">
    <img src="outputs/QingFrame/docs/home.png" alt="Frayvu 录制首页" width="41%">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="outputs/FrayvuLive/docs/home-dark150.png">
    <img src="outputs/FrayvuLive/docs/home150.png" alt="Frayvu Live 窗口补帧" width="55%">
  </picture>
</p>

## 录屏与剪辑 · Frayvu 1.9.0

- 在[全屏](outputs/QingFrame/docs/100.png)、[窗口](outputs/QingFrame/docs/windowHome.png)、[区域](outputs/QingFrame/docs/areaHome.png)或[白板](outputs/QingFrame/docs/boardHome100.png)之间切换。默认按 **Ctrl + Alt + R** 启停录制，也可以分别设置两个快捷键。普通悬浮条用红底白方块停止并保存。
- 白板支持提前导入图片、PowerPoint、Word 或 PDF，逐页批注。默认仅录板书。录屏结束后可在[编辑器](outputs/QingFrame/docs/review100.png)里选择放大时段、鼠标图案、点击效果和背景。
- 原片、工程和导出副本默认按方式、内容与录制日期归档。支持 H.264、HEVC、AV1 和录后补帧。先稳定录制 30 帧，再导出 60 帧即可保留原有播放速度。

[界面与操作](outputs/QingFrame/README.md) · [媒体库构建](outputs/QingFrame/codecs/README.md) · [测试与限制](outputs/QingFrame/docs/测试记录.md)

## 实时补帧 · Frayvu Live 1.2.0

先选择窗口，或切到游戏后按 **Ctrl + Alt + G**。建议从固定 2 倍和自动画质开始。也可指定目标帧率或选择独立的补帧显卡。**Ctrl + Shift + End** 紧急停止。新版跟随 Windows 明暗主题，长窗口名自动获得更宽的显示空间。运动估计沿用 Live 1.1。

[设置与显卡](outputs/FrayvuLive/docs/settings.png) · [运行统计](outputs/FrayvuLive/docs/report.png) · [实测记录](outputs/FrayvuLive/docs/验证记录.md)

## 提交反馈

在 Frayvu 首页右下角或 Frayvu Live 顶部点 **反馈**，用自己的 GitHub 账号填写标题、问题或建议，再提交。也可以从这里打开[录屏版反馈表单](https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml&build=Frayvu%201.9.0&title=%5BFrayvu%5D%20)或[实时补帧版反馈表单](https://github.com/fulingmiao/Frayvu/issues/new?template=feedback.yml&build=Frayvu%20Live%201.2.0&title=%5BFrayvu%20Live%5D%20)。

**Issue 对所有人公开。** 软件只填入产品名称和版本。不会自动上传日志、录屏、工程或设备信息。附图前请先遮住私人信息。

## 项目文件

`main` 保存两款应用的源码、构建脚本、测试与文档。完整构建录屏版时，保留相邻的 `outputs/FrayvuLive` 目录。安装包、原始录屏、视频工程、测试视频、签名密钥和 `work/` 临时目录保留在本机。使用说明里标注的安装包与本地示例路径对应交付目录，单独克隆时请按各应用的构建方法生成程序。

本轮版本标签为 `v1.9.0` 和 `live-v1.2.0`。上一版标签分别为 `v1.8.0` 和 `live-v1.1.0`。

## 查看或回退版本

在项目根目录打开 PowerShell。先用 `git status --short --branch` 查看当前分支和本地修改，`git tag --list --sort=-v:refname` 列出版本，`git log --oneline --decorate --graph` 查看记录。

要对照旧版并保留手头所有修改，可以将指定版本检出到一个新的同级目录。下面的例子使用 1.8.0。

```powershell
git worktree add --detach ..\Frayvu-v1.8.0 v1.8.0
```

要基于旧版继续开发，可在新目录中运行 `git switch -c codex/restore-1.8.0`。若只需要一份可复制的历史源码，可在主项目运行 `git archive --format=zip --output=..\Frayvu-v1.8.0-source.zip v1.8.0`。已安装的应用不会因切换 Git 版本而改变。

如果尚未配置 Git 作者，提交前请为当前仓库设置自己的 `user.name` 和 `user.email`。需要把当前分支的项目内容恢复到某个版本时，先确认工作区干净，保存自己的改动。下列命令先新建分支，再恢复项目并检查差异。在检查结果符合预期后提交，新旧历史都会保留。

```powershell
git switch -c codex/rollback-1.8.0
git restore --source=v1.8.0 --staged --worktree -- README.md outputs/QingFrame outputs/FrayvuLive outputs/使用说明.md
git diff --cached --stat
git commit -m "将两款程序的源码及说明恢复到 v1.8.0"
```

## 版本来源

- `v1.0.0` 至 `v1.4.0` 按版本顺序从本机发布存档导入。提交时间为导入时间。1.0.0 读取归档并比对留存的项目文件，1.1.0 至 1.4.0 逐项核对发布清单中的 SHA-256。后续功能按开发步骤提交。
- 需要独立备份时，可运行 `git bundle create ..\Frayvu-backup.bundle --all` 和 `git bundle verify ..\Frayvu-backup.bundle`。把备份文件保存在其他磁盘可防止本盘损坏。恢复到新目录可用 `git clone ..\Frayvu-backup.bundle ..\Frayvu-recovered`。
