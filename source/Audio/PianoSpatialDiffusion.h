#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace devpiano::audio {

// 音板辐射的简化 side 扩散器（ADR-019 方案 A）。
//
// 不改变单声道和 mid 电平，只把 mid 的短延迟去相关拷贝注入 side：
//   mid'  = mid
//   side' = side + spreadGain * diffused(mid)
//
// 这是音板模态空间分布的工程代理，不是逐模态辐射测量。延迟抽头在 48 kHz
// 参考下约为 7.3 / 13.1 / 19.7 ms，系数取正负交替以打散梳状染色。所有状态
// 固定大小，无分配、无锁、无库三角函数调用。
struct PianoSpatialDiffusion {
    static constexpr int kBufferSize = 4096;
    static constexpr int kBufferMask = kBufferSize - 1;
    static constexpr float kDefaultSpreadGain = 0.45f;

    std::array<float, kBufferSize> midHistory {};
    int writeIndex = 0;
    int tap1 = 1;
    int tap2 = 1;
    int tap3 = 1;
    float spreadGain = kDefaultSpreadGain;

    void prepare(double sampleRate) noexcept {
        const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        const auto toSamples = [rate](double seconds) {
            return std::clamp(static_cast<int>(std::lround(seconds * rate)), 1, kBufferSize - 1);
        };
        tap1 = toSamples(0.0073);
        tap2 = toSamples(0.0131);
        tap3 = toSamples(0.0197);
        reset();
    }

    void reset() noexcept {
        midHistory.fill(0.0f);
        writeIndex = 0;
    }

    void setSpreadGain(float gain) noexcept {
        spreadGain = std::clamp(gain, 0.0f, 1.0f);
    }

    [[nodiscard]] float getSpreadGain() const noexcept {
        return spreadGain;
    }

    void processStereo(float& left, float& right) noexcept {
        const auto mid = 0.5f * (left + right);
        const auto side = 0.5f * (left - right);

        midHistory[static_cast<std::size_t>(writeIndex)] = mid;
        const auto tap1Value = midHistory[static_cast<std::size_t>((writeIndex - tap1) & kBufferMask)];
        const auto tap2Value = midHistory[static_cast<std::size_t>((writeIndex - tap2) & kBufferMask)];
        const auto tap3Value = midHistory[static_cast<std::size_t>((writeIndex - tap3) & kBufferMask)];
        writeIndex = (writeIndex + 1) & kBufferMask;

        const auto diffused = 0.60f * tap1Value - 0.40f * tap2Value + 0.25f * tap3Value;
        const auto spreadSide = side + spreadGain * diffused;
        left = mid + spreadSide;
        right = mid - spreadSide;
    }
};

} // namespace devpiano::audio
