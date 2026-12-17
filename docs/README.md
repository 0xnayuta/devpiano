# devpiano 文档中心

> 用途：说明 `docs/` 的目录分层、阅读指引与各类文档的职责定位。
> 更新时机：新增、移动、重构或归档文档时。

---

## 推荐阅读指引

### 1. 新开发者 / 上手理解

- [`reference/project-scope.md`](reference/project-scope.md)：了解项目定位、核心能力与明确非目标。
- [`reference/brand-guidelines.md`](reference/brand-guidelines.md)：品牌标识标准、Logo 几何网格、字标、双蓝职责与图形语言规范。
- [`reference/architecture.md`](reference/architecture.md)：理解当前 JUCE 架构、DSP 物理建模、JIVE 声明式 UI 与模块职责。
- [`roadmap/roadmap.md`](roadmap/roadmap.md)：了解项目演进历史、当前阶段状态与路线图。
- [`guides/quickstart.md`](guides/quickstart.md)：快速配置 WSL + Windows 镜像构建环境与常用命令速查。

### 2. 日常开发与工程纪律

- [`guides/wsl-windows-msvc-workflow.md`](guides/wsl-windows-msvc-workflow.md)：WSL 主工作树 + Windows 镜像树 + MSVC 验证工作流详解。
- [`guides/development.md`](guides/development.md)：日常开发、构建与协作指引。
- [`roadmap/current-iteration.md`](roadmap/current-iteration.md)：当前候选阶段、恢复条件与直接验收入口；历史任务已迁入 archive。
- [`decisions/README.md`](decisions/README.md)：架构决策记录索引，含 [ADR-015 消息模板](decisions/ADR-015-localized-message-templates-and-punctuation.md)、[ADR-016 纯内存 Headless-Safe UI 测试模式](decisions/ADR-016-headless-safe-pure-in-memory-ui-testing-pattern.md)、[ADR-017 声学参数 descriptor 表](decisions/ADR-017-piano-acoustic-parameter-descriptor-table.md)、[ADR-018 双平台零警告策略](decisions/ADR-018-dual-platform-zero-warning-policy.md) 与 [ADR-019 钢琴空间扩散层](decisions/ADR-019-piano-spatial-diffusion-layer.md)。
- [`guides/troubleshooting.md`](guides/troubleshooting.md)：WSL / Windows 镜像构建常见问题排查。
- [`guides/windows-mcp-omp.md`](guides/windows-mcp-omp.md)：Windows 原生 GUI 自动化（windows-mcp × OMP）的接入架构、审批矩阵、cwd 约束、失败处理与升级回滚。
- [`guides/release-workflow.md`](guides/release-workflow.md)：Windows/Linux 正式 release、tag 与双平台打包 checklist。

**工程三闸门与静态告警基线**：
- **格式化**：`.clang-format`（WebKit 规范），`./scripts/dev.sh format --check`
- **单元测试**：`./scripts/dev.sh win-test` 在 Windows 镜像树配置 `BUILD_TESTS=ON`、构建 `devpiano_tests` 并运行 CTest；Linux CI 使用 `./scripts/dev.sh test`，本地 WSL 主树不运行该脚本
- **构建验证**：WSL 配置 `wsl-build --configure-only` + Windows 验证 `./scripts/dev.sh win-build`
- **静态告警**：`./scripts/dev.sh clang-check` 按 ADR-018 以 Clang `-Werror` 检查编译数据库中的全部项目翻译单元；执行前刷新 `build-wsl-clang/compile_commands.json`

---

### 3. 核心功能参考与专项测试（`reference/features/`）

| 领域 | 核心特性文档 | 主要内容与测试重点 |
|---|---|---|
| **发声引擎** | [`features/builtin-piano-synthesis.md`](reference/features/builtin-piano-synthesis.md) | 7 大声学系统钢琴（`PianoSynthVoice`）、88 键参数来源与校准边界、连续三力度整音、古典微律、空间声学及正弦合成 |
| **发声引擎** | [`features/plugin-hosting.md`](reference/features/plugin-hosting.md) | VST3 插件扫描、分片进度、XML 缓存恢复、增量崩溃安全持久化、乐器端点统一抽象、加载与生命周期专项回归 |
| **输入与映射** | [`features/keyboard-mapping.md`](reference/features/keyboard-mapping.md) | 电脑键盘映射、5 行 QWERTY 演奏看板、和弦识别与 HUD、击键动态力度和确定性微扰、发音身份快照、采样精确切分踏板及 88 键虚拟键盘 |
| **输入与映射** | [`features/per-key-customization.md`](reference/features/per-key-customization.md) | 128 项逐键自定义标签与颜色、按键绑定编辑对话框（`KeyBindingEditDialog`） |
| **输入与映射** | [`features/midi-channel-matrix.md`](reference/features/midi-channel-matrix.md) | 16 通道 MIDI 矩阵路由（移调/力度/音色/延音/按键跟随）与全局调号 |
| **录制与回放** | [`features/recording-playback.md`](reference/features/recording-playback.md) | 暂停捕获配对、0.5x–2.0x 回放、采样域重基准、Take-relative Seek / A-B 状态恢复、完整预备拍与标准 Type 1 MIDI 导出 |
| **录制与回放** | [`features/performance-persistence.md`](reference/features/performance-persistence.md) | 当前 `.devpiano` v4、最终 MIDI 身份与内嵌快照、事务文件/会话保护 |
| **录制与回放** | [`features/midi-file-import.md`](reference/features/midi-file-import.md) | 标准 MIDI 文件导入、Type 0/1 全轨并轨、CC64 延音/弯音解析与回放 |
| **渲染与导出** | [`features/plugin-offline-rendering.md`](reference/features/plugin-offline-rendering.md) | 单层与固定 Piano + 单 VST3、采样延迟对齐、一次 Master/Reverb、独立离线实例、有限尾音窗口、take-end 身份释放及失败/取消保护 |
| **预设与状态** | [`features/performance-presets.md`](reference/features/performance-presets.md) | 当前 v2 UUID 预设、配置子集、CRUD、F1-F12 与内嵌快照回放；不按历史名称迁移 |
| **UI 与交互** | [`features/declarative-ui-and-theming.md`](reference/features/declarative-ui-and-theming.md) | 内化的 JIVE 声明式 UI、Phase 39.5 四目录与属性/过渡/缓存契约、ViewHost、主窗口节拍器控件与 QWERTY 和弦 HUD、时间轴、设计 Token 与通用弹窗 |
| **多语言** | [`features/internationalization.md`](reference/features/internationalization.md) | 运行时中英文双语即时切换（`LocaleManager` + 内嵌 `zh_CN.loc`） |
| **测试支撑** | [`features/fixture-inventory.md`](reference/features/fixture-inventory.md) | 固定标准 MIDI 样本与隔离临时目录中程序化生成的当前原生演奏输入 |

---

### 4. 质量审查、验收与问题追踪

- [`reference/acceptance.md`](reference/acceptance.md)：现行消费者验收、历史阶段交付记录与 Windows 软件/实机回归边界；历史勾选不外推本次硬件或所有厂商插件。
- [`audit/README.md`](audit/README.md)：审计与复审入口；AUDIT-004 保留首次基线并追加软件实施复审，问题状态只看第 8 章，直接修复证据见 [归档](archive/audit-004-code-quality-fix-phases.md)。
- [`issues/known-issues.md`](issues/known-issues.md)：已知问题、密集 MIDI 播放 CPU 深度剖析与已修复风险回归线索。

---

### 5. 历史档案（`archive/`）

- [`archive/README.md`](archive/README.md)：历史归档索引与现行替代关系表，含 Phase 35/36、[Phase 37/38 完成记录](archive/phase37-38-piano-calibration-and-keyboard-performance.md)、[Phase 39 历史归档](archive/phase39-acoustic-baseline-and-voicing-calibration.md)、[Phase 39.5 历史归档](archive/phase39-5-jive-core-pruning-and-v2-selective-port.md)、[R0–R11 结构整理归档](archive/r0-r11-physical-piano-source-refactor.md)、[Phase 40–44 声学/总线归档](archive/phase40-44-acoustic-calibration-and-whole-body-bus.md) 与 [Phase 45–46 同音重击/总线归档](archive/phase45-46-piano-acoustics-and-retrigger.md)；原任务、直接证据和修复归属不再占用当前迭代入口。

---

## 文档职责原则

1. **唯一状态源**：[`roadmap/roadmap.md`](roadmap/roadmap.md) 是项目长期路线与全阶段完成状态的唯一权威来源；[`roadmap/current-iteration.md`](roadmap/current-iteration.md) 只维护近期任务、依赖排期与直接验收。
2. **架构客观性**：[`reference/architecture.md`](reference/architecture.md) 描述当前代码真实架构，不混入待办计划或历史方案对比。
3. **特性规范化**：`reference/features/` 下每个文档应合并该特性的现行行为说明与专项测试清单，剔除历史规划草案。
4. **历史进归档**：历史前期调研、RFC 选型讨论和已完成规划统一归档至 `archive/`。
5. **防漂移**：精确保留物理、协议、业务范围和实时 SLA；断言/用例数量、源码行数及单次工程门禁耗时留在运行日志，不作为现行契约反复维护。
