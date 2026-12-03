#pragma once

#include <cstddef>

namespace devpiano::recording {

// 文件、导入与播放共享的元素/字节预算。上限必须独立于未验证的输入
// 计数，避免 32 MiB 文件通过空对象或小事件放大为 GB 级分配。
inline constexpr std::size_t kMaxEmbeddedPresets = 1024;
inline constexpr std::size_t kMaxPerformanceEvents = 100000;
// 录音侧硬上限：常规事件受 kMaxPerformanceEvents 约束，但 note-off/踏板
// 释放等强制事件在预留容量 2 * kMaxPerformanceEvents + 48 内继续写入，
// 录音永不丢弃释放事件。回放与自有文件加载按该上限准入；MIDI 导入等
// 不可信输入仍使用 kMaxPerformanceEvents。
inline constexpr std::size_t kMaxRecordedTakeEvents = 2 * kMaxPerformanceEvents + 48;
inline constexpr std::size_t kMaxDecodedMidiBytes = std::size_t { 4 } * 1024 * 1024;
inline constexpr std::size_t kMaxPlaybackMidiCapacityBytes = std::size_t { 16 } * 1024 * 1024;

} // namespace devpiano::recording
