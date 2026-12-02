# devpiano 代码质量审计报告 · 2026-12-02

> 目标：对 `source/` 当前实际清单做一次全量只读代码质量审计，覆盖架构、安全、资源、可维护性、测试与工程化。
>
> 使用规则：
>
> 1. **第 8 章是本报告唯一状态源**：首页、路线图、结论必须与第 8 章一致。历史报告是各自基线的快照，不被本报告覆盖。
> 2. **已关闭必须有直接证据**：原始发现证据保留，补充覆盖原触发条件的验证/复审引用或消除该路径的静态证明。
> 3. **已暂缓 / 已缓解必须可追踪**：写明风险接受原因、重开触发条件和复审时间。
> 4. **复审只追加不覆盖**：历史报告不回写；新的审计使用接续报告并保留原问题身份。
> 5. **状态枚举固定**：`未处理 / 处理中 / 已缓解 / 已暂缓 / 已关闭`。
> 6. **只读边界**：本轮不修改源码、ADR、既有文档或历史报告；仅新增本报告与构建缓存。修复另开迭代。

---

## 0. 审计看板

### 0.1 基本信息

| 字段 | 值 |
| --- | --- |
| 项目 / 版本 | devpiano / CMake 项目版本 1.6.0 |
| 报告编号 | `AUDIT-005`；本轮新问题完整身份为 `AUDIT-005:<PREFIX>-NNN` |
| 审计范围 | `source/**/*.cpp`、`source/**/*.h` 当前 319 个文件（148 `.cpp` / 171 `.h`，74,677 物理行），含 `source/tests/` 58 个测试翻译单元与内化 `source/UI/jive/core/` 101 个文件 |
| 审计日期 | 2026-12-02 |
| 审计基线 | `main` @ `dc7f0268919638d290d32bac7df29aa83c9f2a7a`；工作树 `git status --porcelain` 为空，无用户未提交改动 |
| 审计人 | devpiano-audit；主审 + 6 个只读切片（Audio、Recording/Export、UI/jive、Input/Layout/Core/Settings、Plugin/Main、tests） |
| 复审状态 | 初次（新基线全量审计）；2026-12-02 Phase A 7 项、Phase B 10 项、Phase C 7 项、Phase D 12 项、Phase E 8 项、Phase F 9 项关闭；AUDIT-004 的 54 项在已知复核区逐项复核 |

### 0.2 风险与状态汇总

| 优先级 | 合计 | 未处理 | 处理中 | 已缓解 | 已暂缓 | 已关闭 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| P0 | 0 | 0 | 0 | 0 | 0 | 0 |
| P1 | 26 | 0 | 0 | 2 | 0 | 24 |
| P2 | 52 | 0 | 0 | 0 | 0 | 52 |
| P3 | 29 | 0 | 0 | 0 | 0 | 29 |
| **合计** | 107 | 0 | 0 | 2 | 0 | 105 |

来源分开列示：

| 来源类型 | 已确认唯一项数量 |
| --- | ---: |
| 本轮新发现 | 53 |
| 历史重开（原 ID） | 0 |
| 已知项复核（AUDIT-004 原 ID） | 54 |

**说明**：53 项本轮新发现中 P1 1 项、P2 26 项、P3 26 项。54 项 AUDIT-004 既有项本轮无新反证：52 项已关闭、2 项（`THR-001`、`PERF-001`）保持已缓解，均只进入第 8 章已知复核区，不重新编号。计数包含第 8 章全部行，不重复引用。

### 0.3 关键结论

- 总体评级：**B**。核心实时路径、文件准入/事务、发音身份与工程门禁保持稳健；测试体系存在若干“显示 PASS 但未触达生产消费者”的假绿缺口，插件扫描/窗口尺寸路径有可感知的性能与兼容性边界。
- 当前是否适合继续新增功能：**是（软件层面）**。AUDIT-005 的 53 项新发现已全部关闭；真实 GUI、商业插件与物理声卡仍需独立验收。
- 当前是否建议优先重构：**否**。controller host 接口与测试拆分已落地，剩余职责属可渐进收敛范围。
- 最大风险：真实 GUI/商业插件/声卡组合不在本轮自动化范围；`THR-001`、`PERF-001` 两项历史缓解仍按原条件复审。
- 下一步：执行发布前手工/实机验收，并在下一次本地化或插件事件路径变更前复核两项已缓解历史项。

### 0.4 重点发现

| ID | 优先级 | 状态 | 标题 | 当前结论 |
| --- | --- | --- | --- | --- |
| `AUDIT-005:ERR-001` | P2 | 已关闭 | 插件目录选择器异步回调裸捕获 `this` | 回调改用 `SafePointer<MainComponent>` 并检查 controller；静态复审 |
| `AUDIT-005:ERR-002` | P2 | 已关闭 | `configureDefaultBuses` 强制主输入为 stereo | 输入失败回退 output-only/原生布局；mono 输入桩回归见 EVID-014 |
| `AUDIT-005:ERR-020` | P1 | 已关闭 | 暂停态 Seek 恢复播放被旧游标覆盖 | 已改为暂停 Seek 存 idle target、恢复优先 idle target；控制器级回归见 EVID-012 |
| `AUDIT-005:ERR-005` | P2 | 已关闭 | 删除预设失败仍回退 Default 并提示成功 | 删除失败保持当前会话并显示错误；不进入 Default 回退 |
| `AUDIT-005:SEC-001` | P2 | 已关闭 | 预设 JSON 数值字段未校验即转整数 | 先转有限 double 再限幅/转整数；非有限值保留默认；回归见 EVID-013 |
| `AUDIT-005:ERR-014` | P2 | 已关闭 | Sync Pedal 块内新武装的 cut 被清除未消费 | 块尾无条件清除已删除；cut 保留到下一次 attack；静态复审 |
| `AUDIT-005:ERR-015` | P2 | 已关闭 | 预设边界事件先于声学快照应用 | 快照先于边界 MIDI 应用，同采样现场事件不再计入 pre-boundary；回归见 EVID-012 |
| `AUDIT-005:ARCH-002` | P2 | 已关闭 | 启动默认预设覆盖 Settings 键盘显示字段 | 启动回退 Default 时保留 Settings 的颜色/音名/余晖/逐键标签 |
| `AUDIT-005:PERF-001` | P2 | 已关闭 | 扫描每步全量重建插件面板并落盘 | 面板名称计数改为预计算；UI 100ms、落盘 250ms 节流，最终扫描仍全量提交 |
| `AUDIT-005:PERF-002` | P2 | 已关闭 | 每次窗口 resize 深拷贝 SettingsModel 与 XML | 独立尺寸防抖只写两个字段；单元回归见 EVID-016 |
| `AUDIT-005:RES-003` | P2 | 已关闭 | `.devpiano` 的 presets/events 数组未限长先 `reserve` | 元素/字节预算先校验；`bad_alloc` 返回失败；回归见 EVID-016 |
| `AUDIT-005:RES-004` | P2 | 已关闭 | 大 MIDI 导入/回放事件与缓冲放大 | 共享事件/字节预算；播放拒绝超限 take；回归见 EVID-016 |
| `AUDIT-005:OBS-001` | P2 | 已关闭 | 黑名单插件被静默跳过且摘要误导 | 摘要增加 blacklisted 数量与清除/重试提示；回归见 EVID-014 |
| `AUDIT-005:OBS-003` | P2 | 已关闭 | 状态栏显示预设 UUID 而非名称 | 通过 UUID 查缓存显示名称；用户名称原样显示 |
| `AUDIT-005:TEST-001` | P2 | 已关闭 | 录音会话控制器生产命令层无测试 | 新增 FakeRecordingHost 消费者测试；count-in 取消与文件绑定回归见 EVID-017 |
| `AUDIT-005:QUAL-001` | P3 | 已关闭 | `ScopedDefaultLookAndFeelReset` 置空而非恢复原默认 | 保存并恢复原 LnF；回归见 EVID-017 |
| `AUDIT-005:QUAL-002` | P3 | 已关闭 | 超长测试文件与多 `UnitTest` 聚合 | 三组超大测试按域拆分并共享 support header |
| `AUDIT-005:TEST-002` | P3 | 已关闭 | 自赋值/自证用例不触达生产消费者 | 过滤器使用生产 helper；删除自造 SafePointer 与同源断言 |
| `AUDIT-005:TEST-003` | P3 | 已关闭 | 资源缺失时静默 `return` | 缺失即显式失败 |
| `AUDIT-005:TEST-004` | P3 | 已关闭 | 异步导出取消与插件生命周期无消费者测试 | 工厂注入生命周期测试与后台取消回归见 EVID-017 |
| `AUDIT-005:ENG-001` | P3 | 已关闭 | `TestRunner --include-files` 隐含启用全部 JUCE 测试 | 拆分 includeFiles/includeJuce；未知参数报错；回归见 EVID-017 |
| `AUDIT-005:DOC-001` | P3 | 已关闭 | `zh_CN.loc` 缺扫描目录错误键 | 补齐词条 |
| `AUDIT-005:DOC-003` | P3 | 已关闭 | UI 文档 native 组件路径漂移 | 修正为实际文件路径 |
| `AUDIT-005:ERR-004` | P3 | 已关闭 | `getCustomKeyboard()` 的函数级 static fallback | fallback 改为 `MainComponent` 持有的实例 |
| `AUDIT-005:ERR-017` | P3 | 已关闭 | `CustomKeyboard` 析构不释放鼠标按住的音符 | 析构调用 `releaseHeldMouseNote`；运行回归见 EVID-015 |
| `AUDIT-005:OBS-004` | P3 | 已关闭 | 用户预设/布局名称被传入 `TRANS` | 用户名称不再翻译；固定标签保持 `TRANS` |
| `AUDIT-005:OBS-005` | P3 | 已关闭 | `play-btn` 标题不随语言切换刷新 | 纳入 `refreshTitles`；运行回归见 EVID-015 |
| `AUDIT-005:PERF-003` | P3 | 已关闭 | `TimelineBar` 每 30Hz tick 无条件 repaint | 位置/长度/循环/采样率未变时跳过 repaint |
| `AUDIT-005:QUAL-003` | P3 | 已关闭 | `ComponentFactory::set` 使用 insert | 改为 `insert_or_assign` 并去重 registry 注册 |
| `AUDIT-005:RES-001` | P3 | 已关闭 | `Text` 的 `ideal-height` 原生函数捕获悬空 `this` | 析构移除该属性；运行回归见 EVID-015 |
| `AUDIT-005:RES-002` | P3 | 已关闭 | 设备重准备按未 prepare 插件计算延迟容量 | prepare 后重取延迟并扩容；静态复审见 EVID-016 |
| `AUDIT-005:ERR-018` | P3 | 已关闭 | ChannelMatrix transpose 范围 48 与 Settings 36 不一致 | 统一 -48..48；回归见 EVID-016 |
| `AUDIT-005:ERR-019` | P3 | 已关闭 | SettingsStore 未校验 sampleRate/bufferSize | 非有限/越界值保持模型默认；回归见 EVID-016 |
| `AUDIT-005:ARCH-001` | P3 | 已关闭 | controller 反向依赖 `MainComponent` | 三个 controller 改用窄 host 接口；静态复审见 EVID-016 |
| `AUDIT-005:ARCH-003` | P3 | 已关闭 | `openFromFile` 对同一文件两次完整读取/解析 | 单次读取解析同时产出 take 与 metadata；回归见 EVID-016 |

---

## 1. 审计范围与方法

### 1.1 审计范围

按 2026-12-02 实际清单统计，不沿用历史文件数或行数。`source/` 共 319 个 `.cpp`/`.h`：148 `.cpp`、171 `.h`、74,677 物理行（含空行与注释；不混入 `.inl`/`.loc`/`.json`）。

| 模块 | 当前路径 | 文件数 | 本轮核对的职责 / 覆盖证据 |
| --- | --- | ---: | --- |
| 应用入口与装配 | `source/Main.cpp`、`MainComponent.*`、`MainComponentJiveAccessors.cpp` | 4 | 入口、窗口生命周期、插件/设备守卫、UI 接线、状态栏与焦点 |
| Audio | `source/Audio/` | 40 | 实时回调闭包、预分配、声部/踏板所有权、DSP 参数与 24 槽位池 |
| Recording / Export | `source/Recording/`、`source/Export/` | 30 | Take 时间线、v4 文件准入、MIDI 导入导出、WAV/插件离线渲染、异步取消 |
| Plugin | `source/Plugin/` | 6 | 扫描/缓存恢复/加载/unload/Editor、dead-man's pedal、总线配置 |
| Input / Midi / Core | `source/Input/`、`source/Midi/`、`source/Core/` | 14 | 物理键身份、矩阵、预设模型、和弦/节拍模型 |
| Layout / Settings | `source/Layout/`、`source/Settings/` | 18 | 预设 UUID/事务、设置模型深拷贝、桌面/声学持久化、设置窗口 |
| UI | `source/UI/` | 140 | ViewHost、jive core（101 文件）、原生组件、弹窗、设置面板 |
| 内化 UI 运行时 | `source/UI/jive/core/` | 101 | 包含于 UI 模块；单列子集，不重复计入总数 |
| Diagnostics / Locale | `source/Diagnostics/`、`source/Locale/` | 6 | 日志预算/轮转、MIDI trace、语言表 |
| tests | `source/tests/` | 60 | 58 `.cpp` + 2 `.h`；全部编译接入、类别注册、默认执行与消费者覆盖 |

- 清单与切片：审计生成完整文件清单（319 项）并核对 CMake `target_sources` 差集为 0；6 个只读切片分别覆盖上表模块，主审执行门禁、ADR 对照、文档契约与最终复核。
- 不在实现审查范围：`submodules/JUCE/` 实现不审、不改；仅只读核实黑名单扫描与设备回调等 API 事实。`scripts/`、CI 配置只用于核对门禁契约，不做全面审计。内化 `source/UI/jive/core/` 不按第三方排除。
- 工具/覆盖限制：`codegraph` 索引未用于本轮（仓库索引状态未确认），改用 `read`/`grep`/`lsp` 静态核对；`clang-tidy` 覆盖全部 148 个 `.cpp` 翻译单元；未执行真实商业 VST3、物理声卡、IME/DPI 全矩阵。

### 1.2 审计输入

| 类型 | 路径 / 命令 |
| --- | --- |
| 代码 | `source/**/*.cpp` `source/**/*.h`（319 文件） |
| 测试 | `source/tests/` 全部 60 文件；`source/tests/TestRunner.cpp` 过滤逻辑；`CMakeLists.txt:648-708` |
| 架构文档 | `docs/reference/architecture.md` |
| 项目定位 | `docs/reference/project-scope.md` |
| 路线图 | `docs/roadmap/roadmap.md`、`docs/roadmap/current-iteration.md` |
| 决策记录 | `docs/decisions/` 全部 19 条 ADR（ADR-002/008 已废止） |
| 功能契约 | `docs/reference/features/*.md`、`docs/reference/acceptance.md` |
| 已知问题 | `docs/issues/known-issues.md` |
| 构建系统 | `CMakeLists.txt`、`CMakePresets.json` |
| 验证 | `./scripts/dev.sh self-check`、`wsl-build --configure-only`、`win-build`、`win-test`、`format --check`、`tidy --all` |

### 1.3 严重级别定义

| 优先级 | 定义 | 期望处理 |
| --- | --- | --- |
| P0 | 崩溃、数据损坏、音频毛刺/无声、内存泄漏、线程安全缺陷 | 立即修复，阻断开发 |
| P1 | 高概率稳定性/维护性风险，影响核心路径（演奏/录制/插件） | 当前迭代修复 |
| P2 | 中等风险，影响可维护性、模块边界、测试覆盖或协作效率 | 近期排期 |
| P3 | 低风险改进：命名一致性、注释质量、const 正确性、未使用代码 | 持续跟踪或后续优化 |

### 1.4 状态定义

| 状态 | 定义 |
| --- | --- |
| 未处理 | 已确认问题，尚未开始处理 |
| 处理中 | 已进入实现或验证阶段 |
| 已缓解 | 已有缓解措施，但未完全根除 |
| 已暂缓 | 明确暂缓，并记录风险接受原因 |
| 已关闭 | 已完成修复/验证/文档同步，证据可追踪 |

验证程度与状态、优先级独立：`运行确认 / 静态确认 / 推断待证`。正式问题需运行反例或可复核的可达消费者/契约违反证据；仅推断的候选留在待证区，不计入正式风险统计。

---

## 2. 项目画像

### 2.1 项目类型与核心能力

- 项目类型：桌面 GUI 应用（JUCE 9.0.6，独立可执行文件，VST3 插件宿主）。
- 核心能力：电脑键盘演奏、内置全物理建模钢琴、VST3 扫描/加载/Editor、16 通道矩阵与预设、录制/回放/MIDI 导入导出/WAV 离线渲染、中英运行时切换。

### 2.2 技术栈与运行环境

| 类别 | 当前值 |
| --- | --- |
| 语言 | C++20 |
| 框架 | JUCE 9.0.6（git submodule，未修改） |
| 构建 | CMake + Ninja（WSL/Clang）；MSVC（Windows 镜像） |
| 测试 | JUCE UnitTest，`devpiano_tests`，默认 `DevPiano/*` |
| 格式化 | clang-format-21，WebKit 基、120 列、`InsertBraces` |
| 静态分析 | clang-tidy-21，`--warnings-as-errors=*`，148 TU |
| 警告策略 | Clang `-Werror`；MSVC `/WX` + `/w44365` 等，`external:W0` 排除子模块头（ADR-018） |
| 数据格式 | Preset `.devpiano.preset` v2；演奏 `.devpiano` v4；设置 PropertiesFile/XML |
| 开发环境 | WSL 主树编辑 + Windows 镜像 Debug 构建/测试 |

### 2.3 目录与模块边界

```text
source/
├── Main.cpp / MainComponent.* / MainComponentJiveAccessors.cpp
├── Audio/            40 文件，8,856 行
├── Core/             6 文件，1,355 行
├── Diagnostics/      5 文件，532 行
├── Export/           5 文件，640 行
├── Input/            5 文件，1,623 行
├── Layout/           4 文件，1,601 行
├── Midi/             3 文件，206 行
├── Plugin/           6 文件，1,111 行
├── Recording/        25 文件，7,023 行
├── Settings/         14 文件，3,876 行
├── UI/               140 文件，16,406 行（jive/core 101 文件）
├── Locale/           1 文件
└── tests/            60 文件，28,260 行
```

- 清晰边界：Audio/Recording/Plugin/UI 的领域职责与依赖方向总体稳定；`Core/` 仅含轻量模型；`ViewHost` 仍是业务访问声明式 UI 的唯一门面。
- 模糊边界：`PluginOperationController` 与 `RecordingSessionController` 通过 `MainComponent` 的私有 `friend` 接口完成持久化和 UI 刷新；`MainComponent` 仍负责设备重建序列、设置快照与踏板路由（ARCH-001，P3）。
- 高复杂度热点：`MainComponent.cpp` 1,579 行；`RecordingEngine.cpp` 1,228 行；`AudioEngine.cpp` 1,169 行；`PianoSynthVoice.h` 约 1,4xx 行。规模本身不构成缺陷；本轮以实时闭包、生命周期和跨线程状态转换作为主要风险面。

---

## 3. 分领域审计结果

### 3.1 架构与模块边界

- `MainComponent` 的顶层装配、设备守卫与 UI 接线职责仍在；`PluginOperationController`/`RecordingSessionController` 的持久化与 UI 刷新通过 owner 私有接口反向调用，形成 controller→owner 的隐式耦合。未发现循环 include 或 Core 反向依赖 GUI。
- 头文件依赖：`source/**/*.h` 无 `<JuceHeader.h>`；`pch.h` 仅 STL。
- 评级：**B**
- 结论：分层总体成立，`MainComponent` 的残留职责与 controller 反向依赖属于可渐进收敛的 P3，不应为本轮开展全局重构。
- 关联问题：`AUDIT-005:ARCH-001`、`AUDIT-005:ARCH-002`

### 3.2 代码质量与可维护性

- RAII 与所有权：Audio/Recording/Plugin 的实例、文件流、临时文件均有明确所有者；未发现裸 `delete` 与未关闭文件句柄（`Win32NativeInputBridge` 的 `delete state` 位于 WM_NCDESTROY 收尾路径）。
- const 正确性、命名与注释：与架构文档一致；无 `TODO/FIXME/HACK`，无 `DBG`/`std::cout` 生产残留，无空 `catch`。
- 测试基础设施：`ScopedDefaultLookAndFeelReset` 名称承诺恢复默认 LnF，实际无条件置空；属潜在顺序污染（QUAL-001）。
- 评级：**B**
- 结论：生产代码整洁；可维护性问题集中在测试基础设施与超长测试聚合。
- 关联问题：`AUDIT-005:QUAL-001`、`AUDIT-005:QUAL-002`、`AUDIT-005:QUAL-003`、`AUDIT-005:QUAL-005`、`AUDIT-005:QUAL-006`、`AUDIT-005:QUAL-007`、`AUDIT-005:QUAL-008`、`AUDIT-005:QUAL-009`

### 3.3 线程安全与并发

- 实时路径：`AudioEngine::getNextAudioBlock` 的所有 MIDI/事件容器在 `preparePlaybackResources()` 预分配（`midiBuffer`、`segmentMidiBuffer`、`boundaryMidiBuffer`、`syncPedalTempBuffer` 等 `ensureSize`，`*EventSources` `reserve`）；块首对超协商几何/容量直接静音并累计原子计数。`BuiltinSynthesiser` 为纯音频所有；UI 显示经 `dispatchPendingDisplayEvents()` 回到消息线程。
- 第三方分层：JUCE VST3 适配器的 `SpinLock`/`CriticalSection`/2048 事件上限仍由 known-issues §1 与用户批准的分层验收接受，本轮不重复登记。
- 契约文字：`PluginHost.h` 声明所有 mutation 必须经 `runPluginActionWithAudioDeviceRebuild` 守卫，但 `AudioEngine::prepareToPlay` 在设备启动回调内直接调用 `PluginHost::prepareToPlay`（设备尚未开始回调时安全）。注释未列该例外，易被误读为已确认竞态；本轮作为 DOC-002 而非 THR 登记。实际并发窗口未实测。
- 评级：**B**
- 结论：产品自有实时闭包保持无锁/预分配；未发现新的运行确认线程缺陷，但暂停 Seek 的传输状态覆盖（ERR-020）与 Sync Pedal cut 丢失（ERR-014）需要确定性回归。
- 关联问题：`AUDIT-005:ERR-014`、`AUDIT-005:ERR-020`、`AUDIT-005:PERF-004`、`AUDIT-005:DOC-002`

### 3.4 安全边界

| 检查项 | 评估 |
| --- | --- |
| 文件系统边界：Preset/演奏/设置路径 | 通过；1 MiB 单帧、32 MiB 文件、版本/长度/采样率准入，事务替换保留原目标 |
| 插件加载安全：路径/描述符 | 部分；总线布局强制 stereo 会使部分合法插件整体失败（ERR-002） |
| 用户输入消毒：键位/预设 | 通过；trigger/版本/枚举/数值限幅，缺省保留默认 |
| JSON/XML 解析健壮性 | 通过；失败拒绝且保持当前会话；`var` 类型/有限性校验 |
| MIDI 有效性/边界 | 通过；note/通道/力度、SMF 结构、VLQ/tick 范围校验 |
| 数值安全 | 通过；钳制、`checkedSampleCount`、NaN/Inf 拒绝 |
| 异步回调生命周期 | 失败；插件目录选择器裸 `this`（ERR-001） |
| 崩溃扫描保护 | 部分；pedal 目录/写入失败被忽略（ERR-003） |

- 评级：**B**
- 结论：文件与消息准入稳健；主要风险在插件加载兼容性、异步 UI 回调和崩溃扫描的失败路径。
- 关联问题：`AUDIT-005:SEC-001`、`AUDIT-005:ERR-001`、`AUDIT-005:ERR-002`、`AUDIT-005:ERR-003`、`AUDIT-005:ERR-006`、`AUDIT-005:ERR-008`

### 3.5 资源与性能

- 实时回调：预分配与容量拒绝路径完整；未发现新的回调内堆分配。极端“单块同采样密集 NoteOn + Sync Pedal”可能使 `syncPedalTempBuffer` 超过 `midiBytes*2 + 96 KiB` 预算，仅作为待证候选。
- 插件扫描：每推进一个文件即重建整个插件面板（O(n²) 重名比较 + combo 重填）并同步落盘完整设置（PERF-001）。
- 窗口尺寸：每次 `resized` 尺寸变化触发 `syncSettingsFromUi` + 设备 XML 序列化 + `SettingsModel` 深拷贝（含已知插件 XML）（PERF-002）。
- 首次启动：缓存缺失时在 `MainWindow` 构造期同步全量扫描，无进度/取消（OBS-002）。
- 评级：**B**
- 结论：实时路径稳健；外围扫描、窗口持久化、大文件导入与 Seek 通道恢复的粒度过粗，构成可感知卡顿/内存放大风险。
- 关联问题：`AUDIT-005:PERF-001`、`AUDIT-005:PERF-002`、`AUDIT-005:PERF-003`、`AUDIT-005:PERF-004`、`AUDIT-005:RES-002`、`AUDIT-005:RES-003`、`AUDIT-005:RES-004`、`AUDIT-005:OBS-002`

### 3.6 错误处理与可观测性

- 日志：`DP_LOG_*` 覆盖主要失败路径；文件 sink 预算/轮转/失败停用由既有测试守护；未发现音频线程日志调用。
- 静默失败：`getDeadMansPedalFile()` 忽略 `createDirectory()` 返回值（ERR-003）；黑名单扫描结果以错误文案呈现（OBS-001）；`zh_CN.loc` 缺一条扫描路径错误键（DOC-001）。
- 异步生命周期：`showPluginBrowseDialog` 裸 `this`（ERR-001）；`getCustomKeyboard()` 的函数级 static fallback 可能比 `MidiKeyboardState` 活得更久（ERR-004）。
- 评级：**B**
- 结论：日志基础扎实，但少数失败路径没有用户可见反馈或生命周期防护。
- 关联问题：`AUDIT-005:ERR-001`、`AUDIT-005:ERR-003`、`AUDIT-005:ERR-004`、`AUDIT-005:ERR-005`、`AUDIT-005:ERR-007`、`AUDIT-005:ERR-009`、`AUDIT-005:ERR-010`、`AUDIT-005:ERR-011`、`AUDIT-005:ERR-012`、`AUDIT-005:ERR-013`、`AUDIT-005:ERR-015`、`AUDIT-005:ERR-016`、`AUDIT-005:ERR-017`、`AUDIT-005:ERR-018`、`AUDIT-005:ERR-019`、`AUDIT-005:ERR-020`、`AUDIT-005:ERR-021`、`AUDIT-005:OBS-001`、`AUDIT-005:OBS-005`、`AUDIT-005:DOC-001`

### 3.7 测试体系

- 编译/注册/默认执行：58 个测试 `.cpp` 全部接入 CMake；111 个 `UnitTest` 对象全部以 `DevPiano/` 开头；默认 CTest 运行 111 个套件、471 个 `beginTest` 子测试、353,148 次断言，0 失败。未发现类别漏跑或同名冲突。
- 质量缺口：`RecordingSessionController` 生产命令层未被实例化；多处 UI/combo 用例手工重放生产序列或自赋值；资源缺失时静默 `return`；`WavExportTask::startAsync`/取消与 `PluginHost::load*/prepare/unload` 无消费者测试。
- 隔离：未使用 `addToDesktop`/`DialogWindow`/`isHeadless`；`ScopedTempDir` 统一清理；Logger/Locale 有 RAII 还原。
- 评级：**C**
- 结论：门禁实际执行且全绿，但若以“测试通过”证明生产行为会高估覆盖；假绿模式是当前最主要的测试质量风险。
- 关联问题：`AUDIT-005:TEST-001`、`AUDIT-005:TEST-002`、`AUDIT-005:TEST-003`、`AUDIT-005:TEST-004`、`AUDIT-005:ENG-001`、`AUDIT-005:QUAL-001`、`AUDIT-005:QUAL-002`

### 3.8 文档与配置契约

- 架构/功能文档与实现总体一致：v2 预设、v4 演奏、descriptor 表、24 槽位池、Room/视角、日志预算等均有对应消费者。
- 漂移：`declarative-ui-and-theming.md` 的 native 组件路径（`KeyboardViewport.{h,cpp}`、`StatusBarMidiDot.{h,cpp}`、`native/ColourSwatchButton.*`）与实际文件不符（DOC-003）；`PluginHost.h` 线程契约注释未列设备启动例外（DOC-002）；`zh_CN.loc` 缺一条运行时错误键（DOC-001）。
- 源码 7-bit ASCII：字符串/字符字面量扫描 0 处非 ASCII；中文仅存在于注释与 `.loc`。
- 评级：**B**
- 结论：契约主体同步，剩余为低风险路径与词条漂移。
- 关联问题：`AUDIT-005:DOC-001`、`AUDIT-005:DOC-002`、`AUDIT-005:DOC-003`

### 3.9 工程化与构建

- 源码清单与 CMake：319 文件中全部 `.cpp`（148）出现在 `target_sources`，目录与 CMake 差集为 0。
- 三闸门：`win-build` exit 0；`win-test` 1/1 passed（74.02 s）；`format --check` 0 差异；`tidy --all` exit 0（148 TU，`--warnings-as-errors=*`）。
- 警告策略：MSVC `/WX` 生效，构建 0 错误；Clang 侧本轮只执行 tidy/configure，未执行完整 WSL 构建。
- git 纪律：最近提交符合 Conventional Commits 子集（小写、祈使、单体改动）。
- 评级：**A**
- 结论：门禁实际通过；不把 exit 0 等同于消费者契约或全平台硬件认证。
- 关联问题：`AUDIT-005:ENG-001`

### 3.10 ADR 合规审计

| ADR / 当前状态 | 本轮适用决策及替代关系 | 实现消费者 / 可执行检查 | 结论及验证范围 | 关联问题 |
| --- | --- | --- | --- | --- |
| ADR-001 已采用 | WSL 主树 + Windows 镜像；构建目录分离 | `scripts/dev.sh`、`CMakePresets.json`；本轮 self-check/win-build/win-test 使用镜像 | 合规 | 无 |
| ADR-002 已废止 | 旧 FreePiano 仅参考；`freepiano-src/` 已移除 | 无当前消费者 | 不适用（废止） | 无 |
| ADR-003 已采用 | `PluginFlowSupport` 纯函数、无成员 | `PluginFlowSupport.h` 仅 namespace 自由函数，状态经参数/callback | 合规 | 无 |
| ADR-004 已采用 | JUCE `AudioDeviceManager` 音频后端 | `AudioEngine` 使用 `AudioDeviceManager`；无原生 WASAPI/ASIO/DSound 实现（`ASIO` 仅为 JUCE 设备类型 UI 文案） | 合规 | 无 |
| ADR-005 已采用 | VST3-first，JUCE 插件抽象 | `PluginHost` 使用 `AudioPluginFormatManager`/`VST3PluginFormat`；无 `AEffect`/`dispatch` | 合规 | 无 |
| ADR-006 已采用 | 移除外部 MIDI 设备 | `MidiRouter`/`externalMidi` 全仓 0 命中 | 合规 | 无 |
| ADR-007 已采用 | clang-tidy 只检查，不 `--fix` | `.clang-tidy`；`scripts/`/CI 无 `--fix`；本轮 tidy 只读 | 合规 | 无 |
| ADR-008 已废止 | 由 ADR-014 替代 | 无当前消费者 | 不适用（废止） | 无 |
| ADR-009 已采用 | 物理建模钢琴为默认内置音源 | `PianoSynthVoice.h` 等；`AudioEngine` 默认 piano，保留 Sine | 合规；CPU SLA 未认证单列 | 无 |
| ADR-010 已采用 | BinaryData 打包样式/Token/语言包 | `CMakeLists.txt:404-410`；`StyleCatalog`/`LocaleManager` 消费 | 合规 | 无 |
| ADR-011 已采用 | 现代构建流水线与缓存 | `/Z7`、STL PCH、mold/lld 探测、`ENABLE_TIME_TRACE` | 合规；未测 Release/CI | 无 |
| ADR-012 已采用 | 业务头禁 `<JuceHeader.h>`，细粒度包含 | `source/**/*.h` 0 命中；`pch.h` 仅 STL | 合规 | 无 |
| ADR-013 已采用 | 移除 melatonin_inspector | 全仓无 melatonin 引用/子模块 | 合规 | 无 |
| ADR-014 已采用 | 内化 UI、`ViewHost` 唯一门面、core 稳定 | `ViewHost` 封装解释器；业务文件不直接使用 `::jive::Interpreter/GuiItem`（仅测试解释布局） | 合规；core 稳定资产未改 | 无 |
| ADR-015 已采用 | 完整消息模板、`{0}` 单参数、分类标点 | `PresetFlowSupport` 等使用完整模板；263 个 `TRANS` 键全部有中文条目，占位符一致 | 合规（机制/键覆盖）；未逐条人工验收全部文案 | 无 |
| ADR-016 已采用 | 纯内存 Headless-safe UI 测试 | `source/tests/` 0 处 `addToDesktop`/`DialogWindow`/`isHeadless`；使用 `ViewHost`/`Interpreter`/`drainMessages` | 合规 | 无 |
| ADR-017 已采用 | 钢琴声学参数单一 descriptor 表 | 16 行表 + 行序/键唯一/必填 `static_assert`；Settings/Preset/UI/Export 消费 | 合规 | 无 |
| ADR-018 已采用 | 双平台零警告、源文件级严格告警 | `devpiano_apply_strict_warnings`；`win-build` `/WX` 通过 | 合规（Windows Debug）；Clang 完整构建本轮未执行 | 无 |
| ADR-019 已采用 | 独立 side 扩散层，mid 不变 | `PianoSpatialDiffusion` 位于 `PianoWholeBodyBus` 输出端；`mid` 不参与 | 合规 | 无 |

- 评级：**A**
- 结论：19 条 ADR 的当前有效决策均有实现消费者或可执行检查；已废止条目保留替代关系。未发现 CMPL 级违反；注释/文档偏差按 DOC 登记，另开迭代修订。

---

## 4. 验证记录

### 4.1 命令执行结果

| 验证项 | 平台 / 配置 | 完整命令及工作目录 | 退出码 / 执行状态 | 质量结果 / 实际覆盖 | 证据 ID |
| --- | --- | --- | --- | --- | --- |
| 环境自检 | WSL 调度 | `./scripts/dev.sh self-check`；`/root/repos/devpiano` | exit 0 | cmake/ninja/clang/clangd/compile_commands 可用；`WIN_MIRROR_DIR` 未设，使用默认 `G:\source\projects\devpiano`；Windows PowerShell 与镜像可见 | EVID-001 |
| 编译数据库 | WSL Debug configure | `./scripts/dev.sh wsl-build --configure-only`；仓库根 | exit 0 | `build-wsl-clang` configure 成功，刷新 `compile_commands.json`；仅 configure，不是软件构建 | EVID-002 |
| Debug 构建 | Windows 镜像 / MSVC | `./scripts/dev.sh win-build`；仓库根 | exit 0 | 镜像同步 + `windows-msvc-debug` 34 个构建步骤完成；`/WX` 生效，0 错误 | EVID-003 |
| 默认单元测试 | Windows 镜像 / Debug | `./scripts/dev.sh win-test`；仓库根 | exit 0 | `ctest` 1/1 Test #1 Passed 74.02 s；`Running 111 test(s)`；`Passed: 353148`、`Failed: 0` | EVID-004 |
| 格式检查 | WSL 源树 | `./scripts/dev.sh format --check`；仓库根 | exit 0 | clang-format-21 检查通过，0 差异 | EVID-005 |
| 全量静态检查 | WSL 编译数据库 / Debug | `./scripts/dev.sh tidy --all`；仓库根 | exit 0 | 148 个 `.cpp` 全部执行，`--warnings-as-errors=*`；退出码 0 表示项目诊断 0 | EVID-006 |
| 定向补跑 | Windows 镜像 / Debug | `devpiano_tests.exe --name 'PluginHost: crash-safe scan persistence' --verbose`；`G:\source\projects\devpiano` | exit 0 | 3 个子测试、11 个断言实际执行并通过；用于核实该套件不是零断言跳过 | EVID-007 |
| 词条覆盖扫描 | WSL 源树 | 内联 Python：提取 `TRANS("...")` 与 `zh_CN.loc` 键并比对 | 完成 | 263 个字面量键全部有中文条目；`{0}` 占位符 0 不匹配 | EVID-008 |
| ADR/源码静态核对 | WSL 源树 | `grep`/`read`：JuceHeader、WASAPI/ASIO、AEffect、MidiRouter、addToDesktop、strict warnings、BinaryData、descriptor 守卫 | 完成 | 见 3.10 表；无 CMPL 级违反 | EVID-009 |
| 文档路径核对 | WSL 源树 | 文档中 `source/...` 路径与实际文件比对 | 完成 | 现行功能文档 3 处 native 组件路径漂移（DOC-003） | EVID-010 |

- Debug 构建与测试均使用 Windows 镜像树 `G:\source\projects\devpiano`，未在 WSL 主树跨边界构建。
- `win-build` 与 `win-test` 的 robocopy 退出码 2 表示“存在额外文件”，不是同步失败；脚本继续执行并成功。
- exit 0 只表示对应命令成功；默认测试 111 个套件不等于全部已写测试覆盖所有消费者，见 3.7 与 4.2。

### 4.2 文件统计

| 指标 | 值 |
| --- | --- |
| 源文件总数（`.cpp`） | 148 |
| 头文件总数（`.h`） | 171 |
| 总物理行数（`.cpp` / `.h`，含空行/注释） | 74,677 |
| 测试翻译单元 / 辅助头 | 58 `.cpp` / 2 `.h`（`TestHelpers.h`、`AcousticProbe.h`） |
| 注册 / 默认选择 / 实际执行套件 | 111 / 111 / 111（全部 `DevPiano/*`；JUCE `Files` 默认跳过） |
| 实际子测试 / 通过断言 / 失败 | 471 个 `beginTest` 调用；353,148 次断言通过；0 失败（Windows Debug，单次运行） |
| 单独补跑 / 受限 / 未执行范围 | 仅定向补跑 PluginScanPersistence；WSL 完整构建/测试、Release、商业 VST3/物理声卡/IME/DPI 矩阵未执行 |
| 最大文件 | `source/tests/RecordingEngineTest.cpp`（1,907 行）；生产代码最大 `source/MainComponent.cpp`（1,579 行） |

统计方法：`find source -type f \( -name '*.cpp' -o -name '*.h' \)` + `wc -l`；套件数来自 `TestRunner` 运行日志与 `UnitTest` 构造数量交叉核对；断言数来自 `LastTest.log` 的 `=== Results ===`。静态 `beginTest` 数不是实际执行数，默认 exit 0 不保证全部注册测试均运行。

### 4.3 未执行验证说明

- **WSL 完整构建/测试**：用户未要求额外跨平台验证；本轮只执行 `wsl-build --configure-only` 刷新编译数据库，未运行 `./scripts/dev.sh test`。
- **Release 构建**：未执行；默认仅 Debug。
- **Windows 实际 GUI/手工矩阵**：未通过 `windows-mcp` 执行本轮审计；UAF、插件总线、扫描 UX 与 resize 性能均为静态确认或推断，见 4.5。
- **真实商业 VST3/物理声卡/IME/DPI**：未执行；不将自建夹具或默认 CTest 外推为厂商兼容性或硬件认证。
- **codegraph/Context7**：`codegraph` 索引未使用；`Context7` 未调用（本轮以本地 JUCE 9.0.6 源码核对 API 事实）。工具限制不构成产品反例。

### 4.4 消费者证据与最小复现

| 证据 ID | 关联问题 / 验证程度 | 基线与环境 | 前置与最小输入/代码 | 精确构建/运行方式或可复建配方 | 预期 | 实际观察 / 输出 | 验证范围与限制 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| EVID-001 | 门禁；运行确认 | `dc7f026`；WSL | 无 | `./scripts/dev.sh self-check` | 工具与镜像可用 | exit 0；`[self_check WARN] WIN_MIRROR_DIR not set`，默认镜像可见 | 不触发音频设备 |
| EVID-002 | 门禁；运行确认 | 同上 | 无 | `./scripts/dev.sh wsl-build --configure-only` | configure 成功 | exit 0；`Configuring done`/`Generating done` | 仅 configure |
| EVID-003 | 门禁；运行确认 | Windows 镜像 Debug | 无 | `./scripts/dev.sh win-build` | 构建成功、0 警告 | exit 0；34 步完成；`MSVC validation build completed successfully` | 未运行 GUI |
| EVID-004 | 门禁；运行确认 | Windows 镜像 Debug | 无 | `./scripts/dev.sh win-test` | 默认测试全通过 | `1/1 Test #1 ... Passed 74.02 sec`；`Running 111 test(s)`；`Passed: 353148`；`Failed: 0` | 默认类别；未含 JUCE 内部测试 |
| EVID-005 | 门禁；运行确认 | WSL | 无 | `./scripts/dev.sh format --check` | 0 差异 | exit 0；`clang-format check passed` | 仅 `source/` |
| EVID-006 | 门禁；运行确认 | WSL 编译数据库 | 无 | `./scripts/dev.sh tidy --all` | 项目诊断 0 | exit 0；148 TU 完成 | 不自动修复 |
| EVID-007 | 测试可执行性；运行确认 | Windows 镜像 Debug | `--name 'PluginHost: crash-safe scan persistence'` | 上述命令 | 3 子测试执行 | `Test 1..11 passed`、`Passed: 11`、`Failed: 0` | 仅该套件 |
| EVID-008 | ADR-015/国际化；静态确认 | `dc7f026`；WSL | 提取 `TRANS` 字面量与 `.loc` | 内联 Python 扫描 | 键覆盖与占位符一致 | 263 键，缺失 0，占位符不匹配 0 | 不覆盖运行时拼接/变量键 |
| EVID-009 | ADR 合规；静态确认 | 同上 | 无 | `grep`/`read` | 无禁用 API/聚合头/旧后端 | 见 3.10 | 不替代运行验证 |
| EVID-010 | DOC-003；静态确认 | 同上 | 文档路径 | 文档 `source/...` 与实际文件比对 | 路径存在 | `KeyboardViewport.{h,cpp}` 实际仅 `.h`；`StatusBarMidiDot.{h,cpp}` 实际仅 `.h`；`native/ColourSwatchButton.*` 实际在 `source/UI/` | 仅现行功能文档；历史 archive 不据此改写 |
| EVID-011 | 5.5 ID 覆盖；静态确认 | 同上 | 第 8 章 8.1 表 + 8.2 中已缓解项 + 第 5 章路线 | 内联 Python 提取 `AUDIT-005:*` 与 `AUDIT-004:THR-001`/`PERF-001`，集合比较 | 非已关闭项全部出现在路线 | 53 新 + 2 已缓解 = 55；路线 55；缺失 0、多余 0、重复 0 | 解析按表格 ID 文本；不替代人工语义复核 |
| EVID-012 | Phase A 复审；运行确认 | `main` @ `dca3f2c` + `1556c87`；Windows 镜像 Debug | Phase A 7 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "AudioEngine: AUDIT-005 phase A boundaries"`、`--name "RecordingEngine: sample and identity boundaries"`、`--name "RecordingFlow: command selection state machine"`；`./scripts/dev.sh format --check`；`./scripts/dev.sh tidy --all` | Debug 构建、默认 CTest、定向套件与门禁通过 | `win-build` exit 0（5 步）；`win-test` CTest 1/1 Passed 41.22 s；定向套件 Passed 11 / 309 / 52，Failed 0；`format --check` exit 0；`tidy --all` exit 0（148 TU） | 仅 Debug 与默认测试类别；ERR-014 的块内并发竞态无确定性注入，保留静态修复证据；未执行 Release、GUI、商业插件或声卡 |
| EVID-013 | Phase B 复审；运行确认 | `main` @ `06f1ae1` + `90dfda3` + `a80cd73`；Windows 镜像 Debug | Phase B 10 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "PerformancePreset: save/load round-trip"`、`--name "PerformancePreset: directory scan and cache consistency"`、`--name "MidiTrackMergeEngine"`；`./scripts/dev.sh tidy`（仅变更文件，非全量） | 数据准入、扫描、MIDI 重映射与默认门禁通过 | `win-build` exit 0；`win-test` CTest 1/1 Passed 37.79 s；定向套件 Passed 930 / 9 / 97，Failed 0；增量 tidy exit 0（48.8 s） | 仅 Debug；ERR-005/ARCH-002/QUAL-005/QUAL-007 依赖 MainComponent/原生弹窗，保留静态确认；按用户要求未运行全量 tidy、Release、GUI、商业插件或声卡 |
| EVID-014 | Phase C 复审；运行确认 | `main` @ `964d7f5` + `8adced4`；Windows 镜像 Debug | Phase C 7 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "PluginHost: known-list XML round-trip"`、`--name "PluginHost: crash-safe scan persistence"`；`./scripts/dev.sh tidy source/tests/PluginHostXmlTest.cpp`（增量） | 插件生命周期、扫描摘要与门禁通过 | `win-build` exit 0；`win-test` CTest 1/1 Passed 40.93 s；定向套件 Passed 28 / 12，Failed 0；增量 tidy exit 0（18.4 s） | 仅 Debug；ERR-001/ERR-003 与 OBS-002 首次可见耗时保留静态确认；按用户要求未运行全量 tidy、Release、真实 GUI、商业插件或声卡 |
| EVID-015 | Phase D 复审；运行确认 | `main` @ `009a2fc` + `36805c7` + `d54c07d`；Windows 镜像 Debug | Phase D 12 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "ViewHost"`、`--name "CustomKeyboard: hit mapping and octave scrolling"`、`--name "StyleCatalog"`；`./scripts/dev.sh tidy`（仅变更文件）；`./scripts/dev.sh format --check` | UI 生命周期、显示名称、Timeline 与工厂门禁通过 | `win-build` exit 0；`win-test` CTest 1/1 Passed 48.87 s；定向套件 Passed 43 / 176177 / 178，Failed 0；增量 tidy exit 0（133.6 s）；`format --check` exit 0 | 仅 Debug；ERR-009/010/011/012、OBS-003/004 与 PERF-003 保留静态确认；未运行全量 tidy、Release、真实 GUI 或商业插件 |
| EVID-016 | Phase E 复审；运行确认 | `main` @ `57cff60` + `4c28913` + `78ed986` + `ce290a4`；Windows 镜像 Debug | Phase E 8 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "SettingsStore: save/load round-trip"`、`--name "SettingsStore: scheduleSave merge semantics"`、`--name "PerformanceFile"`、`--name "RecordingEngine: playback basic"`、`--name "RecordingEngine: capacity / dropped events"`、`--name "AppStateAndSerialization"`、`--name "PluginOperationController: decisions and restore plans"`、`--name "RecordingSession: SEC-002 Take file and metadata ownership"`；`./scripts/dev.sh tidy`（仅变更文件）；`./scripts/dev.sh format --check` | 文件/导入/播放预算、设置边界、controller 接口与门禁通过 | `win-build` exit 0；`win-test` CTest 1/1 Passed 47.69 s；定向套件 Passed 62 / 48 / 191 / 38 / 4 / 168 / 16 / 85，Failed 0；增量 tidy exit 0（123.2 s）；`format --check` exit 0 | 仅 Debug；RES-002 与 ARCH-001 保留静态/编译确认；PERF-002 未做真实拖动计时；未运行全量 tidy、Release、真实 GUI 或商业插件 |
| EVID-017 | Phase F 复审；运行确认 | `main` @ `db0b5d0`；Windows 镜像 Debug | Phase F 9 项 | `./scripts/dev.sh win-build`；`./scripts/dev.sh win-test`；定向 `--name "TestRunner: command-line options"`、`--name "RecordingSessionController: production commands"`、`--name "PluginHost: known-list XML round-trip"`、`--name "Export: WavExportTask background execution"`、`--name "FilterComboVisibilityAdaptation"`、`--name "ViewHost"`；`./scripts/dev.sh tidy`（仅变更文件）；`./scripts/dev.sh format --check` | 测试消费者、runner 语义、资源失败、拆分与门禁通过 | `win-build` exit 0；`win-test` CTest 1/1 Passed 41.71 s；定向套件 Passed 16 / 10 / 41 / 16 / 12 / 43，Failed 0；增量 tidy 首轮失败后仅复检失败文件 exit 0；`format --check` exit 0 | 仅 Debug；未运行全量 tidy、Release、真实 GUI、商业插件或声卡；拆分后套件由默认 CTest 覆盖 |

### 4.5 待用户手工验证清单

| 关联问题 / 证据 | Windows / 插件 / 声卡场景 | 前置与隔离/备份 | 应检查的不变量 | 尚未验证的影响 / 受限原因 |
| --- | --- | --- | --- | --- |
| `AUDIT-005:ERR-001` | 打开插件目录选择器后立即关闭主窗口/退出 | 使用可丢弃的设置副本与临时目录 | 回调不得访问已销毁的 `MainComponent`；无 ASan/崩溃 | 原生对话框回调时序未在 Windows 实机复现 |
| `AUDIT-005:ERR-002` | 加载主输入为 mono/非 stereo 的 VST3 效果器；离线导出同一插件 | 复制插件与工程，不覆盖真实文件 | 总线布局应回退或仅报告兼容性错误；不得整体丢弃实例 | 需要具体 mono 输入插件；未执行 |
| `AUDIT-005:PERF-001` / `PERF-002` | 大型 VST3 目录扫描；连续拖动窗口 2 s | 使用 500+ 假描述或独立缓存 | 扫描/拖动不出现可感知卡顿；设置最终值正确落盘 | 未测量帧时间/写盘次数 |
| `AUDIT-005:OBS-003` / `OBS-004` | 中文界面选择/命名用户预设与布局 | 复制预设目录 | 状态栏显示预设名称而非 UUID；用户名称不被误译 | 未执行实际窗口 |
| `AUDIT-005:OBS-002` | 删除插件缓存后首次启动，扫描目录含多个插件 | 独立设置文件 | 窗口应先可见；扫描可取消/显示进度 | 首次启动耗时未测量 |

---

## 5. 修复路线图

> 实施阶段（AUDIT-005 Phase A–F）、阶段依赖与出口见 [当前迭代](../roadmap/current-iteration.md#1-audit-005-修复阶段)。本章保留按优先级与状态的路线，不复制阶段计划；第 8 章仍是问题状态唯一源。

按第 8 章完整 ID 逐项引用；已关闭项不纳入未闭环路线集合。

### 5.1 立即处理（P0）

- 无。

### 5.2 当前迭代处理（P1）

- [x] `AUDIT-005:ERR-020`：暂停态 Seek 时同步更新 `pausedPlaybackCursor`，或恢复播放优先使用 `getPlaybackPositionInTakeSamples()`；补控制器级暂停 seek→play 回归。
- `THR-001`、`PERF-001`（AUDIT-004 已缓解项）保持分层验收，复审时间与重开条件见 5.5。

### 5.3 近期排期（P2）

- [x] `AUDIT-005:ERR-001`：为插件目录选择器回调使用 `Component::SafePointer<MainComponent>`，并在回调内检查 controller 存活。
- [x] `AUDIT-005:ERR-002`：总线配置区分输出/输入失败；主输入非 stereo 时回退插件默认布局或仅禁用输入总线，不丢弃实例。
- [x] `AUDIT-005:ERR-003`：检查 `createDirectory()`/pedal 写入结果；失败时记录 `DP_LOG_WARN` 并继续无崩溃保护扫描。
- [x] `AUDIT-005:PERF-001`：扫描步进只更新增量状态；面板重建合并到消息线程节流；落盘按增量/防抖而非每插件全量。
- [x] `AUDIT-005:PERF-002`：窗口尺寸持久化只更新尺寸字段并防抖，避免每次 resize 深拷贝 XML/设备状态。
- [x] `AUDIT-005:OBS-001`：扫描摘要区分 blacklisted 插件，提供“重试/清除黑名单”入口或至少明确日志与 UI 提示。
- [x] `AUDIT-005:OBS-002`：首次启动扫描改为分片/异步并显示进度，避免构造期同步阻塞。
- [x] `AUDIT-005:OBS-003`：状态栏用预设名称（通过 UUID 查缓存）替代 UUID。
- [x] `AUDIT-005:TEST-001`：为 `RecordingSessionController` 的生产命令层增加无头消费者测试（count-in 取消、导出取消、Take 绑定保持）。
- [x] `AUDIT-005:ARCH-002`：启动回退 Default 时不覆盖 Settings 的键盘显示/逐键自定义；统一显示字段的唯一来源或明确清除 Settings 字段。
- [x] `AUDIT-005:ERR-005`：删除失败时保持当前会话与预设绑定，不显示成功消息；失败路径显式提示。
- [x] `AUDIT-005:ERR-006`：导入/扫描拒绝或重新分配重复 UUID；索引激活也走 UUID 唯一性校验。
- [x] `AUDIT-005:SEC-001`：预设数值字段先转有限 `double`、clamp 到目标范围，再转整数/位域；拒绝 NaN/Inf/超范围。
- [x] `AUDIT-005:ERR-008`：预设 ChannelMatrix 缺字段时使用恒等映射/默认 followKey/active=true，与 Settings 序列化一致。
- [x] `AUDIT-005:ERR-009`：关闭 Settings/插件 Editor 后对账 `heldKeys` 与 CC64/66/67，避免悬挂音/持续踏板。
- [x] `AUDIT-005:ERR-010`：`handleConfirm` 前检查 `completed`，确认/取消回调只触发一次。
- [x] `AUDIT-005:ERR-011`：`closeAsync` 记录窗口身份/序号，关闭前校验仍是同一窗口。
- [x] `AUDIT-005:ERR-012`：`buildJiveUi` 入口统一置空控件指针，失败分支不保留悬空指针。
- [x] `AUDIT-005:ERR-013`：调号下拉与 `keySignatureToString` 覆盖 -7..+7，补 -6/-7/+7。
- [x] `AUDIT-005:ERR-014`：`setPedalDown(false)` 的 cut 不被块尾丢弃；块内新武装的 cut 必须在下一次处理中消费。
- [x] `AUDIT-005:ERR-015`：预设边界先应用声学快照再派发同采样事件，与离线路径一致。
- [x] `AUDIT-005:ERR-016`：录制预设的 unaCorda 基线不覆盖现场 CC67；明确现场/回放踏板合并语义并加回归。
- [x] `AUDIT-005:RES-003`：`.devpiano` 的 presets/events 数组先校验元素上限再 `reserve`；捕获 `bad_alloc` 并保持会话。
- [x] `AUDIT-005:RES-004`：为导入事件数与播放缓冲设独立上限，避免 take 复制 + 8 个 MIDI 缓冲 + 按字节 reserve 的内存放大。
- [x] `AUDIT-005:PERF-004`：Seek/循环回跳的通道状态恢复改为增量/缓存，避免音频线程 O(N) 扫描与突发约 2k 控制器事件。
- [x] `AUDIT-005:ERR-021`：`autoAssignIfSingleChannel` 不重映射无音符轨的 CC/Program，保持独立踏板/控制器轨作用于原通道。

### 5.4 后续优化（P3）

- [x] `AUDIT-005:ERR-004`：移除函数级 static fallback 或改为受 owner 生命周期约束的实例。
- [x] `AUDIT-005:OBS-004`：用户可控预设/布局名称不传给 `TRANS`；仅翻译固定标签。
- [x] `AUDIT-005:ARCH-001`：以 `PluginUiPort`/`SettingsPersistencePort` 等窄接口逐步解除 controller→owner 反向依赖。
- [x] `AUDIT-005:QUAL-001`：`ScopedDefaultLookAndFeelReset` 保存并恢复原默认 LnF。
- [x] `AUDIT-005:QUAL-002`：拆分超长测试文件，降低单例顺序依赖。
- [x] `AUDIT-005:TEST-002`：用生产填充/隐藏函数替换自赋值与手工重放用例。
- [x] `AUDIT-005:TEST-003`：资源缺失改为显式失败或可报告 skip。
- [x] `AUDIT-005:TEST-004`：补 `WavExportTask` 取消与 `PluginHost` load/prepare/unload 的消费者测试。
- [x] `AUDIT-005:ENG-001`：修正 `--include-files` 语义；未知参数返回 parse error。
- [x] `AUDIT-005:DOC-001`：补齐 `zh_CN.loc` 缺失键。
- [x] `AUDIT-005:DOC-002`：修订 `PluginHost.h` 线程契约注释，列明设备启动回调例外或收紧实现。
- [x] `AUDIT-005:DOC-003`：修正 `declarative-ui-and-theming.md` 的 native 组件路径。
- [x] `AUDIT-005:RES-001`：`Text` 析构时移除共享树中的 `ideal-height` 原生函数，或改为不捕获 `this`。
- [x] `AUDIT-005:RES-002`：设备重准备时用 prepare 后的真实插件延迟计算容量/故障判定。
- [x] `AUDIT-005:ERR-017`：`CustomKeyboard` 析构时释放鼠标按住的音符。
- [x] `AUDIT-005:ERR-018`：统一 ChannelMatrix transpose 范围（注释/预设/Settings 一致）。
- [x] `AUDIT-005:ERR-019`：`SettingsStore` 读取时校验 sampleRate/bufferSize 为有限正数与合理范围。
- [x] `AUDIT-005:OBS-005`：`play-btn` 纳入 `refreshTitles`，语言切换后刷新标题。
- [x] `AUDIT-005:PERF-003`：`TimelineBar::setTimeline` 仅在位置/长度/循环变化时 repaint。
- [x] `AUDIT-005:QUAL-003`：`ComponentFactory::set` 覆盖语义明确化，去重 ViewHost 与 registry 的重复注册。
- [x] `AUDIT-005:QUAL-005`：重命名仅在 `currentPresetId == presetUuid` 时更新当前身份。
- [x] `AUDIT-005:QUAL-006`：预设 keyCode 准入时调用 `normalisePhysicalKeyCode` 并拒绝 0/重复。
- [x] `AUDIT-005:QUAL-007`：Group 切换纳入 Settings/预设持久化或明确不持久化。
- [x] `AUDIT-005:QUAL-008`：`captureAcousticSnapshot` 直接采集 unaCorda，删除两个调用点补丁。
- [x] `AUDIT-005:QUAL-009`：同音 retrigger 同步更新 `noteOnTime`，避免刚重击声部被优先偷取。
- [x] `AUDIT-005:ARCH-003`：`openFromFile` 单次解析同时产出 take 与 metadata，避免双倍 IO 与跨版本错配窗口。

### 5.5 ID 覆盖率校验

从第 8 章正式表与已知复核区提取全部非已关闭项，与上述路线项去重排序后用 `comm` 比较。本轮非已关闭项为 53 个新问题 + 2 个已缓解历史项（`AUDIT-004:THR-001`、`AUDIT-004:PERF-001`）；52 个已关闭历史项不进入未闭环集合。

- 初审时非已关闭唯一项 / 路线引用唯一项：55 / 55。
- Phase A 复审关闭 7 项、Phase B 复审关闭 10 项、Phase C 复审关闭 7 项、Phase D 复审关闭 12 项、Phase E 复审关闭 8 项、Phase F 复审关闭 9 项后，第 8 章非已关闭项为 2（均为历史已缓解）；路线保留关闭记录，不重复计入未闭环集合。
- 重复 / 缺失 / 多余：0 / 0 / 0（比较命令与输出见 EVID-011）。
- 已缓解项在路线中保留复审时间与重开条件：下一次本地化/预设小阶段验收及下一次 JUCE 或插件事件路径变更前复核 `THR-001`、`PERF-001`。

---

## 6. 最终结论

### 6.1 当前判断

核心实时路径、文件准入/事务、发音身份、预设 UUID 与工程门禁保持稳健；本轮未发现 P0/P1 新产品缺陷。主要问题集中在预设失败路径与数值准入、实时边界顺序/Sync Pedal 竞态、外围生命周期（异步回调、静态 fallback）、插件加载兼容性、扫描/窗口持久化粒度，以及测试体系“PASS 但未触达生产”的假绿。总体评级 **B**。

### 6.2 是否建议继续新增功能

**有条件**：可继续小步功能演进，但必须先处理 ERR-020（暂停 Seek）、ERR-005/SEC-001（删除失败、数值 UB）、ERR-014/ERR-015（实时踏板与边界顺序）以及 ERR-001/ERR-002，再补齐 TEST-001 的控制器回归；否则新增预设/插件/录制功能会叠加在未受保护的路径上。

### 6.3 是否建议先重构 / 补测试 / 补文档

- 重构：**有条件**（P3）。`MainComponent` 的职责残留与 controller 反向依赖可随下一次相关功能改动渐进收口，不需要全局重写。
- 补测试：**是**。优先 `RecordingSessionController` 命令层、`WavExportTask` 取消、`PluginHost` load/prepare/unload，以及把自赋值/手工重放用例改为生产消费者测试。
- 补文档：**是**（P3）。修正 native 组件路径、`PluginHost.h` 线程契约注释与缺失的 locale 键。

### 6.4 下一步

1. 执行发布前真实 GUI、商业插件与物理声卡手工验收。
2. 在下一次本地化或插件事件路径变更前复核 `AUDIT-004:THR-001`、`AUDIT-004:PERF-001` 两项已缓解历史项。
3. 按 roadmap 进入正式发布准备。

---

## 7. 复审记录

### 7.1 初次审计（2026-12-02）

- 复审基线：`main` @ `dc7f0268919638d290d32bac7df29aa83c9f2a7a`，工作树干净。
- 原报告/原问题身份：AUDIT-004 的 54 项（52 已关闭、2 已缓解）进入已知复核区；本轮未发现需要重开的直接反证。
- 已关闭问题与直接验证：默认 CTest 111 套件、353,148 断言通过（EVID-004）；全量 tidy 0 诊断（EVID-006）；ADR-012/016/017 等静态核对（EVID-009）。既有项的原触发条件未被本轮测试逐一重放，复核结论为“无新反证、保持原状态”，不改写 AUDIT-004。
- 状态变化：无；`AUDIT-004:THR-001`、`AUDIT-004:PERF-001` 维持已缓解。
- 新增：53 项本轮新发现（1 P1、26 P2、26 P3），见第 8 章。
- 验证命令与范围：见 4.1；未执行 WSL 完整构建/测试、Release、真实 GUI/商业插件/物理声卡。
- 复审结论：软件层面可继续有条件推进；暂停 Seek、预设失败路径、实时边界顺序、测试假绿与插件加载边界是新增关注点。

### 7.2 Phase A 修复复审（2026-12-02）

- 复审基线：Phase A 代码提交 `1569761`、`dca3f2c`、`1556c87`；复审前工作树干净。
- 关闭项：`ERR-020`（暂停 Seek 存 idle target、恢复优先 idle target）、`ERR-014`（删除块尾无条件 cut 清除）、`ERR-015`（快照先于边界 MIDI，同采样现场事件不再计入 pre-boundary）、`ERR-016`（现场 CC67 一旦出现即优先于录制基线）、`PERF-004`（2048 事件 checkpoint + 只扫描尾部 + 仅发非默认控制器）、`QUAL-008`（快照直接采集 unaCorda，删除调用点补丁）、`QUAL-009`（retrigger 刷新窃取排序）。
- 直接验证：`AudioEngine: AUDIT-005 phase A boundaries` Passed 11；`RecordingEngine: sample and identity boundaries` Passed 309；`RecordingFlow: command selection state machine` Passed 52；默认 CTest 1/1 Passed 41.22 s；`win-build`、`format --check`、`tidy --all` 均 exit 0（EVID-012）。
- 限制：`ERR-014` 的触发依赖音频块内并发 `setPedalDown(false)`，现有套件无确定性注入点；以删除块尾清除的静态证明 + SyncPedal 既有回归确认，未冒充运行竞态复现。未执行 Release、真实 GUI、商业插件或物理声卡。
- 状态变化：7 项由未处理改为已关闭；第 8 章非已关闭项降至 48（46 新 + 2 已缓解）。Phase B 见 7.3；Phase C–F 未开始。

### 7.3 Phase B 修复复审（2026-12-02）

- 复审基线：Phase B 代码提交 `06f1ae1`、`90dfda3`、`a80cd73`；复审前工作树干净。
- 关闭项：`ERR-005`（删除失败保持会话并报错）、`SEC-001`（有限 double/限幅后再转整数）、`ERR-006`（扫描/导入拒绝重复 UUID，索引激活校验歧义）、`ERR-008`（ChannelMatrix 缺字段使用恒等/active/follow-key 默认）、`ERR-013`（调号按音级覆盖 -7..+7）、`ERR-021`（autoAssign 保留无音符控制器轨原通道）、`ARCH-002`（启动 Default 保留 Settings 显示字段）、`QUAL-005`（重命名仅当前预设重绑）、`QUAL-006`（keyCode 规范化并拒绝 0/重复）、`QUAL-007`（切组触发设置与当前预设保存）。
- 直接验证：`PerformancePreset: save/load round-trip` Passed 930；`PerformancePreset: directory scan and cache consistency` Passed 9；`MidiTrackMergeEngine` Passed 97；默认 CTest 1/1 Passed 37.79 s；`win-build` 与增量 `tidy` exit 0（EVID-013）。
- 限制：`ERR-005`/`ARCH-002`/`QUAL-005`/`QUAL-007` 依赖 `MainComponent` 与原生弹窗，保留静态代码复审；未运行全量 tidy、Release、真实 GUI、商业插件或物理声卡。
- 状态变化：10 项由未处理改为已关闭；第 8 章非已关闭项降至 38（36 新 + 2 已缓解）。Phase C 见 7.4；Phase D–F 未开始。

### 7.4 Phase C 修复复审（2026-12-02）

- 复审基线：Phase C 代码提交 `964d7f5`、`8adced4`；复审前工作树干净。
- 关闭项：`ERR-001`（目录选择器 SafePointer）、`ERR-002`（mono 输入/output-only 回退）、`ERR-003`（dead-man's pedal 目录失败告警与临时目录回退）、`PERF-001`（面板计数预计算 + 100/250 ms 节流）、`OBS-001`（blacklisted 摘要与重试提示）、`OBS-002`（首次扫描改为 AsyncUpdater 分步、窗口先显示）、`DOC-002`（PluginHost 线程契约补设备启动例外）。
- 直接验证：`PluginHost: known-list XML round-trip` Passed 28（含 mono 输入回退）；`PluginHost: crash-safe scan persistence` Passed 12（含 blacklisted 摘要）；默认 CTest 1/1 Passed 40.93 s；`win-build` 与增量 tidy exit 0（EVID-014）。
- 限制：`ERR-001`/`ERR-003` 与 `OBS-002` 的首次可见耗时仍为静态确认；未执行全量 tidy、Release、真实 GUI、商业插件或物理声卡。
- 状态变化：7 项由未处理改为已关闭；第 8 章非已关闭项降至 31（29 新 + 2 已缓解）。Phase D 见 7.5；Phase E–F 未开始。

### 7.5 Phase D 修复复审（2026-12-02）

- 复审基线：Phase D 代码提交 `009a2fc`、`36805c7`、`d54c07d`；复审前工作树干净。
- 关闭项：`ERR-004`（fallback 改为 owner 持有）、`ERR-009`（内部窗口关闭后按实时修饰键对账键/踏板）、`ERR-010`（确认前检查 `completed`）、`ERR-011`（窗口序号校验延迟关闭）、`ERR-012`（重建前清空控件指针）、`ERR-017`（析构释放鼠标按住音符）、`OBS-003`（状态栏显示预设名称）、`OBS-004`（用户名称不再 `TRANS`）、`OBS-005`（play-btn 纳入标题刷新）、`PERF-003`（Timeline 未变化跳过 repaint）、`QUAL-003`（工厂覆盖语义与去重注册）、`RES-001`（Text 析构移除原生函数）。
- 直接验证：`ViewHost` 43 通过（含工厂覆盖与 Text 属性移除）；`CustomKeyboard: hit mapping and octave scrolling` 176177 通过（含析构 NoteOff）；`StyleCatalog` 178 通过（含 play 标题切换）；默认 CTest 1/1 Passed 48.87 s；`win-build`、增量 tidy 与 `format --check` exit 0（EVID-015）。
- 限制：`ERR-009`/`ERR-010`/`ERR-011`/`ERR-012`、`OBS-003`/`OBS-004` 与 `PERF-003` 保留静态确认；未执行全量 tidy、Release、真实 GUI 或商业插件。
- 状态变化：12 项由未处理改为已关闭；第 8 章非已关闭项降至 19（17 新 + 2 已缓解）。Phase E 见 7.6；Phase F 未开始。

### 7.6 Phase E 修复复审（2026-12-02）

- 复审基线：Phase E 代码提交 `57cff60`、`4c28913`、`78ed986`、`ce290a4`；复审前工作树干净。
- 关闭项：`PERF-002`（尺寸独立防抖只写两个字段）、`RES-002`（prepare 后重取插件延迟并扩容）、`RES-003`（presets/events/字节预算 + `bad_alloc` 失败）、`RES-004`（导入事件预算、播放 take 拒绝与容量上限）、`ERR-018`（统一 -48..48）、`ERR-019`（sampleRate/bufferSize 读取校验）、`ARCH-001`（三个 controller 改用窄 host 接口）、`ARCH-003`（单次读取解析产出 take 与 metadata）。
- 直接验证：`SettingsStore` 62 / 48、`PerformanceFile` 191、`RecordingEngine` 38 / 4、`AppStateAndSerialization` 168、`PluginOperationController` 16、`RecordingSession: SEC-002` 85，均 0 失败；默认 CTest 1/1 Passed 47.69 s；`win-build`、增量 tidy 与 `format --check` exit 0（EVID-016）。
- 限制：`RES-002` 与 `ARCH-001` 为静态/编译确认；`PERF-002` 未做真实窗口拖动计时；未执行全量 tidy、Release、真实 GUI 或商业插件。
- 状态变化：8 项由未处理改为已关闭；第 8 章非已关闭项降至 11（9 新 + 2 已缓解）。Phase F 见 7.7。

### 7.7 Phase F 复审（2026-12-03）

- 复审基线：Phase F 代码提交 `db0b5d0`；复审前工作树干净。
- 关闭项：`QUAL-001`（恢复原默认 LnF）、`QUAL-002`（三组超大测试按域拆分）、`TEST-001`（录音命令层消费者）、`TEST-002`（生产 helper 与自证用例清理）、`TEST-003`（资源缺失显式失败）、`TEST-004`（插件生命周期与后台导出取消）、`ENG-001`（runner 参数语义）、`DOC-001`（locale 键）、`DOC-003`（native 路径）。
- 直接验证：`TestRunner: command-line options` 16、`RecordingSessionController: production commands` 10、`PluginHost: known-list XML round-trip` 41、`Export: WavExportTask background execution` 16、`FilterComboVisibilityAdaptation` 12、`ViewHost` 43，均 0 失败；默认 CTest 1/1 Passed 41.71 s；`win-build` 与 `format --check` exit 0；增量 tidy 首轮仅报 `TestRunnerOptionsTest` 两处，修复后复检 exit 0（EVID-017）。
- 限制：未执行全量 tidy、Release、真实 GUI、商业插件或物理声卡；拆分后新增套件由默认 CTest 覆盖，未单独重复计数。
- 状态变化：9 项由未处理改为已关闭；第 8 章非已关闭项为 2（均为历史已缓解）。Phase F 完成。

---

## 8. 附录：问题总表（登记表）

### 8.1 本轮新发现

| ID | 领域 | 问题标题 | 优先级 | 状态 | 来源 | 验证程度 | 影响摘要 | 原始证据 / 验证 / 复审引用 | 风险接受原因 | 重开条件 | 下一步 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `AUDIT-005:ERR-001` | 错误处理/生命周期 | 插件目录选择器异步回调裸捕获 `this` | P2 | 已关闭 | 新发现 | 静态确认 | 选择器回调在 `MainComponent` 销毁后执行时访问已释放对象与 controller | `source/MainComponentJiveAccessors.cpp:131-141`；对照同文件 `:852` 的 `SafePointer` 用法；EVID-004 未覆盖该路径；复审 EVID-014 | - | 原生选择器回调时序在 Windows 实机复现 | 维持回归 |
| `AUDIT-005:ERR-002` | 错误处理/插件 | `configureDefaultBuses` 强制主输入为 stereo，mono 输入插件整体失败 | P2 | 已关闭 | 新发现 | 运行确认 | 单声道输入插件加载/离线导出整体失败；需插件触发 | `source/Plugin/PluginHost.cpp:438-459,330-337`；`source/Recording/PluginOfflineRenderer.cpp:55`；无 mono 输入插件实测；复审 EVID-014 | - | 以 mono 输入 VST3 桩复现 `setBusesLayout` 失败 | 维持回归 |
| `AUDIT-005:ERR-003` | 错误处理/持久化 | dead-man's pedal 目录创建失败被忽略 | P2 | 已关闭 | 新发现 | 静态确认 | 不可写目录下崩溃保护静默失效；后续扫描在同一崩溃插件处反复中断 | `source/Plugin/PluginHost.cpp:430-437`；`createDirectory()` 返回值未检查；无失败日志；复审 EVID-014 | - | 只读目录/不存在父目录下扫描并观察黑名单 | 维持回归 |
| `AUDIT-005:ERR-004` | 错误处理/生命周期 | `getCustomKeyboard()` 的函数级 static fallback 比 `MidiKeyboardState` 活得更久 | P3 | 已关闭 | 新发现 | 静态确认 | 布局加载失败时静态 fallback 在退出析构访问已销毁的 `MidiKeyboardState` | `source/MainComponentJiveAccessors.cpp:563-570`；`source/UI/CustomKeyboard.cpp:253-265`；复审 EVID-015 | - | 强制 `loadLayout` 失败并退出，ASan 检查 | 改为受 owner 生命周期约束的实例或避免静态引用 |
| `AUDIT-005:PERF-001` | 性能 | 扫描每步全量重建插件面板并落盘完整设置 | P2 | 已关闭 | 新发现 | 运行确认（面板）；静态确认（节流/落盘） | n 个插件产生 O(n²) 重名比较/combo 重填与 n 次完整设置写入 | `source/Plugin/PluginOperationController.cpp:294-300`；`source/UI/PluginPanelStateBuilder.cpp:11-16`；`source/Plugin/PluginHost.cpp:114-122`；复审 EVID-014 | - | 500+ 假描述扫描微基准 | 维持回归 |
| `AUDIT-005:PERF-002` | 性能 | 每次窗口 resize 深拷贝 SettingsModel 与 XML | P2 | 已关闭 | 新发现 | 运行确认 | 拖动窗口时重复 UI 读取、设备 XML 序列化与已知插件 XML 深拷贝 | `source/Main.cpp:152-154`；`source/MainComponent.cpp:657-672,1450-1463`；`source/Settings/SettingsModel.h:266-320`；复审 EVID-016 | - | 连续拖动并统计拷贝/写盘次数 | 仅更新尺寸字段并防抖 |
| `AUDIT-005:OBS-001` | 可观测性 | 黑名单插件被静默跳过且扫描摘要误导 | P2 | 已关闭 | 新发现 | 运行确认 | 黑名单插件不进入 `failedFiles`，日志称 deferred；无清除/重试入口 | `source/Plugin/PluginHost.cpp:87-95,140-145`；`submodules/JUCE/.../juce_PluginDirectoryScanner.cpp:104-116`；`juce_KnownPluginList.cpp:185-186`；复审 EVID-014 | - | 构造 blacklist 后扫描，检查 types/failed/summary | 维持回归 |
| `AUDIT-005:OBS-002` | 可观测性/启动 | 首次启动缓存缺失时构造期同步全量扫描 | P2 | 已关闭 | 新发现 | 静态确认 | 首次安装/缓存损坏时窗口未显示，扫描无进度/取消 | `source/MainComponent.cpp:104`；`source/Plugin/PluginOperationController.cpp:44-58,190-205`；`source/Plugin/PluginHost.cpp:53-63`；复审 EVID-014 | - | 删除 known-list 缓存后测量首次可见时间 | 维持回归 |
| `AUDIT-005:OBS-003` | 可观测性/展示 | 状态栏显示预设 UUID 而非名称 | P2 | 已关闭 | 新发现 | 静态确认 | 用户预设激活后状态栏出现 UUID，与列表名称不一致 | `source/MainComponentJiveAccessors.cpp:918-927`；`source/Layout/PresetFlowSupport.cpp:57-58,150`；复审 EVID-015 | - | 中文界面创建并激活用户预设，检查状态栏 | 通过 UUID 查缓存名称后显示 |
| `AUDIT-005:OBS-004` | 可观测性/国际化 | 用户预设/布局名称被传入 `TRANS` | P3 | 已关闭 | 新发现 | 静态确认 | 名称与内置词条同名时被误译（如 `Record`） | `source/MainComponentJiveAccessors.cpp:401,926,990`；复审 EVID-015 | - | zh-CN 下命名预设为 `Record` 并检查列表/状态栏 | 仅翻译固定标签，用户数据原样显示 |
| `AUDIT-005:ARCH-001` | 架构 | `MainComponent` 仍承担设备重建/持久化/pedal 路由，controller 反向依赖 owner | P3 | 已关闭 | 新发现 | 静态确认 | controller 通过 owner 私有接口持久化/刷新 UI，`MainComponent` 难以缩小 | `source/MainComponent.h:110-235`；`source/Plugin/PluginOperationController.cpp:22-25,294-300`；`source/MainComponent.cpp:1434-1470`；复审 EVID-016 | - | 引入窄接口后量化 owner API 面 | 逐步抽取 `PluginUiPort`/`SettingsPersistencePort` |
| `AUDIT-005:QUAL-001` | 代码质量/测试 | `ScopedDefaultLookAndFeelReset` 置空而非恢复原默认 | P3 | 已关闭 | 新发现 | 运行确认 | 若测试预先设置默认 LnF，作用域结束会篡改全局状态 | `source/tests/TestHelpers.h:139-148`；复审 EVID-017 | - | 先设置哨兵 LnF 再构造/销毁守卫 | 保存并恢复 `getDefaultLookAndFeel()` |
| `AUDIT-005:QUAL-002` | 代码质量/测试 | 超长测试文件与多 `UnitTest` 聚合、单例顺序依赖 | P3 | 已关闭 | 新发现 | 静态确认 | 定位失败困难，跨用例顺序/清理耦合 | `source/tests/StyleCatalogTest.cpp:67-1642`（10 个 `UnitTest`）；`PianoSynthVoiceTest.cpp:135-1756`；`AudioEngineTest.cpp` 1,309 行；复审 EVID-017 | - | 按域拆分后 `--name` 定点运行 | 按域拆分并自包含 setup/teardown |
| `AUDIT-005:TEST-001` | 测试 | `RecordingSessionController` 生产命令层无消费者测试 | P2 | 已关闭 | 新发现 | 运行确认 | count-in 取消/导出取消/Take 绑定保持的回归不可见 | 全文件仅用 `RecordingSessionController::RecordingSession` 与纯函数：`source/tests/RecordingSessionControllerTest.cpp:1-519`；生产调用 `source/MainComponent.cpp:394,409`；复审 EVID-017 | - | 构造 controller，驱动 record/stop/count-in 取消 | 增加无头控制器测试或抽出纯函数 |
| `AUDIT-005:TEST-002` | 测试 | 自赋值/自证用例不触达生产消费者 | P3 | 已关闭 | 新发现 | 运行确认 | `FilterComboVisibilityAdaptation` 手工改属性后自断言；`JiveModalDialog` 自造 SafePointer lambda；`ViewHost` set→get 同源 | `source/tests/StyleCatalogTest.cpp:1338-1363,1268-1276`；`source/tests/JiveModalDialogTest.cpp:220-243`；`source/tests/ViewHostTest.cpp:49,211-221`；复审 EVID-017 | - | 调用生产 `setInstrumentFilterVisible`/弹窗关闭入口/独立期望值 | 改为生产消费者断言 |
| `AUDIT-005:TEST-003` | 测试 | 资源缺失时静默 `return` 造成零断言通过 | P3 | 已关闭 | 新发现 | 静态确认 | 无源码树/缺资源环境下用例 PASS 但未执行断言 | `source/tests/StyleCatalogTest.cpp:579,687,775`；`source/tests/PathEditorReproTest.cpp:27`；复审 EVID-017 | - | 在仅二进制目录运行并检查断言计数 | 显式失败或可报告 skip |
| `AUDIT-005:TEST-004` | 测试 | 异步导出取消与插件 load/prepare/unload 无消费者测试 | P3 | 已关闭 | 新发现 | 运行确认 | `WavExportTask::startAsync`/取消、`PluginHost` 生命周期回归不可见 | `source/Export/WavExportTask.h:35-40`；`source/Plugin/PluginHost.h:69-75`；测试仅 `runSync`（`ExportFlowTest.cpp:948,978,994`）；复审 EVID-017 | - | 预取消后 `runSync`，或注入插件工厂 | 增加无对话框/工厂注入测试 |
| `AUDIT-005:ENG-001` | 工程化/测试 | `TestRunner --include-files` 隐含启用全部 JUCE 测试，未知参数静默忽略 | P3 | 已关闭 | 新发现 | 运行确认 | 帮助与行为不符；拼错参数会跑默认全集 | `source/tests/TestRunner.cpp:83-85,119,147`；复审 EVID-017 | - | 运行 `--include-files` 观察套件数 | 分离 `includeFiles`/`includeJuce`；未知参数报错 |
| `AUDIT-005:DOC-001` | 文档/国际化 | `zh_CN.loc` 缺 `No usable VST3 scan directories...` 键 | P3 | 已关闭 | 新发现 | 静态确认 | 中文界面路径为空/无效时显示英文摘要 | `source/Plugin/PluginOperationController.cpp:129-131`；`source/Locale/zh_CN.loc:211-240` 无对应键；EVID-008 只覆盖字面量 `TRANS`；复审 EVID-017 | - | zh-CN 清空路径并 Scan | 补齐词条 |
| `AUDIT-005:DOC-002` | 文档/契约 | `PluginHost.h` 线程契约注释未列设备启动回调例外 | P3 | 已关闭 | 新发现 | 静态确认 | 注释称所有 mutation 必须经守卫，实际设备启动回调直接 `prepareToPlay` | `source/Plugin/PluginHost.h:9-16`；`source/Audio/AudioEngine.cpp:129-130`；复审 EVID-014 | - | 对照 JUCE 设备启动线程与守卫语义 | 维持回归 |
| `AUDIT-005:DOC-003` | 文档 | 现行 UI 文档的 native 组件路径漂移 | P3 | 已关闭 | 新发现 | 静态确认 | 指向不存在的 `.cpp`/错误目录 | `docs/reference/features/declarative-ui-and-theming.md:204,208,209`；实际 `source/UI/native/KeyboardViewport.h`、`StatusBarMidiDot.h`、`source/UI/ColourSwatchButton.*`；EVID-010；复审 EVID-017 | - | 文档路径存在性扫描 | 修正为实际路径 |
| `AUDIT-005:ARCH-002` | 架构/持久化 | 启动默认预设覆盖 Settings 键盘显示字段 | P2 | 已关闭 | 新发现 | 静态确认 | 无用户预设时颜色/音名/余晖/逐键标签在重启后回退 Default 并写回 Settings | `source/Layout/PresetFlowSupport.cpp:130-137,226-231`；`source/MainComponent.cpp` 析构 `saveSettingsNow()`；复审 EVID-013 | - | 用非默认 Settings 启动且无预设复现覆盖 | 维持回归 |
| `AUDIT-005:ERR-005` | 错误处理/持久化 | 删除预设文件失败仍回退 Default 并提示成功 | P2 | 已关闭 | 新发现 | 静态确认 | 文件被占用/只读时当前布局/矩阵/声学被默认值覆盖且显示成功 | `source/Layout/PresetFlowSupport.cpp:458-473`；复审 EVID-013 | - | 锁定当前预设文件后删除 | 维持回归 |
| `AUDIT-005:ERR-006` | 错误处理/持久化 | 预设 UUID 冲突处理不完整，索引激活绕过歧义检查 | P2 | 已关闭 | 新发现 | 运行确认（扫描）；静态确认（导入/索引） | 导入同 UUID 后预设不可按 ID 激活/自动保存失效，F1-F12 仍可绕过 | `source/Layout/PerformancePreset.cpp:876-887`；`source/Layout/PresetFlowSupport.cpp:92-101,479-485`；复审 EVID-013 | - | 复制同 UUID 预设并走导入/快捷键 | 维持回归 |
| `AUDIT-005:SEC-001` | 安全 | 预设 JSON 数值字段未校验即转整数/位域 | P2 | 已关闭 | 新发现 | 运行确认 | `1e400`/超范围值在 `static_cast<int>` 为 UB，位域静默截断 | `source/Layout/PerformancePreset.cpp:69-71,123-130,154-165`；复审 EVID-013 | - | UBSan 下加载含 `1e400` 的预设 | 维持回归 |
| `AUDIT-005:ERR-008` | 错误处理/持久化 | 预设 ChannelMatrix 缺字段使用零默认，静默重路由/关 followKey | P2 | 已关闭 | 新发现 | 运行确认 | 可选字段缺失时 outputChannel=0、followKey=false、active=false | `source/Layout/PerformancePreset.cpp:154-194`；对照 `source/Settings/SettingsSerialization.cpp:31-44`；复审 EVID-013 | - | 加载仅含 transpose 的 v2 channel | 维持回归 |
| `AUDIT-005:ERR-009` | 错误处理/输入 | 关闭 Settings/插件 Editor 后未对账 held keys 与踏板 | P2 | 已关闭 | 新发现 | 静态确认（运行触发待证） | 内部焦点期间释放的键/踏板可能保持到下次事件，产生悬挂音/延音 | `source/Settings/SettingsWindowManager.cpp:281-286`；`source/MainComponent.cpp:1116-1123`；复审 EVID-015 | - | 注入 KeyStatePredicate 模拟关闭后释放 | 关闭路径调用键状态对账/releaseAllHeldKeys |
| `AUDIT-005:ERR-010` | 错误处理/生命周期 | JiveModalDialog 确认回调非幂等 | P2 | 已关闭 | 新发现 | 静态确认 | 双击 OK/Return 重复时 `onComplete(true)` 可触发多次，重复删除/覆盖写入 | `source/UI/jive/JiveModalDialog.cpp:62-68,116-140`；复审 EVID-015 | - | 离屏弹窗两次触发确认并计数 | handleConfirm 前置 completed 检查 |
| `AUDIT-005:ERR-011` | 错误处理/生命周期 | SettingsWindowManager 延迟关闭误删新开窗口 | P2 | 已关闭 | 新发现 | 静态确认 | closeAsync 排队后立即 show，新窗口被旧 lambda 隐藏/reset | `source/Settings/SettingsWindowManager.cpp:55-63,148-172`；复审 EVID-015 | - | closeAsync 后立即 show，drainMessages | 校验窗口身份/序号 |
| `AUDIT-005:ERR-012` | 错误处理/UI 生命周期 | buildJiveUi 失败保留旧控件裸指针 | P2 | 已关闭 | 新发现 | 静态确认 | loadLayout 失败后成员指针仍指向已销毁控件，后续刷新解引用 | `source/Settings/SettingsComponent.cpp:83-98,1029-1034`；复审 EVID-015 | - | 注入未注册组件类型使 loadLayout 失败 | 入口统一置空，失败分支不继续使用 |
| `AUDIT-005:ERR-013` | 错误处理/设置 | 调号下拉与名称映射缺 -7/-6/+7 | P2 | 已关闭 | 新发现 | 运行确认 | 合法持久化值显示为 C，用户无法选择，重选会改写 | `source/Settings/SettingsComponent.h:84`；`SettingsComponent.cpp:1232-1239`；`MainComponentJiveAccessors.cpp:64-76`；复审 EVID-013 | - | 设置 keySignature=-6 并打开设置/状态栏 | 维持回归 |
| `AUDIT-005:ERR-014` | 错误处理/实时音频 | Sync Pedal 块内新武装的 cut 被清除未消费 | P2 | 已关闭 | 新发现 | 静态确认 | 块内 setPedalDown(false) 的 cutPending 在块尾丢失，CC64 保持 127 | `source/Audio/SyncPedalProcessor.h:186-188`；`AudioEngine.h:151`；复审 EVID-012 | - | SyncPedalTest 块内 true→false | 维持回归 |
| `AUDIT-005:ERR-015` | 错误处理/实时音频 | 预设边界事件先于声学快照应用 | P2 | 已关闭 | 新发现 | 运行确认 | 边界 NoteOn 用旧音色；切 tone/layer 时被 allNotesOff 截断，实时/离线不一致 | `source/Audio/AudioEngine.cpp:277-282`；`source/Recording/WavFileExporter.cpp:151-165`；复审 EVID-012 | - | 边界样本 NoteOn + piano→sine 预设对照 | 维持回归 |
| `AUDIT-005:ERR-016` | 错误处理/实时音频 | 录制预设 unaCorda 基线覆盖现场 CC67 释放 | P2 | 已关闭 | 新发现 | 运行确认 | 回放源 127 与现场 0 取 max，弱音踏板无法松开直到边界/停止 | `source/Audio/AudioEngine.cpp:1013-1024,1063-1071`；复审 EVID-012 | - | 注入 baseline=true 后现场 CC67=0 | 维持回归 |
| `AUDIT-005:RES-001` | 资源/生命周期 | Text 的 ideal-height 原生函数捕获悬空 this | P3 | 已关闭 | 新发现 | 运行确认 | 共享 ValueTree 在 Text 销毁后仍保留指向已释放对象的函数 | `source/UI/jive/core/layout/jive_Text.cpp:43-56`；`source/UI/ViewHost.cpp:127-140`；复审 EVID-015 | - | 销毁 item 后从外部树读取该属性并调用 | 析构移除属性或改用无捕获函数 |
| `AUDIT-005:RES-002` | 资源/插件延迟 | 设备重准备按未 prepare 插件计算延迟容量 | P3 | 已关闭 | 新发现 | 静态确认 | prepare 后真实延迟 >16384 时持续 fault/静音直到再次重建 | `source/Audio/AudioEngine.cpp:99-112,172-176`；复审 EVID-016 | - | 注入高延迟插件桩 | prepare 后重新计算并校正 |
| `AUDIT-005:ERR-017` | 错误处理/UI | CustomKeyboard 析构不释放鼠标按住的音符 | P3 | 已关闭 | 新发现 | 运行确认 | 按住时重建/销毁键盘可能留下悬挂音 | `source/UI/CustomKeyboard.cpp:262-264,589-599`；复审 EVID-015 | - | mouseDown 后直接析构，检查 noteOff | 析构调用 releaseHeldMouseNote |
| `AUDIT-005:ERR-018` | 错误处理/持久化 | ChannelMatrix transpose 范围 48 与 Settings 36 不一致 | P3 | 已关闭 | 新发现 | 运行确认 | 保存 40 后重启读成 36，预设可携带未 clamp 值 | `source/Midi/ChannelMatrix.h:28-30`；`source/Settings/SettingsSerialization.cpp:37-38`；`source/Layout/PerformancePreset.cpp:158-159`；复审 EVID-016 | - | SettingsStore 存 40 后重载 | 统一范围并三处 clamp |
| `AUDIT-005:ERR-019` | 错误处理/持久化 | SettingsStore 未校验 sampleRate/bufferSize | P3 | 已关闭 | 新发现 | 运行确认 | 损坏设置可让 0/NaN/负 buffer 进入 AppState/诊断 | `source/Settings/SettingsStore.cpp:277-279`；复审 EVID-016 | - | 写入 NaN/-1 后 load | 读取时校验有限正数与合理范围 |
| `AUDIT-005:OBS-005` | 可观测性/UI | play-btn 标题不随语言切换刷新 | P3 | 已关闭 | 新发现 | 运行确认 | Play 的无障碍/标题停留在启动语言，与 Record/Stop/Back 不一致 | `source/UI/jive/LayoutModel.cpp:431,690-710`；`source/MainComponentJiveAccessors.cpp:543`；复审 EVID-015 | - | 切换 zh-CN 后读取 play-btn title | 加入 refreshTitles 表 |
| `AUDIT-005:PERF-003` | 性能/UI | TimelineBar 每 30Hz tick 无条件 repaint | P3 | 已关闭 | 新发现 | 静态确认 | 空闲时持续重绘并分配字符串/Path | `source/UI/native/TimelineBar.cpp:8-14`；`source/MainComponent.cpp:705-710`；复审 EVID-015 | - | 相同 setTimeline 两次，统计 repaint | 位置/长度/循环未变时跳过 |
| `AUDIT-005:QUAL-003` | 代码质量/UI 工厂 | ComponentFactory::set 使用 insert，覆盖注册静默失效 | P3 | 已关闭 | 新发现 | 运行确认 | configureFactory 无法覆盖内建类型；ViewHost 与 registry 重复注册已漂移 | `source/UI/jive/core/layout/jive_ComponentFactory.cpp:62-64`；`source/UI/ViewHost.cpp:49-113`；`source/UI/jive/JiveComponentRegistry.h:108-157`；复审 EVID-015 | - | set 两次同名工厂后解释 | 明确赋值语义并去重注册 |
| `AUDIT-005:QUAL-005` | 代码质量/预设 | 重命名成功后无条件改 currentPresetId | P3 | 已关闭 | 新发现 | 静态确认 | 选择项与当前会话不一致时，重命名会把旧会话状态自动保存到该预设 | `source/Layout/PresetFlowSupport.cpp:388-394`；复审 EVID-013 | - | 构造 applyPresetById 失败后重命名 | 维持回归 |
| `AUDIT-005:QUAL-006` | 代码质量/预设 | 预设 keyCode 未规范化，小写/重复键被接受但不触发 | P3 | 已关闭 | 新发现 | 运行确认 | 导入 `113`/重复 keyCode 显示但不发声 | `source/Layout/PerformancePreset.cpp:92-97`；`source/Core/KeyMapTypes.h:304-322`；复审 EVID-013 | - | 加载 keyCode=113 的预设后按键 | 维持回归 |
| `AUDIT-005:QUAL-007` | 代码质量/预设 | 活动 Group 切换不进入 Settings/预设自动保存 | P3 | 已关闭 | 新发现 | 静态确认 | 切组后重启/重载预设恢复旧组 | `source/MainComponent.cpp:84-87,518-521,631`；`source/Layout/PresetFlowSupport.cpp:261-264`；复审 EVID-013 | - | 纯内存切组后检查 appSettings/文件 | 维持回归 |
| `AUDIT-005:QUAL-008` | 代码质量/快照 | captureAcousticSnapshot 漏采 unaCorda | P3 | 已关闭 | 新发现 | 运行确认 | 新消费者会丢失弱音踏板状态；现有两个调用点手工补 | `source/Audio/AudioEngine.cpp:684-711`；`source/Recording/RecordingSessionController.cpp:558`；`source/Layout/PresetFlowSupport.cpp:108`；复审 EVID-012 | - | 快照 round-trip 置 unaCorda=true | 维持回归 |
| `AUDIT-005:QUAL-009` | 代码质量/声部 | 同音 retrigger 不更新 noteOnTime，偷声部可能偷刚重击声部 | P3 | 已关闭 | 新发现 | 运行确认 | 24 槽满时快速同音重复可能被当作最老声部截断 | `source/Audio/BuiltinSynthesiser.cpp:334-352`；JUCE `juce_Synthesiser.cpp:342`；复审 EVID-012 | - | 24 槽满 + retrigger 后新音高 | 维持回归 |

| `AUDIT-005:ERR-020` | 错误处理/播放 | 暂停态 Seek 恢复播放被旧游标覆盖 | P1 | 已关闭 | 新发现 | 运行确认 | 音频线程消费 seek 后 `pausedPlaybackCursor` 仍是暂停点，恢复播放跳回用户拖动位置 | `source/Recording/RecordingSessionController.cpp:118-130,449-456`；`source/Recording/RecordingEngine.cpp:653-673`；`source/Audio/AudioEngine.cpp:221`；复审 EVID-012 | - | 控制器级 pause→seek→play 复现；文档 REC-008 冲突 | 维持回归 |
| `AUDIT-005:RES-003` | 资源/文件 | `.devpiano` 的 presets/events 数组未限长先 `reserve` | P2 | 已关闭 | 新发现 | 运行确认 | 32 MiB JSON 可用海量空对象放大为 GB 级分配；`bad_alloc` 未捕获可终止应用 | `source/Recording/PerformanceFile.cpp:25,713-714,737`；`RecordedPreset` 含 128 标签/颜色数组；复审 EVID-016 | - | 构造 `<32 MiB` 的 `presets`/`events` 空对象数组并统计分配 | 先校验元素上限再 reserve；捕获 bad_alloc 并保持会话 |
| `AUDIT-005:RES-004` | 资源/导入 | 大 MIDI 导入/回放事件与缓冲放大 | P2 | 已关闭 | 新发现 | 运行确认 | take 全量复制 + 8 个 MIDI 缓冲 + 3 个按字节容量 reserve；密集 SMF 可 OOM/阻塞 | `source/Recording/MidiTrackMergeEngine.cpp:539-547`；`RecordingEngine.cpp:430,486`；`AudioEngine.cpp:156-166`；复审 EVID-016 | - | 约 100 万 NoteOff SMF 导入后记录容量/峰值内存 | 为事件数与预分配设独立上限，避免整 take 复制与字节当元素数 |
| `AUDIT-005:PERF-004` | 性能/实时 | Seek/首次循环回跳 O(N) 通道状态扫描与突发约 2k 控制器事件 | P2 | 已关闭 | 新发现 | 运行确认 | 长 take 拖动时间轴时音频线程扫描目标前全部事件并突发 CC/Program | `source/Recording/RecordingEngine.cpp:865,886,1127-1134`；复审 EVID-012 | - | 50 万事件 take 在 seek 后测量单块耗时 | 维持回归 |
| `AUDIT-005:ERR-021` | 错误处理/MIDI 导入 | `autoAssignIfSingleChannel` 重映射无音符轨的 CC/Program | P2 | 已关闭 | 新发现 | 运行确认 | 独立踏板/控制器轨被分配到独立通道，不再作用于音符轨 | `source/Recording/MidiTrackMergeEngine.cpp:168-171,180-186,519-521`；复审 EVID-013 | - | 2 条 Ch1 音符轨 + 1 条仅 CC64 的 Ch1 轨导入 | 维持回归 |
| `AUDIT-005:ARCH-003` | 架构/文件 | `openFromFile` 对同一文件两次完整读取/解析 | P3 | 已关闭 | 新发现 | 运行确认 | 双倍 IO/JSON 解析；两读之间文件替换可导致 take 与 metadata 跨版本错配 | `source/Recording/RecordingSessionController.h:79-90`；`source/Recording/PerformanceFile.cpp:889,924`；复审 EVID-016 | - | 统计 `FileInputStream` 打开次数 | 单次解析同时产出 take 与 metadata |
### 8.2 已知项复核（引用 AUDIT-004 原项，不重新编号）

下列 54 项为 AUDIT-004 第 8 章的既有身份。本轮未发现可重开的直接反证；状态按原报告保持。证据列统一引用 EVID-004（默认 111 套件全通过）、EVID-006（148 TU tidy 0）与原报告对应项。

| 原问题身份 / 来源锚 | 优先级 | 原记录状态 / 结论 | 本轮状态 | 验证程度 | 本轮影响与证据 / 复审引用 | 风险接受依据 / 重开条件 / 复审时间 | 下一步 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `AUDIT-004:ERR-001` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 原根因新反证时重开 | 维持回归 |
| `AUDIT-004:SEC-001` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:SEC-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:SEC-003` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:SEC-004` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:SEC-005` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:SEC-006` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:AUDIT-001 THR-004` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:AUDIT-002 THR-001` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:THR-001` | P1 | 已缓解 | 已缓解 | 静态/分层验收 | EVID-004/EVID-006；known-issues §1 分层验收保留 | 用户批准分层验收；自有路径重新引入锁/争用或 JUCE/插件路径变更 | 下一次本地化/插件路径变更前复审 |
| `AUDIT-004:PERF-001` | P1 | 已缓解 | 已缓解 | 静态/分层验收 | EVID-004/EVID-006；known-issues §1 分层验收保留 | 自有回调检测到堆分配/预分配溢出或插件通道架构变更 | 同上 |
| `AUDIT-004:known-issues §2/Phase 6-2 播放速度控制` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 原根因新反证时重开 | 维持回归 |
| `AUDIT-004:THR-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ERR-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-001` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-003` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-004` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-005` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ERR-003` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-018` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:TEST-001` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase 0 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:TEST-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase 0 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:AUDIT-002 THR-003` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase E 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:known-issues ERR-002` | P1 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase E 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-006` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-007` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ARCH-001` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-008` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-009` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-010` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-012` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-013` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-014` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-015` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ARCH-002` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase C 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ARCH-003` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase E 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-016` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase A 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ARCH-004` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase E 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-017` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:FIX-035` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ERR-004` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase B 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:RES-001` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:CMPL-001` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:CMPL-002` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:ENG-001` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-006；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:AUDIT-002 TEST-014` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase 0 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:known-issues §1/零三角 SLA` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase E 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:known-issues §1/A4` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:OBS-001` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-019` | P2 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase D 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:QUAL-011` | P3 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase F 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:TEST-003` | P3 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase G 证据保留 | 同上 | 维持回归 |
| `AUDIT-004:DOC-001` | P3 | 已关闭 | 已关闭 | 静态/运行既有证据 | EVID-004；原 Phase H 证据保留 | 同上 | 维持回归 |

### 8.3 待证候选（不进入正式风险计数）

| 候选锚 / 关联原项 | 推断及已知事实 | 当前证据 | 仍缺验证 / 反证条件 | 安全验证方法或受限理由 |
| --- | --- | --- | --- | --- |
| Sync Pedal 极端单块容量 | `syncPedalTempBuffer` 与 `midiBuffer` 预分配到 `midiBytes*2 + 96 KiB`；单块同采样密集 NoteOn 且踏板按下时，Sync Pedal 可能为每个 NoteOn 追加 2 条 CC64，理论超过预算并触发 `juce::MidiBuffer` 扩容 | `source/Audio/AudioEngine.cpp:150-166,241-243`；`source/Audio/SyncPedalProcessor.h` | 需构造同采样 ≥ 约 10k NoteOn 的 Take（或直接注入 `midiBuffer`）并开启 sync pedal，观察分配/计数 | 在隔离测试程序中用内存 Take，不触碰用户文件；当前未运行 |
| `PluginHost::prepareToPlay` 设备回调并发 | `PluginHost.h` 契约要求 mutation 经守卫，但设备启动回调路径直接调用；若设备启动/重启不在消息线程，则有数据竞争 | `source/Plugin/PluginHost.h:9-16`；`source/Audio/AudioEngine.cpp:129-130`；JUCE `audioDeviceAboutToStartInt` | 需确认设备启动线程并构造并发窗口 | 以 DOC-002 记录契约文字；运行并发需 TSan/真实设备，本轮未执行 |

### 8.4 ID 命名与领域前缀

- 本轮新 ID 按 12 个前缀连续编号，完整身份为 `AUDIT-005:<PREFIX>-NNN`；本报告内部可简写，跨报告必须带命名空间。
- 历史重开保留原身份（如 `AUDIT-004:THR-001`）；本轮无历史重开。
- 已知项有原编号时使用 `AUDIT-004:<原 ID>`；无原编号的 known-issues 锚保留文档路径/标题锚。
- 相同根因多路径不重复登记；不同根因不因同一症状合并。正式表与复核区同项只计一次，待证候选不计问题数。
- `EVID-NNN` 为本报告内稳定证据 ID，可被门禁、发现和复审共用，不参与问题编号。

| 前缀 | 领域 |
| --- | --- |
| `SEC` | 安全 |
| `RES` | 资源 |
| `PERF` | 性能 |
| `ARCH` | 架构 |
| `QUAL` | 代码质量 |
| `ERR` | 错误处理 |
| `THR` | 线程安全 |
| `OBS` | 可观测性 |
| `TEST` | 测试 |
| `DOC` | 文档 |
| `ENG` | 工程化 |
| `CMPL` | 决策合规 |
