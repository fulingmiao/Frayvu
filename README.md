# Frayvu

[项目任务与进度](outputs/Frayvu-项目任务.md) · [录屏版](outputs/QingFrame/README.md) · [实时补帧版](outputs/FrayvuLive/README.md)

两个应用共用根目录的 Git 仓库。源码、构建脚本、测试、使用说明和任务清单随提交保存。安装包、私人录屏、原始测试素材和 `work/` 下的临时文件留在本机。新增源码请放在对应应用目录内。

## Frayvu Live　实时窗口补帧

[使用与构建](outputs/FrayvuLive/README.md) · [验证记录](outputs/FrayvuLive/docs/验证记录.md) · [1.1.0 Windows x64 安装包](outputs/FrayvuLive-1.1.0-x64.msi) · [互动对照](outputs/实测/FrayvuLive-1.1.0-实测/画面对照.html) · [逐帧实测](outputs/实测/FrayvuLive-1.1.0-实测/验证结果.html)

独立运行。支持 2、3、4 倍和目标帧率，可按应用选择补帧显卡。默认用 **Ctrl + Alt + G** 启停，**Ctrl + Shift + End** 紧急停止。1.1.0 改进快速转向时的界面与边缘保护，并在自动与精细档加入细长物体追踪。可通过 Git 标签 `live-v1.1.0` 和 `live-v1.0.0` 找回两个版本的源码。

## Frayvu　录屏与剪辑

[项目源码与构建方法](outputs/QingFrame/README.md) · [使用说明](outputs/使用说明.md) · [测试记录](outputs/QingFrame/docs/测试记录.md)

录屏版的源码位于 `outputs/QingFrame/`，包括 Windows 安装项目、测试和文档。安装包、录屏文件、测试素材与临时构建目录留在 Git 之外。文档里部分示例和安装包链接指向本地交付文件，在单独检出的历史目录中可能不可用。

## 1.8.0 分类保存、视频编码与补帧

[Windows x64 安装包](outputs/Frayvu-1.8.0-x64.msi) · [安装包校验值](outputs/Frayvu-1.8.0-x64.sha256) · [源代码与构建依赖](outputs/Frayvu-1.8.0-source.zip)

**设置 → 通用 → 保存与分类** 默认按录制方式、内容和开始日期整理文件。可以固定主题、隐藏内容名或使用旧版平铺方式。**设置 → 录制 → 视频编码** 可以为原片和副本分别选 H.264、HEVC 或 AV1。录后补帧已集成 Frayvu Live 1.1 的运动估计以及录后转向预判。详见[实测与限制](outputs/QingFrame/docs/测试记录.md)。

## 1.7.0 白板课件与录制快捷键

Frayvu 是轻帧录屏的新名称，沿用旧版的安装升级标识和工程兼容路径。蓝色界面保留独立白板入口。普通录制使用精简悬浮条，点红底白方块停止并保存。白板可先导入图片、PowerPoint、Word 和 PDF，逐页书写再开始录制。默认只录板书。按 **Ctrl + Alt + R** 开始或停止，可在 **设置 → 通用 → 全局快捷键** 改成两组独立的按键。参见[界面和验证数据](outputs/QingFrame/docs/测试记录.md)。

## 查看或回退版本

在项目根目录打开 PowerShell。先用 `git status --short --branch` 查看当前分支和本地修改，`git tag --list --sort=-v:refname` 列出版本，`git log --oneline --decorate --graph` 查看记录。

要对照旧版并保留手头所有修改，可以将指定版本检出到一个新的同级目录。下面的例子使用 1.7.0。

```powershell
git worktree add --detach ..\Frayvu-v1.7.0 v1.7.0
```

要基于旧版继续开发，可在新目录中运行 `git switch -c codex/restore-1.7.0`。若只需要一份可复制的历史源码，可在主项目运行 `git archive --format=zip --output=..\Frayvu-v1.7.0-source.zip v1.7.0`。已安装的应用不会因切换 Git 版本而改变。

如果尚未配置 Git 作者，提交前请为当前仓库设置自己的 `user.name` 和 `user.email`。需要把当前分支的项目内容恢复到某个版本时，先确认工作区干净，保存自己的改动。下列命令先新建分支，再恢复项目并检查差异。在检查结果符合预期后提交，新旧历史都会保留。

```powershell
git switch -c codex/rollback-1.7.0
git restore --source=v1.7.0 --staged --worktree -- README.md outputs/QingFrame outputs/使用说明.md
git diff --cached --stat
git commit -m "将 Frayvu 项目恢复到 v1.7.0"
```

## 版本来源

- `v1.0.0` 至 `v1.4.0` 按版本顺序从本机发布存档导入。提交时间为导入时间。1.0.0 读取归档并比对留存的项目文件，1.1.0 至 1.4.0 逐项核对发布清单中的 SHA-256。后续功能按开发步骤提交。
- 建仓时未配置远程仓库。需要独立备份时，可运行 `git bundle create ..\Frayvu-backup.bundle --all` 和 `git bundle verify ..\Frayvu-backup.bundle`。把备份文件保存在其他磁盘可防止本盘损坏。恢复到新目录可用 `git clone ..\Frayvu-backup.bundle ..\Frayvu-recovered`。
