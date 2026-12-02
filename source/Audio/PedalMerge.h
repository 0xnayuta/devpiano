#pragma once

#include <algorithm>
#include <cstdint>

namespace devpiano::audio {

// CC64/CC66 keep the historical "either source can hold" max merge. CC67 is a
// timbre modifier: once live input has supplied a soft-pedal value, that value
// wins so a live release can lift a recorded preset baseline. Before any live
// CC67, the recorded value is used.
[[nodiscard]] constexpr std::uint8_t mergeSoftPedalValue(std::uint8_t liveValue, std::uint8_t playbackValue,
                                                         bool liveValueSeen) noexcept {
    return liveValueSeen ? liveValue : std::max(liveValue, playbackValue);
}

} // namespace devpiano::audio
