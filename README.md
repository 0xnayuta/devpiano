<p align="center">
  <a href="https://github.com/0xnayuta/devpiano"><img src="assets/branding/logo-horizontal-dark.svg" alt="devpiano" width="480"></a>
</p>

<p align="center">
  <b>全物理建模声学钢琴 · 现代电脑键盘演奏应用 · VST3 插件宿主</b><br>
  中文 | <a href="README_en.md">English</a>
</p>

devpiano 是一款基于 JUCE 9.0.6 的电脑键盘钢琴应用：默认音源是自主研发、覆盖 7 大声学子系统的纯 C++ 物理建模钢琴，同时可作为 VST3 乐器宿主。它聚焦软件键盘演奏、练琴辅助与 MIDI 文件处理，覆盖演奏、录制回放、预设与离线渲染的完整链路。

- **演奏**：QWERTY 映射看板、88 键虚拟键盘、键位分组、三踏板、和弦识别
- **发声**：物理建模钢琴（12/16/20/24 复音）、VST3 宿主、Piano + VST3 双层渲染
- **工作流**：采样级节拍器、录制回放与 A-B 循环、MIDI 导入导出、WAV 离线导出
- **体验**：内生声明式 UI、暗黑主题、中英双语、单文件绿色分发

> 项目定位与明确非目标见 [`docs/reference/project-scope.md`](docs/reference/project-scope.md)，当前阶段见 [`docs/roadmap/roadmap.md`](docs/roadmap/roadmap.md)。

## 核心能力

### 物理建模钢琴

纯 C++、零采样依赖，覆盖 Hammer / String / Bridge / Soundboard / Cabinet / Air / Room 七大声学子系统。

- 88 键连续参数映射与三力度整音（`HammerVoicing`）；6 种风格：Standard / Bright / Warm / Intimate / Vintage / NY Steinway D Classical
- 6 种古典律制、A4 400–480 Hz 微调（默认 440）、可关闭拉伸与 Duplex 共鸣
- 声板模态、琴桥立体声展宽、Player/Audience 双视角声像、Studio / Chamber / Concert Hall 房间混响
- 12/16/20/24 复音可热切换（默认 16）；实时路径零锁、零堆分配

详见 [内置音源](docs/reference/features/builtin-piano-synthesis.md)。

### 演奏与输入

- QWERTY 映射看板：50fps 荧光余晖、4 种着色模式、和弦与转位实时反馈
- 88 键虚拟键盘：3 种标注、脏矩形重绘、稳定 key code 路由
- 4 组键位即时切换，发音身份快照保证 NoteOff 不串音；支持逐键标签与颜色定制
- 采样级 Sync Pedal；Shift 力度拉满、Alt 高八度瞬态修饰

详见 [键盘映射](docs/reference/features/keyboard-mapping.md)。

### 插件宿主

- 多目录扫描、异步分片进度、XML 缓存恢复与失败文件追踪
- 崩溃安全增量持久化；按 identifier 加载，Editor 独立托管
- 内置钢琴与 VST3 共享 `InstrumentEndpoint`，统一实时与离线路由

详见 [插件宿主](docs/reference/features/plugin-hosting.md)。

### 录制、回放与导出

- 音频线程无锁采集；0.50x–2.00x 倍速、暂停恢复与 A-B 循环
- `.devpiano` v4、Performance Preset v2（UUID、F1-F12、覆盖确认）
- MIDI 导入 Type 0/1，导出 Type 1（960 PPQ）
- 异步 WAV 导出：单层或 Piano + VST3 双层，默认 6 秒有限尾音，支持协作取消
- 拖放 `.devpiano` / `.mid` / `.devpiano.preset` / `.vst3` 即时加载

详见 [录制回放](docs/reference/features/recording-playback.md) · [预设](docs/reference/features/performance-presets.md) · [离线渲染](docs/reference/features/plugin-offline-rendering.md)。

### 界面与国际化

- 内生声明式 UI（`source/UI/jive/core/`）：`ValueTree` + JSON 样式 + Flex/CSS Grid，经 `ViewHost` 访问
- 设计 Token、样式表与中文语言包编译期内嵌，单文件绿色分发
- 中英文即时切换；设置面板由 16 个声学参数描述符驱动

详见 [声明式 UI](docs/reference/features/declarative-ui-and-theming.md) · [国际化](docs/reference/features/internationalization.md)。

## 音频拓扑

```mermaid
flowchart LR
    K[键盘输入] --> R[16 通道 MIDI 矩阵]
    R --> I[InstrumentEndpoint]
    I --> P[物理建模钢琴]
    I --> V[VST3 插件]
    P --> M[Master 与房间混响]
    V --> M
    M --> O[输出 / 录制 / WAV 导出]
```

拓扑固定为 `Performance Input -> Instrument -> Master -> Output`，内置钢琴与 VST3 乐器共享同一乐器端点，不提供任意 Patchbay 连线或多轨时间线。

## 代码结构

| 目录 | 职责 |
|---|---|
| `Audio/` | 音频引擎、物理建模、节拍器、Sync Pedal、InstrumentEndpoint |
| `Input/` | 稳定键位映射、击键力度、QWERTY 快照 |
| `Midi/` | 16 通道路由与实时移调 |
| `Plugin/` | VST3 扫描、加载、生命周期与 Editor 托管 |
| `Recording/` | 录制回放、A-B 循环与 Seek、MIDI I/O、离线渲染管线 |
| `Export/` | WAV 导出后台任务与选项构建 |
| `Layout/` | Performance Preset 数据模型与 CRUD |
| `Settings/` | 设置模型、持久化、设置窗口与 JIVE 面板 |
| `UI/` | 声明式 UI、走带时间轴、和弦 HUD、设计 Token |
| `Locale/` | 语言管理器与编译期内嵌语言包 |
| `Diagnostics/` | 结构化日志与 MIDI Trace |
| `Core/` | 核心数据结构与强类型定义 |

## 开发

目标环境：**WSL 主工作树 + Windows 镜像树 + CMake + Ninja + Windows/MSVC 验证**。WSL 只编辑源码与刷新编译数据库，构建与测试在 Windows 侧执行。

```bash
./scripts/dev.sh self-check                 # 环境自检
./scripts/dev.sh format                     # 格式化 source/ 下的 .cpp/.h
./scripts/dev.sh wsl-build --configure-only # 刷新 clangd 编译数据库
./scripts/dev.sh win-build                  # Windows Debug 构建（内置同步）
./scripts/dev.sh win-test                   # Windows Debug CTest
./scripts/dev.sh tidy --all                 # 全量 clang-tidy（迭代边界）
./scripts/dev.sh clang-check                # Clang -Werror 静态告警门禁（ADR-018）
./scripts/dev.sh package                    # 发布打包（Windows x64 zip + SHA256）
```

迭代收口依次通过 `format --check`、`clang-check`、`win-test` 与 `win-build`；静态告警门禁按 ADR-018 覆盖 Clang `-Werror`。详细命令与排障见 [开发指南](docs/guides/development.md) 与 [混合工作流](docs/guides/wsl-windows-msvc-workflow.md)。

## 构建产物

- **Windows Debug**：`<WIN_MIRROR_DIR>\build-win-msvc\devpiano_artefacts\Debug\DevPiano.exe`
- **Windows Release**：`<WIN_MIRROR_DIR>\build-win-msvc-release\devpiano_artefacts\Release\DevPiano.exe`
- **发布包**：`<WIN_MIRROR_DIR>\dist\v<VERSION>\DevPiano-v<VERSION>-win-x64.zip`

## 子模块

- `submodules/JUCE/`：JUCE 9.0.6（AGPLv3 / 商业许可），禁止直接修改其中代码。
- 声明式 UI 已按 ADR-014 内化至 `source/UI/jive/`，不再作为外部子模块引入。

## 文档

- 完整索引：[`docs/README.md`](docs/README.md)
- [快速上手](docs/guides/quickstart.md) · [项目定位](docs/reference/project-scope.md) · [系统架构](docs/reference/architecture.md)
- [功能说明](docs/reference/features/) · [已知问题](docs/issues/known-issues.md) · [发布流程](docs/guides/release-workflow.md)

## 协议

本项目采用 **AGPLv3** 开源协议，第三方依赖与致谢详见 [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md)。
