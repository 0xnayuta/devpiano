# ADR-018: 双平台零警告与项目源码级严格告警

## 状态

**已接受（2026-12-01）。**

## 背景

Clang 与 MSVC 的告警集合长期不对称：

- `juce_recommended_warning_flags` 在 Clang 下展开为约 30 个 `-W` 开关（含 `-Wfloat-equal`、`-Wsign-conversion`、`-Wshadow-all`），在 MSVC 下只展开为 `/W4`。
- MSVC 的 `C4365`（有符号/无符号不匹配）、`C4242`/`C4245`（可能丢数据的转换）、`C4388`（比较的符号不匹配）即使在 `/W4` 下也默认关闭，需要 `/w4<number>` 显式提升。
- MSVC 没有 `-Wfloat-equal` 的对应项。

结果：Linux CI 报出 157 条告警，Windows CI 为 0 条。同一份代码在 Windows 上更"干净"并不代表质量更高，只说明检查更少。两个平台的告警数量差异掩盖了真实问题。

同时，`juce_recommended_warning_flags` 是 INTERFACE target，会作用于整个 CMake target，包含 JUCE 子模块内置的第三方 C 实现（libFLAC、plutovg、SheenBidi、lunasvg）。把 `/WX` 或 `-Werror` 施加到整个 target 会导致这些不可修改的代码直接编译失败。

## 决策

### 1. 严格告警按源文件粒度收敛到 `source/`

新增 `devpiano_apply_strict_warnings(target)`（`CMakeLists.txt` §3.2），遍历 target 的 `SOURCES`，只对绝对路径落在 `source/` 下的文件设置 `COMPILE_OPTIONS`：

| 平台 | 附加选项 |
|---|---|
| Clang | `-Werror` |
| MSVC | `/external:anglebrackets /external:W0 /w44365 /w44242 /w44245 /w44388 /WX` |

JUCE 子模块源码不获得这些标志，保持原有的 `-Wall -Wextra` / `/W4`。

### 2. MSVC 侧用 `external:W0` 排除第三方头

`/external:anglebrackets` 把 `<...>` 形式引入的头（`JuceHeader.h`、`juce_*` 模块头、标准库）视为外部头，`/external:W0` 关闭其告警。项目自有头一律以 `"..."` 形式引入，因此仍接受完整严格检查。

这解决了 `C4365` 在 `juce_UMPFactory.h` 等 JUCE 头中大量触发的问题，而不需要逐个 `/wd` 压制。

### 3. 与 Clang 告警集合的对齐映射

| Clang | MSVC |
|---|---|
| `-Werror` | `/WX` |
| `-Wsign-conversion` | `/w44365`（C4365） |
| `-Wconversion` | `/w44242`、`/w44245`（C4242/C4245） |
| `-Wsign-compare` | `/w44388`（C4388） |
| `-Wfloat-equal` | 无对应项；由 Clang 侧独占覆盖 |

`-Wfloat-equal` 在 MSVC 没有等价诊断，这是平台能力差异，不通过压制抹平。浮点相等比较的检查以 Linux/Clang 为准。

### 4. 告警数量本身不设为门禁

不解析构建日志统计警告条数。原因：`ccache` / `sccache` 命中时会重放对象文件而不再输出警告，日志扫描会在缓存命中时假通过。`-Werror` / `/WX` 写在编译命令本身，缓存键包含这些标志，命中即代表该对象曾经零警告通过编译，语义可靠。

### 5. 提供 `DEVPIANO_STRICT_WARNINGS` 逃生开关

`option(DEVPIANO_STRICT_WARNINGS "..." ON)`，默认开启。关闭时仍保留 MSVC 的额外告警号（只增加可见性），仅去掉 `-Werror` / `/WX`。用途：一次性收集全部告警，避免逐个编译失败后反复重编。

## 影响

- **新增代码**：任何警告都会使 CI 直接失败，不再以"另一个平台没报"作为放过理由。
- **既有代码**：本轮消除全部 157 条 Clang 告警（27 条来自 Phase 47-2，130 条为历史存量）。修复方式为语义等价改写，不引入抑制宏。
- **子模块**：JUCE 源码与头文件不承受严格标志；`submodules/` 仍然禁止修改。
- **维护成本**：JUCE 升级若在子模块源码中引入新的 `/W4` 告警，仍会使 Windows 构建失败。此时应使用 `/wd<number>` 精确放行，而不是关闭 `DEVPIANO_STRICT_WARNINGS`。

## 相关

- CI 门禁：[`.github/workflows/ci.yml`](../../.github/workflows/ci.yml)。
- 构建流水线背景：[`ADR-011-modern-build-pipeline-optimization-and-compiler-cache.md`](ADR-011-modern-build-pipeline-optimization-and-compiler-cache.md)。
- 静态分析纪律：[`ADR-007-clang-tidy-check-only-clang-format-fixes.md`](ADR-007-clang-tidy-check-only-clang-format-fixes.md)。
