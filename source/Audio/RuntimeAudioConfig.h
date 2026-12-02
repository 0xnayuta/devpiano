#pragma once

namespace devpiano::audio {

// Audio-device rebuild configuration shared by UI controllers.
struct RuntimeAudioConfig {
    double sampleRate = 48000.0;
    int blockSize = 128;
};

} // namespace devpiano::audio
