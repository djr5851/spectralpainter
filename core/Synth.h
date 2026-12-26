#pragma once
#include "Painting.h"

namespace spectral {

class Synth {
public:
    // Call off the audio thread before rendering. Painting must outlive Synth.
    Synth(const Painting& painting, double sampleRate);

    // Called from the audio thread. Overwrites one mono float buffer. Passing
    // false releases active oscillators and rewinds to the beginning.
    void render(float* out, uint32_t frames, bool playing) noexcept;
    float position() const noexcept { return position_.load(std::memory_order_relaxed); }

private:
    struct Voice {
        uint32_t phase = 0, increment = 0;
        float amplitude = 0, step = 0, target = 0;
    };
    static constexpr int tableBits = 12;
    static constexpr int tableSize = 1 << tableBits;
    const Painting& painting_;
    std::array<float, tableSize + 1> sine_;
    std::array<Voice, bands> voices_;
    uint32_t loopFrames_, cursor_ = 0, remaining_ = 0;
    int column_ = 0;
    bool running_ = false;
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> position_{0};
    void startRamp() noexcept;
};

} // namespace spectral
