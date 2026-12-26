#include "Synth.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace spectral {

Synth::Synth(const Painting& painting, double sampleRate) : painting_(painting) {
    if (!(sampleRate >= 8000 && sampleRate <= 768000))
        throw std::invalid_argument("Unsupported sample rate");
    loopFrames_ = static_cast<uint32_t>(std::round(sampleRate * seconds));
    for (int i = 0; i <= tableSize; ++i)
        sine_[i] = float(std::sin(6.283185307179586 * i / tableSize));
    // Spread initial phases so a vertical stroke doesn't align every peak.
    uint32_t seed = 17;
    for (int i = 0; i < bands; ++i) {
        seed = seed * 1664525u + 1013904223u;
        voices_[i].phase = seed;
        const double hz = frequency(i);
        if (hz < sampleRate * 0.49)
            voices_[i].increment = uint32_t(std::round(hz * 4294967296.0 / sampleRate));
    }
}

void Synth::startRamp() noexcept {
    // Round absolute column boundaries, so fractional column lengths never
    // accumulate drift. A ramp can span any number of host buffers.
    remaining_ = running_
        ? uint32_t(uint64_t(column_ + 1) * loopFrames_ / columns) - cursor_
        : loopFrames_ / columns;
    const float inverse = 1.0f / remaining_;
    for (int i = 0; i < bands; ++i) {
        auto& v = voices_[i];
        const float ink = running_ && v.increment ? painting_.at(column_, i) / 255.0f : 0;
        v.target = 0.105f * ink * ink;
        v.step = (v.target - v.amplitude) * inverse;
    }
}

void Synth::render(float* out, uint32_t frames, bool playing) noexcept {
    if (frames == 0) return;
    std::fill_n(out, frames, 0.0f);
    if (playing != running_) {
        running_ = playing;
        cursor_ = column_ = 0;
        startRamp();
    }
    while (frames && (running_ || remaining_)) {
        if (!remaining_) startRamp();
        const uint32_t n = std::min(frames, remaining_);
        for (auto& v : voices_) {
            if (v.amplitude == 0 && v.target == 0) {
                v.phase += v.increment * n;
                continue;
            }
            constexpr int shift = 32 - tableBits;
            constexpr uint32_t scale = 1u << shift;
            for (uint32_t j = 0; j < n; ++j) {
                const auto index = v.phase >> shift;
                const float f = float(v.phase & (scale - 1)) / scale;
                const float wave = sine_[index] + f * (sine_[index + 1] - sine_[index]);
                out[j] += v.amplitude * wave;
                v.phase += v.increment;
                v.amplitude += v.step;
            }
            if (n == remaining_) v.amplitude = v.target;
        }
        // Smooth saturation bounds even a completely filled canvas.
        for (uint32_t j = 0; j < n; ++j)
            out[j] /= std::sqrt(1.0f + out[j] * out[j]);
        remaining_ -= n;
        frames -= n;
        out += n;
        if (running_) {
            cursor_ += n;
            if (!remaining_ && ++column_ == columns) {
                cursor_ = 0;
                column_ = 0;
            }
        }
    }
    position_.store(float(cursor_) / loopFrames_, std::memory_order_relaxed);
}

} // namespace spectral
