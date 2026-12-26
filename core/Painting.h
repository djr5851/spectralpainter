#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <vector>

namespace spectral {

constexpr int columns = 1024;
constexpr int bandsPerOctave = 48;
constexpr int bands = 7 * bandsPerOctave + 1;
constexpr double seconds = 4.0;
double frequency(double band) noexcept;

// Coordinates are in grid cells, with (0,0) at the low-frequency, early corner.
struct Point { double x, y; };

// One editor thread writes the image. The audio thread may read individual
// intensities concurrently without waiting for an entire stroke to finish.
class Painting {
public:
    Painting() noexcept;
    uint8_t at(int x, int band) const noexcept {
        return cells_[x * bands + band].load(std::memory_order_relaxed);
    }

    static constexpr double radiusX = 7.0;
    static constexpr double radiusY = 4.5;
    void beginStroke(Point p, bool erase = false);
    void lineTo(Point p) noexcept;
    void clear();
    bool canUndo() const noexcept { return !history_.empty(); }
    void undo();

private:
    void remember();
    void dab(Point p) noexcept;

    static_assert(std::atomic<uint8_t>::is_always_lock_free);
    std::array<std::atomic<uint8_t>, columns * bands> cells_;
    std::deque<std::vector<uint8_t>> history_;
    Point last_{};
    bool erase_ = false;
};

} // namespace spectral
