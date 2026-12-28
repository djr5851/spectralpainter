#pragma once
#include "Painting.h"
#include <algorithm>
#include <cmath>

namespace spectral {

// Premultiplied RGBA. Low-level ink blends into the grid beneath it.
struct Pixel { uint8_t r, g, b, a; };
inline Pixel colorForInk(int ink) {
    constexpr Pixel stops[] = {{0,0,0,0}, {81,37,155,188}, {176,54,184,245},
                               {247,76,119,255}, {255,134,77,255}, {255,207,114,255}, {255,252,204,255}};
    double s = std::sqrt(ink / 255.0) * 6;
    int i = std::min(5, int(s));
    auto mix = [t = s - i](int a, int b) { return uint8_t(a + t * (b - a)); };
    Pixel a = stops[i], b = stops[i+1];
    return {mix(a.r,b.r), mix(a.g,b.g), mix(a.b,b.b), mix(a.a,b.a)};
}

static_assert(sizeof(Pixel) == 4);

// Half-open bounds in the painting's low-to-high band coordinates.
struct InkBounds {
    int x0, x1, y0, y1;
    static InkBounds stroke(Point a, Point b, const Brush& brush) noexcept {
        return {std::max(0, int(std::min(a.x,b.x) - Painting::radiusX)),
                std::min(columns, int(std::max(a.x,b.x) + Painting::radiusX + 1)),
                std::max(0, int(std::min(a.y,b.y) - Painting::radiusY)),
                std::min(bands, int(std::max(a.y,b.y) + brush.height() + Painting::radiusY + 1))};
    }

    void paint(const Painting& image, Pixel* pixels) const noexcept {
        static const auto palette = [] {
            std::array<Pixel, 256> table;
            for (int i = 0; i < 256; ++i) table[i] = colorForInk(i);
            return table;
        }();
        for (int x = x0; x < x1; ++x)
            for (int y = y0; y < y1; ++y)
                pixels[(bands-1-y)*columns+x] = palette[image.at(x,y)];
    }
};

} // namespace spectral
