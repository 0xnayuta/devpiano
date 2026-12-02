# devpiano Current Iteration

> 用途：维护当前候选阶段、恢复条件与实施顺序；项目状态和长期阶段顺序以 [roadmap](roadmap.md) 为准。
> 归档口径：Phase 39、Phase 39.5、R0–R11、Phase 40–44、Phase 45–46 与 Phase 47-1/47-2、Phase 48 的任务、实施记录、验收、失败历史和证据已迁入 `docs/archive/`。本页不重复维护已完成阶段的历史状态，也不把归档记录当作当前默认或已通过结论。
> 当前状态：Phase 40–44 已完成（2026-11-25）并归档；Phase 45–46 已完成（2026-11-27）并归档；Phase 47-1（2026-11-27）、Phase 47-2（2026-12-01）与 Phase 48（2026-11-28）已完成，并于 2026-12-02 归档，完整记录见 [Phase 47-48 归档](../archive/phase47-48-offline-acoustic-ssot-and-polyphony.md)。**AUDIT-005 Phase A–E 已完成并复审关闭（2026-12-02），Phase F 已完成并复审关闭（2026-12-03）**；Phase F 的 9 项测试/门禁/文档修复已关闭（见 §1）；**Phase 47-3 仍为可选候选**，进入须用户明确批准。Phase 39 已冻结，Task 39-2 仍为 **inconclusive**，Phase 39 不记为通过；Phase 39.5 与 R0–R11 已完成并归档；E3 有限尾音维护任务已实现并独立记录（见 §5）。

## 0. 归档入口

- Phase 47-1/47-2 离线声学校准与参数 descriptor 单源、Phase 48 可配置复音：[历史归档](../archive/phase47-48-offline-acoustic-ssot-and-polyphony.md)。任务目标、实现、验证数值、失败边界与“不进入产品包”约束保留在归档；Phase 47-3 未启动，仍见 §2。
- Phase 45–46 同音重击、力度衰减、相位表实验与整琴总线/FDN：[历史归档](../archive/phase45-46-piano-acoustics-and-retrigger.md)。45-1/45-2/45-3 与 46-1/46-2/46-3/46-4 的任务、分步测量、失败回退、用户试听与证据边界保留在归档；现行行为以 [内置音源](../reference/features/builtin-piano-synthesis.md) 与 [架构](../reference/architecture.md) 为准。
- Phase 40–44 全键声学基线、频谱重标定与整琴共享总线：[历史归档](../archive/phase40-44-acoustic-calibration-and-whole-body-bus.md)。120 例全键证据、42-1a…42-5 的分步交付、43-1/43-2 总线与 12 复音、44-1/44-2/44-3 的空间/参考音色/微观细节、失败取舍与验证边界保留在归档；现行行为以 [内置音源](../reference/features/builtin-piano-synthesis.md) 与 [架构](../reference/architecture.md) 为准。
- Phase 39 可复核声学基线与三力度整音校准：[历史归档](../archive/phase39-acoustic-baseline-and-voicing-calibration.md)。Task 39-2 外部参考直接验收缺口、已消费的资格/采集/判决和“不注入 B 表”的收尾结论保持有效。
- Phase 39.5 JIVE 内核精简与 JIVE v2 精准移植：[历史归档](../archive/phase39-5-jive-core-pruning-and-v2-selective-port.md)。39.5-1 至 39.5-5、tidy 收口与独立复审修复的完整记录保留在归档；现行 UI 契约以 [声明式 UI 功能文档](../reference/features/declarative-ui-and-theming.md) 与 [ADR-014](../decisions/ADR-014-internalize-ui-infrastructure-and-deprecate-jive-submodule.md) 为准。
- R0–R11 内置钢琴音源结构整理：[历史归档](../archive/r0-r11-physical-piano-source-refactor.md)。R5/R6 踏板所有权迁移与 R7 新声部 sustain 初始化是已批准行为变化；R1/R2/R3/R9/R10 为组件提取与封装。
- Phase 37/38 历史任务、声音基线和后续修复：[完成归档](../archive/phase37-38-piano-calibration-and-keyboard-performance.md)。

## 1. AUDIT-005 修复阶段

> 输入：[AUDIT-005 第 8 章](../audit/AUDIT-005-code-quality-audit-2026-12-02.md#8-附录问题总表登记表) 的 53 项本轮新发现（P1 1、P2 26、P3 26）。审计报告是问题状态唯一源；本页只维护实施顺序、阶段边界与出口，不复制逐项证据，也不改写历史报告。
> 范围：只处理 AUDIT-005 新发现。AUDIT-004 的 52 项已关闭与 2 项已缓解（`THR-001`、`PERF-001`）不进入本计划；两项已缓解仍按原重开条件，在下一次本地化/插件事件路径变更前复核。
> 排序原则：Phase A 先处理 P1 与实时播放边界；Phase B 冻结预设/MIDI 数据语义；Phase C 收敛插件生命周期；Phase D 处理 UI/设置生命周期；Phase E 收口资源与大文件边界；Phase F 完成测试、门禁与文档。P2/P3 在阶段内按依赖处理，不改变原优先级。

| 阶段 | 目标 | 登记项 | 依赖 | 出口 |
| --- | --- | --- | --- | --- |
| AUDIT-005 Phase A | 播放与实时边界正确性（P1 优先）——**已完成并关闭（2026-12-02）** | `ERR-020`、`ERR-014`、`ERR-015`、`ERR-016`、`PERF-004`、`QUAL-008`、`QUAL-009` | 无；当前 main | 7 项已关闭；暂停 seek→play、边界快照顺序、CC67 合并、Sync Pedal cut、checkpoint 恢复、快照 unaCorda 与 retrigger 窃取排序均有回归或静态复审（EVID-012） |
| AUDIT-005 Phase B | 预设、MIDI 导入与数据保护——**已完成并关闭（2026-12-02）** | `ARCH-002`、`ERR-005`、`ERR-006`、`SEC-001`、`ERR-008`、`ERR-013`、`ERR-021`、`QUAL-005`、`QUAL-006`、`QUAL-007` | Phase A 的播放/快照语义稳定 | 10 项已关闭；删除失败保持会话、重复 UUID 拒绝、数值先限幅、缺字段恒等默认、调号/keyCode 准入与控制器轨保留均有回归或静态复审（EVID-013） |
| AUDIT-005 Phase C | 插件生命周期与扫描——**已完成并关闭（2026-12-02）** | `ERR-001`、`ERR-002`、`ERR-003`、`PERF-001`、`OBS-001`、`OBS-002`、`DOC-002` | Phase A；插件总线/扫描可与 B 并行但共享 UI 时排在 B 后 | 7 项已关闭；SafePointer、mono 输入回退、dead-man 目录告警、扫描节流、blacklist 摘要、异步首扫与线程契约均有回归或静态复审（EVID-014） |
| AUDIT-005 Phase D | UI 与设置生命周期——**已完成并关闭（2026-12-02）** | `ERR-004`、`ERR-009`、`ERR-010`、`ERR-011`、`ERR-012`、`ERR-017`、`OBS-003`、`OBS-004`、`OBS-005`、`PERF-003`、`QUAL-003`、`RES-001` | Phase B/C 的持久化与插件 UI 状态稳定 | 12 项已关闭；模态幂等、设置窗口序号、控件指针重置、实时键/踏板对账、名称不误译、Text 析构与时间线跳过重绘均有回归或静态复审（EVID-015） |
| AUDIT-005 Phase E | 资源、大文件与持久化边界——**已完成并关闭（2026-12-02）** | `PERF-002`、`RES-002`、`RES-003`、`RES-004`、`ERR-018`、`ERR-019`、`ARCH-001`、`ARCH-003` | Phase B/D；数据格式/控制器接口稳定 | 8 项已关闭；尺寸独立防抖、元素/字节预算、播放拒绝超限、transpose 统一、Settings 读取校验、窄 host 接口与单次解析均有回归或静态复审（EVID-016） |
| AUDIT-005 Phase F | 测试、工程门禁与文档——**已完成并关闭（2026-12-03）** | `QUAL-001`、`QUAL-002`、`TEST-001`、`TEST-002`、`TEST-003`、`TEST-004`、`ENG-001`、`DOC-001`、`DOC-003` | Phase A-E 的修复路径均有回归 | 9 项已关闭；消费者测试、异步取消、显式资源失败、runner 语义、测试拆分与文档同步均有回归或静态复审（EVID-017） |

**Phase A 状态（2026-12-02）**：7 项已关闭并完成复审；代码提交 `1569761`、`dca3f2c`、`1556c87`，Windows Debug 构建、默认 CTest、定向回归、format 与 tidy 通过（AUDIT-005 EVID-012）。

**Phase B 状态（2026-12-02）**：10 项已关闭并完成复审；代码提交 `06f1ae1`、`90dfda3`、`a80cd73`，Windows Debug 构建、默认 CTest、定向回归与增量 tidy 通过（AUDIT-005 EVID-013）。

**Phase C 状态（2026-12-02）**：7 项已关闭并完成复审；代码提交 `964d7f5`、`8adced4`，Windows Debug 构建、默认 CTest、定向回归与增量 tidy 通过（AUDIT-005 EVID-014）。

**Phase D 状态（2026-12-02）**：12 项已关闭并完成复审；代码提交 `009a2fc`、`36805c7`、`d54c07d`，Windows Debug 构建、默认 CTest、定向回归、增量 tidy 与 format 通过（AUDIT-005 EVID-015）。

**Phase E 状态（2026-12-02）**：8 项已关闭并完成复审；代码提交 `57cff60`、`4c28913`、`78ed986`、`ce290a4`，Windows Debug 构建、默认 CTest、定向回归、增量 tidy 与 format 通过（AUDIT-005 EVID-016）。

**Phase F 状态（2026-12-03）**：9 项已关闭并完成复审；代码提交 `db0b5d0`，Windows Debug 构建、默认 CTest、定向回归、增量 tidy 与 format 通过（AUDIT-005 EVID-017）。AUDIT-005 的 53 项新发现全部关闭；Phase A–F 完成。

**执行规则**：

1. 每阶段先复核对应 `AUDIT-005` 证据和当前代码，再做最小根因修复；不压制诊断、不引入兼容别名、不为未确认场景预建框架。
2. 每阶段小步提交；同一阶段内先修共享所有权/状态机，再修外围 UI/文案。修复提交引用原 ID（如 `AUDIT-005:ERR-020`）。
3. 测试按风险驱动：新增回归必须拦截用户可感知行为或关键边界；优先复用现有套件，不重钉文案、getter 回读或临时实现细节。
4. 阶段边界执行完整门禁：`./scripts/dev.sh win-build`、`./scripts/dev.sh win-test`、`./scripts/dev.sh format --check`、`./scripts/dev.sh tidy --all`；Release 仅在用户明确要求时执行。修复循环只重跑失败项，正式收口再跑全量。
5. 测试与探针保持 ADR-016 纯内存、无真实用户目录/设备/网络副作用；文件测试使用 `ScopedTempDir`，不修改 `submodules/`。
6. 完成后在 [AUDIT-005 第 7 章](../audit/AUDIT-005-code-quality-audit-2026-12-02.md#7-复审记录) 追加复审记录并更新第 8 章状态；修复过程与逐项证据写入实现归档/roadmap，不改写历史报告。发现新根因先按报告规则登记新 ID，不静默扩大本阶段范围。

## 2. 当前候选阶段（Phase 47-3）

Phase 45–46、Phase 47-1/47-2 与 Phase 48 均已完成并归档。Phase 47-3 为可选候选，进入须用户明确批准；本页只维护尚未启动的候选与进入条件，不把规划写成已实现。

### Phase 47-3：参考指标（可选）

在 Phase 47-1 的离线工具中加入与参考录音的 MFCC-L2/谱质心差，作为音色回归，不作为实时 DSP 目标。

**进入条件**：Phase 47-1（2026-11-27）与 47-2（2026-12-01）已完成并归档；Phase 45–46 已完成并归档；47-3 为可选，进入须用户批准。

**实施边界**：复用开发期工具，不进入产品包；不做远程 SSOT、不做自动迁移链、不为假想未来预建通用参数框架。

**验证与出口**：参考差指标可复现且能区分已知音色回归；不把该指标写成实时 DSP 目标或产品 SLA。

## 3. 研究候选与不排期

以下方向保留为研究候选，不因 Phase 47 规划自动启动；需要独立证据、设计与用户批准后再立项：

- **第二极化弦**（fan455 的 u/v/w/α/β 参考）：先在低音区做离线原型，验证相对现有双指数包络的听感收益；不重写主弦。
- **跨音符总线记忆/弦—音板双向耦合**（bBpiano/fan455）：需稳定性与能量守恒设计；当前不做实时闭环。
- **完整非线性锤求解**（bBpiano 的 Maxwell 锤 + Newton/二分）：与实时预算和 88 键响度校准冲突，不进入。
- **3D 空气 FEM、波导主弦重写、Upright↔Grand 连续变形、五麦克风阵列、完整 Verlet 琴槌—琴弦求解器**：不进入。
- **外部参考边界**：bBpiano 为闭源专有实现，只借鉴公开文档/讨论中的设计思想，不克隆实现或参数；fan455 代码未完成且依赖 GMSH/MKL，只作方法与参数参考；Instrudio 只借鉴 SSOT 工程模式；danielpodrazka/piano 只借鉴离线相位/音板校准方法，不引入其离线采样架构；Phase 18-B 采用的相位表数值已按 MIT 归属登记，后续不得重新包装为自研优化。
- 研究候选不以参考报告的“极低代价”估计替代设计和验收，也不为这些展望预留实现。

## 4. 恢复规则与实施顺序

- Phase 45–46、Phase 47-1/47-2 与 Phase 48 已完成并归档；47-3 为可选。本页只维护规划与进入条件，不把未启动项写成已实现。
- 实施顺序：AUDIT-005 Phase A–F 已全部完成并关闭。Phase 45–46 已按 47-1 → 45-1 → 45-3 → 46-1 → 46-2 → 45-2 → 46-3 → 46-4 完成并归档；47-1、47-2 与 48 已完成并归档，Phase 47-3 仍为可选。历史任务的提交拆分与 A/B 边界见 [Phase 45–46 归档](../archive/phase45-46-piano-acoustics-and-retrigger.md) 与 [Phase 47-48 归档](../archive/phase47-48-offline-acoustic-ssot-and-polyphony.md)。
- 测试按风险驱动：Phase 47 保留工具回放与 descriptor 覆盖面检查（含滑块百分比往返）。Phase 45/46 的 NoteOff 身份、录音回放、复音/偷声部、ADSR 生命周期、尾音/总线所有权与实时/离线一致性回归证据保留在归档，不重新钉住旧测量或文案。
- 默认仅 Windows Debug 验证；Release 仅在用户明确要求时执行。构建、测试、实时/离线、文件保护和验证纪律仍按 [quickstart](../guides/quickstart.md)、[acceptance](../reference/acceptance.md) 与 [AGENTS.md](../../AGENTS.md)。
- Phase 39 不补记为通过；已消费的独立验证、采集和判决不重放、不补批或放宽。未来外部参考校准须另立新任务。

## 5. 已完成维护任务：统一有限导出尾音（E3）

- E1 的正常 take-end 释放验证与修复已随 `ba21d06` 提交：内置/插件/双层路径按身份追踪补 NoteOff 与 CC64/66/67 Off，不再自动追加 CC120/CC123 截断尾音；take 内显式 Panic 与层/端点切换仍硬停。E2 已完成有限窗口测量、方案比较与证据归档。E1/E2/E3 与 Phase 40–44 的阶段收口独立。
- E3 已实现并提交（`9f5034d`）：`WavExportOptions::tailSeconds` 默认 6.0 秒、闭区间 0–30 秒；内置、插件及双层路径共享该选项；0 表示不追加尾音，文件长度仍由时间线确定性计算。`ExportTailDurationTest` 与 `ExportTailEndTest` 已接入 `devpiano_tests` 的 CMake 源列表；2026-10-25 通过 `win-test` 在 Windows Debug 镜像树执行默认 CTest（1/1 通过），定向 `JiveCoreValues` 与 `ViewHost` 也通过。
- 当前 UI 使用默认值，尚无时长控件；不新增全局设置、持久化字段、Take/Preset 格式、自动检测或淡出。有限窗口仍可能在超窗处截断，不承诺任意音源或插件的自然尾音完整。
- 验证边界：Windows Debug 定向测试、默认 CTest、格式与 diff 检查；不执行 Release、WSL 全量构建、物理声卡或商业插件矩阵。
- 与 Phase 39.5 的关系：E3 与 UI 基础设施阶段相互独立，两者的改动与验证证据分开；WAV 进度内容继续经 `ViewHost` 管理生命周期。E3 已交付，不再作为 Phase 39.5 的前置或并行许可条件。
