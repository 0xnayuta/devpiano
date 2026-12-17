# Project: devpiano

你正在协助开发 **devpiano**——一款以 JUCE 为框架、内置 7 大声学系统全物理建模钢琴并支持 VST3 插件的现代电脑键盘钢琴应用，聚焦软件键盘演奏与 MIDI 文件处理。

项目定位、核心能力与明确非目标详见 [`docs/reference/project-scope.md`](docs/reference/project-scope.md)。

开发环境采用：**WSL 主工作树 + Windows 镜像树 + CMake + Ninja + Windows/MSVC 构建验证**。

---

## 1. 项目边界与目录职责

### 主源码与构建目录

- `/source/`
  - 当前 JUCE 主实现目录。
  - 所有新增和重构后的业务源码（`.cpp` / `.h`）必须放在这里。
- `/submodules/JUCE/`
  - JUCE 9.0.6 框架 git 子模块（项目当前唯一的外部 Git 子模块）。
  - **绝对不要修改其中任何代码**。
- `/build-wsl-clang/`
  - WSL 本地 Debug 构建目录。
  - clangd / LSP 编译数据库来源：`build-wsl-clang/compile_commands.json`。
- `/build-wsl-clang-release/`
  - WSL 本地 Release 构建目录。
  - **默认不使用**，仅在用户明确要求时才进行 Release 构建。
- Windows 镜像目录
  - 默认：`G:\source\projects\devpiano`
  - 可由环境变量 `WIN_MIRROR_DIR` 覆盖。
- Windows 验证构建目录
  - Debug：镜像树下 `build-win-msvc`（默认）。
  - Release：镜像树下 `build-win-msvc-release`（**默认不使用**，仅在用户明确要求时才进行 Release 构建）。

### 文档目录

当前 docs 结构已重组，阅读和维护时按以下职责区分：

- [`docs/README.md`](docs/README.md)：文档总入口，按读者角色组织推荐阅读顺序。
- [`docs/guides/quickstart.md`](docs/guides/quickstart.md)：快速恢复环境与常用命令。
- [`docs/guides/wsl-windows-msvc-workflow.md`](docs/guides/wsl-windows-msvc-workflow.md)：WSL / Windows 镜像 / MSVC 验证详细工作流。
- [`docs/guides/development.md`](docs/guides/development.md)：日常开发与构建细节。
- [`docs/guides/troubleshooting.md`](docs/guides/troubleshooting.md)：常见问题排查。
- [`docs/reference/project-scope.md`](docs/reference/project-scope.md)：项目定位、核心能力与明确非目标。
- [`docs/reference/architecture.md`](docs/reference/architecture.md)：当前系统架构、模块职责与主要链路。
- [`docs/reference/acceptance.md`](docs/reference/acceptance.md)：阶段验收标准。
- [`docs/reference/features/`](docs/reference/features/)：功能行为说明与专项手工测试，涵盖键盘映射、插件宿主、录制回放、MIDI 导入、Performance Preset、离线渲染等。
- [`docs/issues/known-issues.md`](docs/issues/known-issues.md)：已知问题、已修复风险的回归项与长期设计约束。
- [`docs/decisions/`](docs/decisions/README.md)：ADR，记录已确定的架构/工程决策。
- [`docs/roadmap/roadmap.md`](docs/roadmap/roadmap.md)：唯一项目状态、阶段路线与近期重点来源。
- [`docs/roadmap/current-iteration.md`](docs/roadmap/current-iteration.md)：当前迭代入口。
- [`docs/archive/`](docs/archive/README.md)：历史资料与已完成计划归档，内容只作参考，当前信息以现行文档为准。

---

## 2. 核心架构要求

1. 音频 / MIDI 后端：使用 JUCE `AudioDeviceManager` 替代旧原生 WASAPI / ASIO / DirectSound 路径。
2. 插件宿主：使用 JUCE `AudioPluginFormatManager` / `AudioPluginInstance` / VST3 主路径替代旧 VST 加载逻辑。
3. 内置物理建模音源：使用自主研发、纯 C++ 算法驱动、覆盖 7 大声学子系统（Hammer, String, Bridge, Soundboard, Cabinet, Air, Room）的**全物理建模钢琴（`PianoSynthVoice`）**作为默认发声来源，支持与正弦波（`SineSynthVoice`）平滑切换。
4. 键盘输入：使用 JUCE `KeyListener` / `KeyPress` 捕获电脑键盘事件，基于稳定 key code 映射为 `MidiMessage`。
5. UI 与样式：使用 **内化 Devpiano 声明式 UI 运行时**（`source/UI/jive/core/`，基于 `juce::ValueTree` + JSON 样式表 + Flex/CSS Grid 自适应布局，依据 ADR-014 已完全内化并退役 JIVE 外部子模块）替代传统手工坐标排版。
6. 配置与状态：优先使用 JUCE `ApplicationProperties` / `ValueTree` 与项目内状态模型。
7. 录制 / 回放 / 导出等高级功能应先定义现代数据模型，不直接继承旧 `song.*` 内部表示。
8. 国际化：使用 JUCE `Translation` / `LocalisedStrings` 机制管理运行时语言切换，中文 locale 表作为编译期常量嵌入。
9. 固定音频拓扑与端点边界：定位为专用钢琴演奏宿主（Dedicated Piano Performance Host），音频拓扑严格固定为 `Performance Input -> Instrument -> Master -> Output`，严禁引入任意 Patchbay 连线图或通用多轨 DAW 时间线；内置钢琴与 VST3 乐器共享领域乐器端点职责，`juce::AudioProcessor` 仅作为 VST3 适配器实现细节，不反向污染宿主。
10. 发音身份恒定与绝对防悬挂（Note-off Identity Preservation）：键盘映射或 Group 动态平移绝不破坏已发出的 NoteOn，任何 NoteOff 发送时必须 100% 使用 NoteOn 触发时锁定的发音身份（Pitch, Channel）快照；演奏修饰键（Press）仅在事件流变换阶段生效，严禁突变底层持久化配置。
11. 确定性采样级时序与实时音频契约（Realtime Safety）：踏板切分（Sync Pedal）等控制必须在音频块内部基于采样点偏移（Sample Offset）与严格事件排序确定性调度，严禁使用线程 Sleep 或物理时钟延迟；实时音频回调路径严格遵守无锁（Lock-free）、零堆内存分配（Zero-allocation）。
12. UI 视觉视图单一事实源（Single Source of Truth）：QWERTY 映射卡片与虚拟钢琴键盘均为 Live 演奏映射看板（Performance Map），直接单向消费底层 ViewModel，严禁在 UI 侧二次计算或自维护 MIDI 映射逻辑；不承担视频编解码录制职责，专注于 WAV 离线渲染与 MIDI 导出。
13. Headless-Safe 统一纯内存单元测试铁律（ADR-016）：所有自动化单元测试必须保持 100% 纯内存离屏设计，在任何操作系统与无显示器 Linux CI 环境下均能无条件全量执行；严禁在测试中调用 `addToDesktop()` 或创建真实的系统级原生顶层窗口（`TopLevelWindow` / `DialogWindow`），严禁使用 `if (isHeadless()) return;` 逃避 CI 门禁，严禁引入 Xvfb 等非必要外部基础设施；UI 与弹窗测试聚焦于声明式组件树、按钮交互、键鼠事件与生命周期闭包。

---

## 3. 高优先级行动规则

- 保持代码极简、现代、可维护，使用 C++20/23 风格。
- **不要修改 `/submodules/` 下任何子模块代码**。
- **新增业务代码只放在 `/source/` 下的合适子目录**。
- **代码探索与依赖影响面首选 codegraph**：在探索模块架构、追溯调用链（calls/callers）、类型派生或修改前评估影响面（Blast Radius）时，**必须首先调用 `codegraph` (`xd://mcp__codegraph_explore`)**，禁止未调用 codegraph 就发起盲目的多轮 `grep`/`read`。
- **第三方库与框架 API 查证首选 context7**：涉及 JUCE 9、Steinberg VST3 SDK 等第三方库的新增调用或参数不确定时，**必须首先通过 `context7` (`resolve-library-id` + `query-docs`) 查询官方最新文档与示例**，禁止凭记忆猜测 API。
- **Windows 侧 GUI 实际表面验证首选 windows-mcp**：核验 Windows Debug 构建产物的真实界面（控件树 / 布局 / 可见状态变化）、对运行中的 DevPiano 做受控交互（点击 / 输入 / 快捷键）或采集截图证据时，**必须通过 `windows-mcp` (`xd://mcp__windows_mcp_*`)**，禁止仅凭代码阅读或单元测试推断 UI 行为。接入架构、工具审批矩阵、cwd 硬约束、失败与升级回滚流程见 [`docs/guides/windows-mcp-omp.md`](docs/guides/windows-mcp-omp.md)。
  - 变更类操作留在主会话逐次人工审批，不委托无头子 agent；只操作 devpiano 自身产物及其验证辅助窗口。
  - 动作前核验窗口身份（EXE 路径 / PID / 创建时间 / HWND）；每个交互动作后用 `ui_snapshot` 复读或截图对比给出前后差异，不以外层 API 的"已派发"返回作为结论。
  - 禁止自动终止未知进程或修改系统级设置（注册表、桌面/音频/电源配置）；目标进程生命周期只由既有受控脚本或人工处理。
  - 旧 GUI 操作脚本保留为参考与必要时的受控回退，不与 windows-mcp 同时竞争同一桌面会话。
  - GUI 原生表面验证与 ADR-016 纯内存 Headless CTest 严格分离；验证结束正常关闭进程，不留残留。
- 优先小步修改、小范围验证，不要一次性大改整个系统。
- **WSL 主工作树是唯一主源码来源，仅用于编辑代码和刷新 `compile_commands.json`**，所有构建验证和软件测试在 Windows 侧进行。
- **不要让 Windows/MSVC 直接跨边界在 WSL 主工作树上长期构建**；Windows 只使用镜像树做验证。
- WSL 构建和 Windows 构建必须分离：
  - WSL（仅用于编辑代码 + 刷新 compile_commands.json）：`build-wsl-clang`
  - Windows（构建验证 + 软件测试）：镜像树下 `build-win-msvc`
- **默认仅使用 Debug 构建**。Release 构建（`--release`）仅在用户明确要求时才执行，或由用户手动进行。不要主动发起 Release 构建。
- 关键修改后优先使用项目脚本验证，而不是直接手写 `cmake --build .`。
- **clang-tidy 只在迭代边界执行全量检查（`./scripts/dev.sh tidy --all`），禁止提交前逐文件运行**——诊断由 clangd 波浪线实时提示（`.clangd` 已启用），全量在迭代边界兜底。例外：修改 `.clang-tidy` / `.clang-format` 配置后可用单文件快速验证配置效果；全量 tidy 已报错后的修复循环按下方失败复跑规则执行。
- **Clang 零警告使用 `./scripts/dev.sh clang-check`（ADR-018）**：以 `-fsyntax-only` 重放 `build-wsl-clang/compile_commands.json` 并启用 `-Werror`，覆盖 MSVC 不报告的告警；执行前先运行 `./scripts/dev.sh wsl-build --configure-only` 刷新数据库。
- **全量门禁失败后的修复循环只重跑失败项**：`./scripts/dev.sh win-test` 或 `./scripts/dev.sh tidy --all` 报错后，测试优先用 `./scripts/dev.sh win-test --name <suite>` / `--category <DevPiano/...>` 定向复跑失败 suite，需要复用 CTest 失败记录时用 `./scripts/dev.sh win-test -- --rerun-failed`；tidy 只对失败代码文件执行 `./scripts/dev.sh tidy <files...>`。禁止每次修复后重复全量测试或全量 tidy；修复完成、正式收口前再执行一次全量门禁确认。
- 需要快速检查环境时，先运行：

```bash
./scripts/dev.sh self-check
```

### 3.1 开发期减负与 YAGNI

devpiano 是个人维护、尚未承诺稳定兼容性的开发中桌面应用。**不为过去保留实现，不为假想未来预留实现；只为当前真实需求和关键风险承担工程成本。**

1. **自有模型单版本演进**：除非用户明确要求保留某项兼容性，自有 API、配置、预设和演奏文件只维护当前规范，不主动增加历史解析分支、旧字段别名、Shim 或数据迁移链。保留版本标识用于拒绝不支持的数据，不把版本号当作支持所有历史版本的承诺。
2. **干净切换**：同轮更新全部当前调用方，删除本次淘汰的实现、兼容测试和说明，不留双路径或“稍后清理”别名。不顺带清理与本任务无关的模块。
3. **按需设计**：KISS 优先简单完整的实现；DRY 消除实际重复，不为略相似代码强建通用框架；LOD 控制真实耦合，不机械增加转发层；YAGNI 禁止仅因“将来也许用到”预留实现。已有实际消费者的基础设施不属于预留代码，不为“理想架构”扩大重构。
4. **风险驱动测试**：不要求每次改动新增永久测试。测试须拦截可信、用户可感知的行为错误或关键边界；优先复用现有回归。文案、声明值、简单转发、赋值回读和 mock 回声不能独立作为测试目的；直接受改动影响的此类测试及已放弃的兼容用例应删除，不重新钉住旧实现。音符身份、采样时序、音频实时安全、生命周期和当前格式的文件/会话保护仍须有有效验证。
5. **最小文档同步**：只更新直接受影响的现行契约和简短 changelog，不默认新建阶段计划、专项审计或验收报告。索引只链接任务入口，ADR 记录决策与理由，不复制当前进度、测试数量或单次耗时；历史档案不随日常实现反复改写。文档职责仍按第 5 节执行。
6. **正确性不降级**：不兼容不等于删除、静默改写或覆盖已有文件；失败加载保持原文件和当前会话。当前格式的正常可选字段默认值、首次启动和设备故障处理不是历史兼容，应按有效契约保留。MIDI、VST3 等外部协议仍是当前功能依赖，实时音频与 ADR-016 的安全要求不变。
7. **验证与任务成比例**：显著行为改动须在 Windows Debug 构建后实际运行受影响路径，并执行相关已有回归；UI 必须检查实际表面，一次性原生窗口冒烟不进入永久单元测试。格式、构建和测试在本轮集成后统一执行，避免每个子步骤重复全量门禁；clang-tidy 仍只在迭代边界执行。不以测试数量或覆盖率替代行为证据，不把未运行的检查写成通过。

---

## 4. 提交信息规范

### 格式

```
<type>: <short description>

<optional body — full sentences, explain what and why>
```

### 类型（`<type>`）

| 类型 | 用途 | 示例 |
|------|------|------|
| `feat:` | 新功能 | `feat: wire language switching through MainComponent` |
| `fix:` | Bug 修复 | `fix: resolve window foreground, keyboard focus, and virtual-keyboard playback issues` |
| `refactor:` | 代码重构（无行为变化） | `refactor: migrate diagnostics logging to juce::Logger with DevPianoLogger subclass` |
| `docs:` | 文档变更 | `docs: align known-issues §1 with current code state` |
| `chore:` | 构建/工具/依赖维护 | `chore: update JUCE submodule to develop tip` |
| `test:` | 测试新增或修改 | `test: add first batch of unit tests for KeyMapTypes and MidiFileImporter` |
| `style:` | 代码格式（clang-format 等） | `style: apply clang-format to all source code` |

### 规则

- 短描述使用**祈使语气、英文、小写开头、句尾无句号**。
- 单行不超过 72 字符；需换行时换行前不要有标点。
- 短描述本身应能概括改动。需要更多上下文时，空一行后写 body。
- Body 使用完整英文句子，说明**做了什么**和**为什么**，而非重复代码。
- 多处修改用 `- ` 无序列表分行列出。
- 一个提交只做一件事：不要将相互无关的改动混入同一个提交。

### 禁止

- `update file` / `fix bug` / `misc changes` — 无信息量。
- 中文短描述（少数重构类可以用英文名词，但优先英文）。
- 超过 72 字符的 subject。
- 一个提交同时包含 feat + fix + docs + refactor。

### 参考

本规范遵循 [Conventional Commits](https://www.conventionalcommits.org/) 的子集，未严格引入 `scope` 和 `!` 后缀等特性。

---

```bash
# 环境自检
./scripts/dev.sh self-check

# 格式化 source/ 下所有 .cpp/.h
./scripts/dev.sh format

# 检查格式合规（CI 模式）
./scripts/dev.sh format --check

# 增量静态检查（clang-tidy，仅配置变更验证或全量失败后的定向复检；日常提交前不做）
./scripts/dev.sh tidy

# 全量静态检查（迭代边界门禁；唯一例行 clang-tidy 执行点）
./scripts/dev.sh tidy --all

# Clang -Werror 静态告警门禁（ADR-018；需先刷新编译数据库）
./scripts/dev.sh clang-check

# 仅刷新 WSL configure / compile_commands.json（clangd/LSP 依赖此文件）
./scripts/dev.sh wsl-build --configure-only

# Linux CI 单元测试；本地 WSL 不运行
./scripts/dev.sh test

# Windows 镜像 CTest（日常回归默认；自动同步、configure BUILD_TESTS=ON、构建并运行 devpiano_tests）
./scripts/dev.sh win-test

# Windows MSVC 验证构建（内置同步，一般不需要单独 win-sync）
./scripts/dev.sh win-build

# 编译耗时性能剖析与火焰图分析 (-ftime-trace，分析最耗时文件/头文件/模板)
./scripts/dev.sh time-trace

# 正式发布打包（Windows x64 zip + sha256，完成 win-build --release 后执行）
./scripts/dev.sh package
```

> **注意**：以上命令默认使用 Debug 构建。如需 Release 构建，用户会明确指示或自行执行 `--release` 参数，不要主动使用。

涉及环境恢复、同步、MSVC 验证、路径问题时，优先参考：

- [`docs/guides/quickstart.md`](docs/guides/quickstart.md)
- [`docs/guides/wsl-windows-msvc-workflow.md`](docs/guides/wsl-windows-msvc-workflow.md)
- ADR：[`docs/decisions/ADR-001-wsl-primary-windows-mirror-workflow.md`](docs/decisions/ADR-001-wsl-primary-windows-mirror-workflow.md)

---

## 5. 文档维护规则

- 项目状态和长期路线只写入：[`docs/roadmap/roadmap.md`](docs/roadmap/roadmap.md)。
- 项目定位、核心能力与非目标写入：[`docs/reference/project-scope.md`](docs/reference/project-scope.md)。
- 当前任务只写入：[`docs/roadmap/current-iteration.md`](docs/roadmap/current-iteration.md)。
- 架构说明写入：[`docs/reference/architecture.md`](docs/reference/architecture.md)。
- 功能行为说明写入：[`docs/reference/features/`](docs/reference/features/)。
- 测试、验收、手工回归写入：[`docs/reference/features/`](docs/reference/features/)（与功能说明合并）。
- 已确定的重要工程/架构决策写入：[`docs/decisions/`](docs/decisions/README.md)。
- 旧文档和过期规划进入：[`docs/archive/`](docs/archive/README.md)。
- 不要在多个文档中重复维护同一份“当前状态”；以 [`docs/roadmap/roadmap.md`](docs/roadmap/roadmap.md) 为准。
- 不要把未实现能力写成已实现能力。
- 移动或重命名文档后，检查 README、相关引用和 archive 替代关系。

---

## 6. JUCE/C++ 专项指令

- 优先保持 UI、音频/MIDI、插件宿主、设置/状态模型解耦。
- 修改 UI 时，保持 `Component` 层级清晰、职责单一。
- 修改 MIDI / 音频 / 插件宿主时，保持后端逻辑独立于 UI。
- 新状态优先通过 `AppState` / builder / UI 子组件边界表达，避免 `MainComponent` 再次膨胀。
- 插件相关改动重点关注：scan / load / unload / editor / audio device rebuild / exit 生命周期组合。
- 键盘相关改动重点关注：note on/off 成对、长按、连按、焦点切换、输入法、修饰键。
- 对大范围重命名或结构调整，先小步重构，再使用 LSP 和构建验证。
- 写 JUCE/第三方库代码时，**不确定的 API 一律不凭记忆**：
  - 第一优先：用 `context7` 检索官方 API 规范与最新切片（消灭 API 幻觉与弃用方法误用）。
  - 第二优先：查阅 `submodules/JUCE/` 本地源码确认实际使用的版本细节与准确签名（本项目构建以本地子模块为准）。
  - 编译错误提示 API 不存在或签名不符时，先回本地源码确认，再修，禁止猜测替代 API。
- 对稳定常用 API（Component、Button、Slider、ValueTree 等）不要求每次查证，避免无谓查询。
- 版本敏感领域（音频设备、插件宿主、线程安全、新模块）优先查证：这些 API 跨版本变动大。
- **源码字符编码与特殊符号铁律（Strict 7-bit ASCII & Unicode Handling）**：
  - **严禁在 C++ 源码（`.cpp` / `.h`，包括 `source/tests/`）中直接书写裸多字节非 ASCII 字符**（如中文硬编码、特殊排版标点、音乐符号）。
  - **根因防范**：`juce::String(const char*)` 底层假定 7-bit ASCII（基于 `CharPointer_ASCII`），直接传入 UTF-8 字节字面量会导致多字节被拆解为单字节 Latin-1 码点，在 Windows/MSVC 下必现 `â ¢` 等乱码并触发 Debug 断言（`juce_String.cpp:327`）。
  - **特殊符号的标准构造**：UI 必需的特殊符号一律使用显式 Unicode 标量码点生成：
    - 圆点 `•` (Bullet)：`juce::String::charToString(0x2022)`
    - 升号 `♯` (Sharp)：`juce::String::charToString(0x266F)`
    - 降号 `♭` (Flat)：`juce::String::charToString(0x266D)`
    或使用带明确十六进制字节转义的 `juce::String(juce::CharPointer_UTF8("\\xe2\\x80\\xa2"))`，严禁直接书写裸字符字面量。
  - **国际化分层与测试反模式防范**：
    - 自然语言文本 100% 外部化：C++ 源码中仅保留纯 ASCII 的英文键名（配合 `TRANS("...")`），中文译文统一在 `source/Locale/zh_CN.loc` 中维护；
    - **严禁在 `source/tests/` 单元测试中引入中文字符或硬编码断言具体的译文文本**：单元测试只负责验证语言切换机制（Mechanism）、键名回退与自适应布局，不得将测试用例与随时可能润色变动的文案内容（Copywriting）强耦合。
  - **UI/弹窗单元测试纯内存与消息泵规范（ADR-016）**：
    - 编写 UI 与弹窗单元测试时，必须通过 `devpiano::ui::ViewHost` 或独立内存组件装载布局与事件；
    - 严禁调用 `DialogWindow::LaunchOptions::create()`、`launchCustom()` 等拉起系统级物理窗口的启动器；
    - 涉及 `Button::triggerClick()` 或异步事件测试时，必须显式调用 `devpiano::test::drainMessages(N)` 确保事件循环泵送完毕；
    - 模态回调测试应基于纯内存 `Component::SafePointer` 闭包验证存活路由与提前析构安全。

---

## 7. 相关功能与测试文档：

- 物理建模钢琴音源功能及测试：[`docs/reference/features/builtin-piano-synthesis.md`](docs/reference/features/builtin-piano-synthesis.md)
- 键盘映射功能及测试：[`docs/reference/features/keyboard-mapping.md`](docs/reference/features/keyboard-mapping.md)
- 插件宿主功能及生命周期测试：[`docs/reference/features/plugin-hosting.md`](docs/reference/features/plugin-hosting.md)
- 16 通道 MIDI 矩阵及调号系统：[`docs/reference/features/midi-channel-matrix.md`](docs/reference/features/midi-channel-matrix.md)
- 逐键个性化定制与绑定编辑：[`docs/reference/features/per-key-customization.md`](docs/reference/features/per-key-customization.md)
- 声明式 UI 架构与设计系统：[`docs/reference/features/declarative-ui-and-theming.md`](docs/reference/features/declarative-ui-and-theming.md)
- 运行时多语言国际化：[`docs/reference/features/internationalization.md`](docs/reference/features/internationalization.md)
- MIDI 文件导入功能及测试：[`docs/reference/features/midi-file-import.md`](docs/reference/features/midi-file-import.md)
- 录制回放与 MIDI 导出：[`docs/reference/features/recording-playback.md`](docs/reference/features/recording-playback.md)
- Performance Preset 功能与测试：[`docs/reference/features/performance-presets.md`](docs/reference/features/performance-presets.md)
- 性能持久化：[`docs/reference/features/performance-persistence.md`](docs/reference/features/performance-persistence.md)
- 插件离线渲染：[`docs/reference/features/plugin-offline-rendering.md`](docs/reference/features/plugin-offline-rendering.md)
- 测试夹具清单：[`docs/reference/features/fixture-inventory.md`](docs/reference/features/fixture-inventory.md)
- 阶段验收标准：[`docs/reference/acceptance.md`](docs/reference/acceptance.md)
- 已知问题与回归线索：[`docs/issues/known-issues.md`](docs/issues/known-issues.md)

---

## 8. 推荐工作流与工具决策

### 8.1 推荐开发工作流

1. **明确目标与边界**：结合任务目标，必要时先阅读 `docs/reference/` 下相关架构与功能设计文档。
2. **代码探索与影响面分析 (codegraph)**：使用 `codegraph` 检索相关符号、调用链与 Blast Radius，明确改动波及范围，禁止盲目多轮 grep。
3. **API 规范查证 (context7)**：涉及 JUCE / 第三方库机制与参数时，通过 `context7` 查证官方 API 与用法示例。
4. **精确修改与符号协同 (lsp + edit)**：使用 `lsp`（跳转定义、引用查找、重命名、代码诊断）+ `edit` 在 WSL 主工作树中小步修改。
5. **代码风格与静态检查**：修改后先用 LSP diagnostics 检查，运行 `./scripts/dev.sh format` 保证风格一致。
6. **刷新编译数据库（必要时）**：如增删源文件或变更头文件依赖，运行 `./scripts/dev.sh wsl-build --configure-only`。
7. **回归测试与 Windows 构建验证**：
   - Windows MSVC Debug 验证构建：`./scripts/dev.sh win-build`
   - Windows 镜像 CTest：`./scripts/dev.sh win-test`（同步、配置 `BUILD_TESTS=ON`、构建 `devpiano_tests` 并运行）。日常回归默认使用该入口；`./scripts/dev.sh test` 仅用于 Linux CI。
   - 需要观察真实界面或对运行中产物做受控交互时，用 `windows-mcp` 对镜像树构建产物做实际表面核验与截图取证（见 §3 的 windows-mcp 规则）。
8. **环境异常自检**：涉及环境或路径问题时，先运行 `./scripts/dev.sh self-check`。

### 8.2 开发工具决策矩阵

| 开发阶段 / 动作 | 唯一首选工具 | 辅助 / 确认工具 | 严格禁止的行为 |
|---|---|---|---|
| **探索模块架构 / 追溯调用流 / 修改前评估影响面 (Blast Radius)** | `codegraph` | `lsp references` | 盲目发起多轮 grep + 逐个 read 代码文件 |
| **查询 JUCE / VST3 / 第三方库 API 签名与用法** | `context7` | `submodules/` 本地源码 | 凭记忆猜测或臆造 API |
| **符号重命名 / 精确跳转定义 / 跨文件引用 / 代码诊断** | `lsp` | `codegraph` | 手写正则/sed 批量替换跨文件符号 |
| **阅读非代码文件（.md, .json, .cmake）或精确局部编辑** | `read` / `edit` | `write` | 用 read 遍历大量代码文件寻找符号 |
| **Windows Debug 产物实际 UI 表面核验 / 受控 GUI 交互 / 截图取证** | `windows-mcp` | `ui_snapshot` 前后复读、`screenshot_control`、`process` 生命周期核验 | 仅凭代码阅读或单元测试断言 UI 行为；操作非 devpiano 窗口；验证后残留应用进程 |

---

## 9. 结束输出要求

每轮结束时必须给出：下一轮建议做什么，哪个或哪些是你最推荐的
