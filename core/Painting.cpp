#include "Painting.h"
#include <algorithm>
#include <cmath>

namespace spectral {

double frequency(double band) noexcept {
    return 55.0 * std::exp2(band / bandsPerOctave);
}

bool Brush::addNote(double semitones) noexcept {
    if (count_ == maxNotes || !(semitones > 0 && semitones <= maxSemitones)) return false;
    // On the log axis, multiplying the cursor frequency by 2^(s/12)
    // is exactly a translation by s/12 octaves. Keep sub-band precision.
    offsets_[count_++] = semitones * bandsPerOctave / 12.0;
    return true;
}

double Brush::height() const noexcept {
    return *std::max_element(offsets_.begin(), offsets_.begin() + count_);
}

Painting::Painting() noexcept {
    for (auto& cell : cells_) cell.store(0, std::memory_order_relaxed);
}

void Painting::remember() {
    if (history_.size() == 24) history_.pop_front();
    auto& snapshot = history_.emplace_back(cells_.size());
    for (size_t i = 0; i < cells_.size(); ++i)
        snapshot[i] = cells_[i].load(std::memory_order_relaxed);
}

void Painting::undo() {
    if (!canUndo()) return;
    const auto& snapshot = history_.back();
    for (size_t i = 0; i < cells_.size(); ++i)
        cells_[i].store(snapshot[i], std::memory_order_relaxed);
    history_.pop_back();
}

void Painting::clear() {
    remember();
    for (auto& cell : cells_) cell.store(0, std::memory_order_relaxed);
}

bool Painting::restore(const std::vector<uint8_t>& cells) noexcept {
    if (cells.size() != cells_.size()) return false;
    history_.clear();
    for (size_t i = 0; i < cells_.size(); ++i)
        cells_[i].store(cells[i], std::memory_order_relaxed);
    return true;
}

void Painting::beginStroke(Point p, bool erase, const Brush& brush) {
    remember();
    brush_ = brush;
    last_ = p;
    erase_ = erase;
    dab(p);
}

void Painting::lineTo(Point p) noexcept {
    const double dx = p.x - last_.x, dy = p.y - last_.y;
    const int steps = static_cast<int>(std::ceil(std::hypot(dx, dy) * 2));
    for (int i = 1; i <= steps; ++i)
        dab({last_.x + dx * i / steps, last_.y + dy * i / steps});
    last_ = p;
}

void Painting::dab(Point p) noexcept {
    for (int i = 0; i < brush_.count(); ++i) {
        const double y = p.y + brush_.offset(i);
        if (y <= bands - 1) paintNote({p.x, y});
    }
}

void Painting::paintNote(Point p) noexcept {
    const int left = std::max(0, int(std::ceil(p.x - radiusX)));
    const int right = std::min(columns - 1, int(p.x + radiusX));
    const int low = std::max(0, int(std::ceil(p.y - radiusY)));
    const int high = std::min(bands - 1, int(p.y + radiusY));
    for (int x = left; x <= right; ++x) {
        const double dx = (x - p.x) / radiusX;
        for (int y = low; y <= high; ++y) {
            const double dy = (y - p.y) / radiusY;
            const double weight = 1 - dx * dx - dy * dy;
            if (weight <= 0) continue;
            const auto ink = static_cast<uint8_t>(255 * weight * weight + 0.5);
            const auto value = erase_ ? uint8_t{0} : std::max(ink, at(x, y));
            cells_[x * bands + y].store(value, std::memory_order_relaxed);
        }
    }
}

} // namespace spectral
