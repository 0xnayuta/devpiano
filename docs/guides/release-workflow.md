# Release Workflow Checklist

> 用途：记录 devpiano 手工 release / tag / 打包流程。
> 更新时机：发布步骤、产物命名、验证范围或版本策略变化时。

## 1. 发布原则

- WSL 主工作树是唯一源码编辑来源。
- 正式 release 产物面向 Windows x64 与 Linux x64 双平台。
- Windows release 产物由 Windows 镜像树执行 MSVC Release 构建、手工验证和最终打包；Linux release 产物由 GitHub Actions `release.yml` 的 `release-linux-x64` job 在 `ubuntu-24.04` runner 自动构建打包。
- WSL 主工作树不执行产品 Release 构建；Linux 分发门槛由发布 runner、实际产物依赖检查及下方支持矩阵决定，不能由开发机发行版名称推导。
- 正式发布才使用 Release 构建；日常开发仍默认使用 Debug。
- tag 使用 annotated tag，格式为 `vMAJOR.MINOR.PATCH`。
- tag 推送后不重写；若已发布版本有严重问题，发布新的 patch 版本修复。
- 发布文档只记录流程和该版本说明，不替代 [`../roadmap/roadmap.md`](../roadmap/roadmap.md) 的项目状态来源。

## 2. 平台策略

### 2.1 Windows：发布平台

Windows x64 发布包（由 Windows 镜像树 MSVC Release 构建 + 手工验证 + 打包）：

```text
DevPiano-vX.Y.Z-win-x64.zip
DevPiano-vX.Y.Z-win-x64.sha256
```

Windows 发布路径：

```text
WSL 主工作树
↓ sync
Windows 镜像树
↓ MSVC Release build
Windows 手工冒烟测试
↓
zip + sha256
```

对应命令：

```bash
./scripts/dev.sh win-build --release
```

### 2.2 Linux：绿色分发（GitHub Actions 构建）

Linux 发布产物由 GitHub Actions 的 `release.yml` `release-linux-x64` job
（`ubuntu-24.04` runner）在 tag 触发时自动构建打包，格式：

```text
DevPiano-vX.Y.Z-linux-x64.tar.gz
DevPiano-vX.Y.Z-linux-x64.sha256
```

WSL 主工作树只用于源码编辑和刷新编译数据库；Linux 正式分发包使用上述 GitHub Actions 产物，不以本地 WSL Release 构建替代。

#### 2.2.1 依赖与兼容性（2026-08 查证）

- **动态依赖**：Release 产物仅动态依赖 `libasound.so.2`（ALSA）、`libfontconfig.so.1`、`libfreetype.so.6` 与基础运行库（`libstdc++` / `libm` / `libgcc_s` / `libc`）。前三者 soname 多年稳定且为桌面发行版标配，**跨发行版字体/音频兼容性无需静态化处理**。
- **glibc / libstdc++ 门槛**：产物要求目标系统 glibc ≥ 构建环境（glibc 只向后兼容）。`ubuntu-24.04` runner（glibc 2.39 / GCC 13）构建的产物门槛为 GLIBC_2.39 / GLIBCXX_3.4.32。
- **支持矩阵（glibc ≥ 2.39）**：Ubuntu 24.04 LTS+、Debian 13+、Fedora 41+、Arch / CachyOS / Manjaro 等滚动发行版。**明确放弃** glibc < 2.39 的发行版：Ubuntu 22.04 LTS（2.35，2027-04 标准支持结束）、Debian 12（2.36）、Linux Mint 21.x。
- **门槛检查**：构建后运行 `scripts/check_linux_glibc_floor.sh <DevPiano 路径>`（`readelf --version-info` 提取最大 GLIBC_/GLIBCXX_ 需求并对照支持矩阵）；门槛不达标时发布 job 失败——同时防止 runner 镜像漂移导致兼容面悄悄缩水。

#### 2.2.2 Windows 侧依赖与验证边界

Windows 产物（`DevPiano.exe`）动态链接 MSVC 运行库（`vcruntime140.dll` / `msvcp140.dll`，`/MD` 默认），目标系统需具备 **VC++ Redistributable 2015-2022**（Windows 10/11 上普及度极高，缺失时随安装包附送即可）；UCRT 为 Windows 10+ 系统组件内置。

当前 JUCE 9 本地 `juce_BasicNativeHeaders.h` 将 `WINVER` / `_WIN32_WINNT` 设为 `_WIN32_WINNT_WIN10`，目标为 Windows 10+。Windows 没有 glibc 同类门槛，但仍依赖对应 MSVC 运行库、系统 API、声卡驱动及插件；使用 `windows-latest` 构建，不把编译目标或工具链升级等同于所有系统/厂商组合已认证。

## 3. 版本号规则

版本号采用 SemVer 风格：

```text
vMAJOR.MINOR.PATCH
```

示例：

```text
v0.6.0
v0.6.1
v1.0.0
```

发布前确认：

- Git tag 为 `vX.Y.Z`。
- `CMakeLists.txt` 中 `project(devpiano VERSION X.Y.Z)` 与 tag 对齐。
- release notes 中的版本号与 tag 对齐。

## 4. 发布前检查

在 WSL 主工作树执行：

```bash
git status --short
git log --oneline -5
```

确认：

- 当前分支正确。
- 工作树干净，或只有本次发布预期内的版本 / 文档变更。
- 没有误改 `JUCE/` 子模块内容。

运行环境自检和构建准备：

```bash
./scripts/dev.sh self-check
./scripts/dev.sh wsl-build --configure-only
```

本节执行 Windows Release 构建，正式 Windows 产物只使用镜像树；Linux 正式产物由前述发布 runner 构建：

```bash
./scripts/dev.sh win-build --release
```

如怀疑 Windows Release 构建目录缓存异常，可显式重配：

```bash
./scripts/dev.sh win-build --release --reconfigure      # 删除 CMakeCache.txt 与 CMakeFiles，保留 Ninja 缓存
# 或清空 Windows Release 构建目录重建（由 scripts/win_clean_guard.sh 守卫）：
./scripts/dev.sh win-build --release --clean-win-build
```

## 5. Windows 手工冒烟测试

在 Windows 镜像树的 Release 构建产物中启动程序。产物路径以实际构建输出为准，通常位于：

```text
<WIN_MIRROR_DIR>\build-win-msvc-release\devpiano_artefacts\Release\DevPiano.exe
```

至少验证：

- 应用可启动，主窗口正常显示。
- 内置物理建模钢琴音源发声正常，可切换 fallback 正弦波。
- 电脑键盘触发 note on / note off 正常，打字击键动态力度与 Shift 极值正常，虚拟键盘显示联动正常。
- 节拍器开关（`Ctrl+M`）、状态栏节拍反馈与 Tap Tempo 正常；传输按钮不显示同频节拍呼吸灯。
- 弹奏和弦时 Qwerty HUD 徽章实时显示识别和弦与淡出。
- VST3 扫描、加载、卸载、editor 打开/关闭正常。
- 录制、回放、A-B 循环与时间轴 Seek 跳转正常。
- 当前整数 v4 `.devpiano` 保存/打开与内嵌快照正常；预设仅整数 v2，非当前格式拒绝时保留原文件与活动会话，不以迁移或删除真实数据完成验证。
- 导入 `.mid` 并播放正常。
- 音频设备重建后首音无明显异常。
- 退出应用无明显崩溃或挂起。
如本版本修改了特定功能，还应执行对应专项测试文档中的相关回归项。

## 5A. Linux 手工冒烟测试

在目标发行版（支持矩阵见 §2.2.1）上运行从 GitHub Release 下载的 Linux Release 产物；不要用 WSL 主工作树本地构建结果代替发行产物。

至少验证（核心项已于 2026-08-24 在 CachyOS 实机验证通过，对应 Phase 25-B 交互回归）：

- 应用启动，主窗口正常显示（无首帧闪烁/黑块，原子映射正常）。
- 音频设备初始化正常（ALSA / JACK 驱动，无异常报错）。
- 电脑键盘触发 note on / note off 正常，虚拟键盘显示联动正常。
- 88 键虚拟键盘鼠标点击发声、动态高亮正常。
- 节拍器、和弦 HUD 徽章与时间轴 A-B 循环/Seek 联动正常。
- CJK 字体渲染清晰（Noto Sans CJK SC / Source Han Sans 回退链），弹窗无白底/黑块。
- 焦点切换（失焦 / 窗口切换）不打断 MIDI 回放，无挂起音符（失焦 panic 已修复）。
- 窗口生命周期：创建、移动、缩放、关闭无异常（最小窗口尺寸下虚拟键盘完整可视）。
- 退出应用无明显崩溃或挂起。
待补充验证发行版：Ubuntu 24.04 LTS、Debian 13、Fedora 41（按发布节奏逐步覆盖）。

## 6. 打包流程

当前正式发布产物包含 Windows x64 zip 与 Linux x64 tar.gz 及各自 SHA256 校验文件（Windows 见下，Linux 打包见 §6.1 `--linux`，tag 触发时由 `release.yml` 自动产出双平台产物）：

```text
DevPiano-vX.Y.Z-win-x64.zip
DevPiano-vX.Y.Z-win-x64.sha256
DevPiano-vX.Y.Z-linux-x64.tar.gz
DevPiano-vX.Y.Z-linux-x64.sha256
```

Windows zip 内容包含：

```text
DevPiano.exe
CHANGELOG.md
```

Linux tar.gz 内容包含：

```text
DevPiano
CHANGELOG.md
```

### 6.1 使用 dev.sh package 自动化打包

完成对应平台手工冒烟测试（Windows 见 §5，Linux 见 §5A）后，在 WSL 主工作树中执行标准打包命令：

```bash
# 默认自动提取 CMakeLists.txt 中的版本并打包
./scripts/dev.sh package

# 或显式指定版本号
./scripts/dev.sh package --version 1.0.0

# Linux x64 本地打包（tar.gz + sha256；打包前自动执行 glibc 门槛检查）
./scripts/dev.sh package --linux
```

脚本会自动执行以下前置检查与流水线步骤：
1. **依赖检查**：按平台检查工具链——Windows 为 `wslpath`、`zip`、`sha256sum`，Linux（`--linux`）为 `tar`、`sha256sum`；
2. **版本一致性校验**：确认 `CMakeLists.txt` 版本与 `CHANGELOG.md` 中对应版本条目存在；
3. **产物校验**：按平台定位产物——Windows 为镜像树 `build-win-msvc-release/devpiano_artefacts/Release/DevPiano.exe`，Linux 为 WSL 本地 `build-wsl-clang-release/devpiano_artefacts/Release/DevPiano`，若不存在则提示先构建；
4. **归档与压缩**：创建 `dist/vX.Y.Z` 目录，复制产物（Windows `DevPiano.exe` / Linux `DevPiano`）与 `CHANGELOG.md`；Windows 执行高压缩比 zip 打包，Linux 执行 tar.gz 打包；
5. **校验和生成**：计算并生成对应平台校验文件（`DevPiano-vX.Y.Z-win-x64.sha256` 或 `DevPiano-vX.Y.Z-linux-x64.sha256`）；
6. **输出摘要与引导**：打印产物清单、SHA256 校验值及后续 `git tag` 与 `gh release create` 推荐命令。

### 6.2 产物输出结构

默认输出位于 Windows 镜像目录的 `dist/vX.Y.Z/` 下（方便 Windows 侧直接归档与分发）；使用 `--linux` 或 `--local-dist` 时输出到 WSL 本地仓库的 `dist/vX.Y.Z/`：

```text
<WIN_MIRROR_DIR>\dist\vX.Y.Z\
├── DevPiano.exe
├── CHANGELOG.md
├── DevPiano-vX.Y.Z-win-x64.zip
└── DevPiano-vX.Y.Z-win-x64.sha256
```

```text
<repo>/dist/vX.Y.Z/          （--linux / --local-dist 时；以 --linux 产物为例）
├── DevPiano
├── CHANGELOG.md
├── DevPiano-vX.Y.Z-linux-x64.tar.gz
└── DevPiano-vX.Y.Z-linux-x64.sha256
```

可选高级参数：

```bash
# 指定输出到 WSL 本地仓库下的 dist/ 目录
./scripts/dev.sh package --local-dist

# 覆盖 Windows 镜像目录路径
./scripts/dev.sh package --win-mirror-dir 'D:\projects\devpiano'
```

### 6.3 Package 脚本设计约束

- **专注打包，不隐式提交/推送**：脚本仅负责收集产物、校验版本、生成 zip 和 sha256，**明确不创建 git tag、不 push、不自动创建 GitHub Release**（保持发布决策的人工把控）；
- **平台策略**：默认打包 Windows x64 正式 Release 产物；Linux 打包需显式 `--linux`（先过 `check_linux_glibc_floor.sh` 门槛检查，本地 WSL 产物 glibc 2.43 不达标时会拒绝打包并给出指引）；
- **独立与透传**：既可通过 `./scripts/dev.sh package` 统一入口调用，也可直接运行 `./scripts/package_release.sh`。

## 7. Release notes 格式

项目使用单文件 `CHANGELOG.md`，遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/) 格式：

```markdown
# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [X.Y.Z] - YYYY-MM-DD

### Added
- ...

### Changed
- ...

### Fixed
- ...

### Known Issues
- ...
```

注意：

- `# Changelog`、Keep a Changelog 声明与 `## [Unreleased]` 保持在文件最顶部；新版本发布时把 `## [Unreleased]` 提升为 `## [X.Y.Z] - YYYY-MM-DD`，并在声明下方新增空的 `## [Unreleased]`（最新版本在 `[Unreleased]` 之下、旧版本之上）。
- 只描述本版本变化和已知问题。
- 不复制长期路线图内容。
- 不把未实现能力写成已实现能力。

## 8. Tag 与发布顺序

推荐顺序：

1. 确认工作树和版本号（`CMakeLists.txt` 版本与 tag 对齐）；
2. 在 `CHANGELOG.md` 顶部追加新版本条目；
3. 提交版本变更并推送到 `main` 分支（触发 CI 质量门禁全绿验证）；
4. 创建 annotated tag 并推送到远程（**自动触发 GitHub Actions `.github/workflows/release.yml` 自动化发布流水线**）：

   ```bash
   git tag -a vX.Y.Z -m "Release vX.Y.Z"
   git push origin main
   git push origin vX.Y.Z
   ```

5. 推送后 GitHub Actions 自动完成：
   - Windows 原生 MSVC Release 纯净构建；
   - Linux 原生 Clang Release 纯净构建（`ubuntu-24.04` runner + glibc 门槛检查）；
   - 自动打包 `DevPiano-vX.Y.Z-win-x64.zip` / `.sha256` 与 `DevPiano-vX.Y.Z-linux-x64.tar.gz` / `.sha256`；
   - 自动创建 GitHub Release，release notes 只取当前版本段，并挂载双平台分发包。

### 8.1 备用方案：本地手工打包与 CLI 发布

若需要在本地完成打包或进行离线分发，可执行本地流水线：

```bash
# 1. 本地执行打包（Windows；Linux 产物加 --linux）
./scripts/dev.sh package --version X.Y.Z
./scripts/dev.sh package --linux --version X.Y.Z

# 2. 先提取当前版本段作为 release notes
awk -v hdr="## [${VERSION}]" '
  index($0, hdr) == 1 { on = 1 }
  on && /^## \[/ && index($0, hdr) != 1 { exit }
  on' CHANGELOG.md > "release-notes.md"

# 3. 使用 GitHub CLI 上传（若已安装 gh）
gh release create "v${VERSION}" \
  --title "DevPiano v${VERSION}" \
  --notes-file "release-notes.md" \
  "dist/v${VERSION}/DevPiano-v${VERSION}-win-x64.zip" \
  "dist/v${VERSION}/DevPiano-v${VERSION}-win-x64.sha256"

#   离线分发 Linux 产物时追加上传（正常流程由 release.yml 自动上传双平台）：
#   gh release upload "v${VERSION}" \
#     "dist/v${VERSION}/DevPiano-v${VERSION}-linux-x64.tar.gz" \
#     "dist/v${VERSION}/DevPiano-v${VERSION}-linux-x64.sha256"
```

## 9. 修复策略

- 已推送 tag 不重写、不移动。
- 如果发布后发现严重问题，修复后发布 patch 版本，例如 `v0.6.1`。
- 如 zip 打包错误但 tag 对应源码无误，可在 Release 页面替换附件，并在 release notes 中说明原因。
- 如源码 tag 本身错误，保留问题 tag，发布新的修正 tag。
