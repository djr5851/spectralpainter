#pragma once
#include "Painting.h"
#include <cmath>
#include <cstdlib>
#include <string>

namespace spectral {

struct BrushSettings {
    bool chord = false;
    int count = 3;
    std::array<double, Brush::maxNotes> intervals{0, 4, 7, 12, 16, 19, 24, 28, 31, 36, 40, 43};

    Brush current() const {
        Brush brush;
        if (chord) {
            for (int i = 1; i < count; ++i) brush.addNote(intervals[i]);
        }
        return brush;
    }

    bool edit(int note, std::string text) {
        if (note < 1 || note >= count) return false;
        for (auto& c : text) if (c == ',') c = '.';
        char* end = nullptr;
        const double value = std::strtod(text.c_str(), &end);
        if (*end || !(value >= 0.001 && value <= Brush::maxSemitones)) return false;
        intervals[note] = std::round(value * 1000.) / 1000.;
        return true;
    }
};

} // namespace spectral
