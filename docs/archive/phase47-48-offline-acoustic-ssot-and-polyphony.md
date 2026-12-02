# Phase 47-1/47-2 与 Phase 48 完成归档

> 类型：已完成阶段的规划、实现与验证历史，不是待办清单。
> 归档日期：2026-12-02；迁移来源：`docs/roadmap/current-iteration.md` 与 `docs/roadmap/roadmap.md` 在归档前的对应章节。
> 当前状态：Phase 47-1（2026-11-27）、Phase 47-2（2026-12-01）与 Phase 48（2026-11-28）已完成并归档；Phase 47-3 仍为可选候选，保留在 [当前迭代](../roadmap/current-iteration.md)。
> 现行契约：[内置音源](../reference/features/builtin-piano-synthesis.md)、[架构](../reference/architecture.md)、[ADR-017](../decisions/ADR-017-piano-acoustic-parameter-descriptor-table.md)。工具与测量证据属于开发期记录，不进入产品包，也不构成新的 CPU 或硬件认证。

## 1. 归档范围

- 迁入：Phase 47-1 离线测量/回归工具、Phase 47-2 钢琴声学参数 descriptor 单源、Phase 48 可配置钢琴复音的任务、实现与验证记录。
- 不迁入：Phase 47-3（参考指标）仍未启动，保留为当前迭代的可选候选；Phase 45–46 的声学与总线记录已在 [Phase 45–46 归档](phase45-46-piano-acoustics-and-retrigger.md)。
- 迁移只调整导航链接与状态表述；原任务目标、验证数值、失败边界和“不进入产品包”等约束保持原意，不改写为当前未验证承诺。

## 2. Phase 47：离线声学校准与参数单源

**目标**：把 Phase 40/44 的一次性测量沉淀为可复现的开发期工具，并收敛钢琴参数的跨层重复；不进入产品包，不引入远程配置。

### 2.1 Phase 47-1：离线测量/回归工具（已完成，2026-11-27）

复用 `WavExportOptions` 与现有导出路径，输入 MIDI/参数，输出 88 键 LUFS、True Peak、0–50 ms 谱、HF/centroid、相邻半音差与 frame time 的 JSON；工具放在开发期脚本/测试侧，不新增产品 UI 或运行时依赖。先用 Phase 40/44 已记录数值做回放校验。

完成记录：`devpiano_tests --acoustic-probe` 渲染 120 例 48 kHz/24-bit WAV（88 键 v70 + 16 代表键 v41/v98），`tools/acoustic_probe.py` 输出 LUFS/True Peak/起音/RMS/HF/centroid/相邻差与 12 复音 benchmark。Phase 44-3 Standard 回放校验 PASS：v70 LUFS 极差 0.650 dB、相邻最大 0.275 dB、v98 True Peak 0.236；Debug 12 复音 p50 4.41 ms、p99 约 5.7–5.9 ms、max 约 7.3 ms（单次运行，非 SLA）。证据在 `G:\source\projects\devpiano\build-win-msvc\acoustic-probe\phase40`；工具不进入产品包。

### 2.2 Phase 47-2：参数 descriptor 表（已完成，2026-12-01）

为钢琴声学参数定义单一 descriptor（id、默认、范围、序列化 key、locale key、UI 控件）；先让下一次新增参数走通全链路，旧字段逐步迁移，不一次性重写 `SettingsModel` / `Preset`。另加测试确保 descriptor 覆盖 `PianoStyleParameters` 字段。

完成记录：`Audio/PianoAcousticParameterDescriptors.h` 承载 16 个参数的 id、kind、默认值、值域、序列化 key、locale key 与 UI 元数据；`Settings/PianoAcousticParameterMapping.h` 负责 settings/preset 映射；设置面板声学控件、主窗口标签、预设与快照 clamp、WAV 导出与 probe 共用该表。决策与影响见 [ADR-017](../decisions/ADR-017-piano-acoustic-parameter-descriptor-table.md)；契约测试见 `PianoAcousticParameterDescriptorTest` 与 `SettingsLayoutModelTest`。

### 2.3 Phase 47 边界与未启动项

- **47-3 参考指标（可选，未启动）**：在离线工具中加入与参考录音的 MFCC-L2/谱质心差，作为音色回归，不作为实时 DSP 目标；进入须用户明确批准。
- **实施边界**：不做远程 SSOT、不做自动迁移链、不把工具打进发布包、不为假想未来预建通用参数框架。
- **验证与出口**：工具可复现 Phase 40/44 指标；descriptor 覆盖检查通过；新增参数从定义到 UI/预设/持久化走通；不新增通用参数框架。上述出口已在 47-1/47-2 完成时核对；47-3 不包含在本归档的完成结论内。

## 3. Phase 48：可配置钢琴复音（已完成，2026-11-28）

**目标**：把钢琴 voice 预算从固定 12 改为全局可配置，默认 16，支持 12/16/20/24；24 仅 opt-in。不改变单音 DSP、88 键校准或总线所有权。

**实现**：`Audio/PianoVoiceCount.h` 作为唯一事实源；`SettingsModel` / `SettingsStore` 持久化全局 `pianoVoiceCount`，缺失或非法值回退 16；设置页新增 `Polyphony` 控件。Piano 端点固定 24 槽位池，`AudioEngine` 在音频块边界把原子 `activeVoiceLimit` 发布到 `BuiltinSynthesiser`，热切换 12/16/20/24，不重建 voice、不重启设备。`findFreeVoice` / `findVoiceToSteal` 只扫描 `[0, activeVoiceLimit)`；`noteOff`、CC64/66/67、`allNotesOff` 与渲染遍历全部 24 槽位，降限后在高温区发声的音符自然排空。实时、`WavExportOptions`、`WavFileExporter`、`PluginOfflineRenderer` 与 probe 共用同一 24 槽位池与 active limit。

**验证**：当前 main Release、48 kHz/512、低音区 21–32/36/40/44 + Room 0.20、5 s × 3 repeats × 3 进程：12/16/20/24 的 p50 约 0.86/1.11/1.35/1.57 ms，p99 约 1.75/2.10/2.53/2.94 ms；安静环境下早期测得 p99 约 0.97/1.27/1.47/1.79 ms。max 多为 2.5–4.3 ms；并发工具负载下曾出现 13.9 ms 单次离群，故 20/24 仅 opt-in。周期 10.67 ms。密集 24 音低音和弦（21–44，v70，2 s）实测 12/16/20/24：LUFS `-21.71/-19.84/-18.46/-17.87`，True Peak `0.677/0.869/0.981/0.981`，limiter 活跃样本约 `0/17/155/209`；中音 48–71 的 True Peak 为 `0.493/0.690/0.707/0.906`，24 复音约 14 个 limiter 样本。20/24 在低音密集和弦下更易触发 limiter，故 24 保持 opt-in，设置项增加“低端 CPU/96 kHz 建议 12/16”提示。回归覆盖 24→12 自然排空/NoteOff 身份、12→24 新槽位参数一致、12/16/20/24 偷声部上限、采样率重准备与离线 24 槽位同构；Windows Debug/Release CTest、全量 tidy、格式检查与设置界面实际表面验证通过。用户确认默认 16、保留 12/20/24。

## 4. 验证边界

- 47-1 的 probe 数值是开发期单次/有限样本记录，不是 CPU SLA；47-2 的 descriptor 契约由单元测试覆盖，不把字段往返当作声学听感认证。
- Phase 48 的 Release 数值来自当时基线；20/24 的 opt-in 结论不因本归档扩大为所有硬件/采样率认证。
- 不把本归档视为 Release、物理声卡、商业 VST3、IME/DPI 或全平台验收通过；这些边界仍按 [acceptance](../reference/acceptance.md) 与 [known-issues](../issues/known-issues.md) 单独跟踪。
