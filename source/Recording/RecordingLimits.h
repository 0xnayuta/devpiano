#pragma once

#include <cstddef>

namespace devpiano::recording {

// 文件、导入与播放共享的元素/字节预算。上限必须独立于未验证的输入
// 计数，避免 32 MiB 文件通过空对象或小事件放大为 GB 级分配。
inline constexpr std::size_t kMaxEmbeddedPresets = 1024;
inline constexpr std::size_t kMaxPerformanceEvents = 100000;
inline constexpr std::size_t kMaxDecodedMidiBytes = std::size_t { 4 } * 1024 * 1024;
inline constexpr std::size_t kMaxPlaybackMidiCapacityBytes = std::size_t { 16 } * 1024 * 1024;

} // namespace devpiano::recording
