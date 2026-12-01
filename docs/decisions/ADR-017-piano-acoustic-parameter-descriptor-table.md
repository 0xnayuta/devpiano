# ADR-017: 钢琴声学参数 descriptor 单一元数据表

## 状态

**已接受（2026-11-30）。**

## 背景

钢琴声学参数（亮度、琴槌硬度、共鸣、琴盖、律制、基准音高、听音视角、混响、机械噪声、毡化、伸展调音、双弦共鸣等）在 Phase 40–46 逐步增加。每个参数都需要：

1. 持久化键（`SettingsStore` 的 `PropertiesFile` 键名）；
2. 预设键（`performancePresetToVar` 的 `acoustics` JSON 属性名）；
3. 编辑态属性名（`SettingsComponent::editingState` 的 `ValueTree` 属性）；
4. 主界面控件 id 与标签 id / 翻译键；
5. 设置窗口控件 id 与翻译键；
6. 取值域（默认值、最小/最大值、步长）与显示换算（百分比滑块）。

在 descriptor 表引入前，这六类信息分散在 9 个文件中，以字符串字面量和重复的 `juce::jlimit` 出现。风险是明确的：重命名一处而漏改另一处不会编译失败，只会让参数静默失效或读写错位。Phase 47-2 要求“为钢琴声学参数定义单一 descriptor”，并让下一次新增参数走通全链路。

## 决策

### 1. 单一元数据表

`source/Audio/PianoAcousticParameterDescriptors.h` 定义 `PianoAcousticId` 枚举与
`inline constexpr std::array<PianoAcousticDescriptor, N> pianoAcousticDescriptors`，每个参数一行，携带：

- `settingsKey`、`presetKey`、`editingProperty`；
- `mainUiControlId`、`mainLabelControlId`、`settingsUiControlId`、`mainLocaleKey`、`settingsLocaleKey`；
- `defaultValue`、`minValue`、`maxValue`、`uiScale`、`uiStep`；
- `kind`（float32 / float64 / boolean / enumeration / hammerVoicing）与 `styleIdentity`；
- `displayUnit`（percent / hertz / raw），只对滑杆有意义。

表中的键名就是磁盘与 UI 的现行契约，不设历史别名或迁移分支。

### 2. 编译期守卫

- 行序必须等于 `PianoAcousticId` 下标：查表是按下标索引，行序错乱会静默读到相邻参数的键。
- `settingsKey` / `presetKey` 必填；UI 键允许为空（无对应控件）。
- 每个非空字符串列内部唯一。

### 3. 显示域与模型域分离

存储与模型始终使用模型域值；`displayUnit` 决定显示单位与小数位，`uiScale` / `uiStep` 只在控件边界换算（`pianoAcousticDisplayValue`、`pianoAcousticModelValue`、`pianoAcousticDisplayStep`）。百分比控件的正向换算按 `float` 精度求值：`0.005f × 100.0f` 恰好是 `0.5f`，而 double 运算得到 `0.49999998882`，后者在半步处会显示成 `0%` 而模型仍非零。

### 4. 写入边界收敛，不做多重 clamp

`clampPianoAcousticValue` 是唯一的取值收敛点：越界值钳到边界，NaN 回落到 `defaultValue`（否则 `static_cast<int>` 的枚举转换是未定义行为）。存储层与预设解析允许在读取时再收敛一次（输入不可信），但模型写入不得重复 clamp。

### 5. 标量接口不覆盖结构化参数

`hammerVoicing` 是三锚点结构，不参与 `readPianoAcousticValue` / `writePianoAcousticValue`。`isScalarPianoAcousticParameterId` 是唯一的准入判定：读取返回 `0`，写入返回 `false` 且不改动视图，调用方可区分“不可寻址”与“已写入”。这里刻意不用 `assert`——MSVC Debug CRT 的断言会弹出模态对话框，在无人值守的测试运行中会把进程挂死；契约以返回值表达，避免静默丢失整音数据的同时保持自动化可观察。

### 6. 放置层级

表定义在 `devpiano::audio` 命名空间、`source/Audio/` 目录，因为它同时被 Audio（`RenderPipeline`）、Layout（预设）、Settings（存储/UI）与 Export 消费；放到 Settings 会让 Audio 反向依赖 UI/配置层。为保持 Audio 层不依赖 JUCE，表内只使用 `std::string_view` 与数值字面量，不引入 UI 头。

## 影响

- **新增参数**：向枚举尾部追加 id、在表尾追加一行；编译期守卫会强制补齐键名。存储、预设、UI 与导出路径通过既有遍历自动覆盖。
- **重命名键**：只改表即全局生效；`SettingsComponent::applyDisplayProperty` 与 `refreshTitles` 均从表查表，不再有第二份字面量。
- **不兼容**：改键名会使旧 `PropertiesFile` / 预设读取不到该值并回落到默认值，属 47-2 接受的单版本演进代价（`docs/reference/project-scope.md` §设计约束）。
- **未引入通用参数框架**：本表只覆盖钢琴声学参数，不试图抽象音量、ADSR、layers、region 等其他设置。

## 相关

- 当前路线与出口条件：[`docs/roadmap/current-iteration.md`](../../docs/roadmap/current-iteration.md) §Phase 47-2。
- 参数行为与手工回归：[`docs/reference/features/builtin-piano-synthesis.md`](../../docs/reference/features/builtin-piano-synthesis.md)。
