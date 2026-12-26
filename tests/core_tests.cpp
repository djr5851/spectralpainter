#include "Synth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace spectral;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::exit(1); } } while (0)

bool silent(const std::vector<float>& data) {
    return std::all_of(data.begin(), data.end(), [](float v) { return v == 0; });
}

void paintingTests() {
    auto image = std::make_unique<Painting>();
    CHECK(!image->canUndo());
    image->beginStroke({0, 0});
    image->lineTo({columns - 1, bands - 1});
    for (int x = 0; x < columns; ++x)
        CHECK(image->at(x, int(std::round(x * (bands - 1.0) / (columns - 1)))) > 230);
    CHECK(image->at(columns - 1, bands - 1) == 255);
    image->beginStroke({0, 0}, true);
    CHECK(!image->at(0, 0));
    image->undo();
    CHECK(image->at(0, 0) == 255);
    image->clear();
    CHECK(!image->at(0, 0));
    image->undo();
    CHECK(image->at(0, 0) == 255);
    image->undo();
    CHECK(!image->canUndo());
    CHECK(!image->at(0, 0));
}

void playbackTests(int rate) {
    auto image = std::make_unique<Painting>();
    Synth synth(*image, rate);
    std::vector<float> audio(rate * seconds, 1);
    synth.render(audio.data(), audio.size(), true);
    CHECK(silent(audio));
    CHECK(synth.position() == 0);

    // Draw at the midpoint during playback, then check where sound occurs.
    image->beginStroke({512, 144});
    synth.render(audio.data(), audio.size(), true);
    for (int i = 0; i < int(audio.size()); ++i)
        if (std::abs(i - 2 * rate) > rate / 25) CHECK(audio[i] == 0);
    CHECK(!silent(audio));
    image->beginStroke({0, 144});
    image->lineTo({columns - 1, 144});
    CHECK(frequency(144) == 440);
    Synth whole(*image, rate), split(*image, rate);
    audio.resize(audio.size() + 173);
    whole.render(audio.data(), audio.size(), true);
    std::vector<float> other(audio.size());
    for (size_t i = 0; i < other.size(); i += 127)
        split.render(other.data() + i, std::min<size_t>(127, other.size() - i), true);
    CHECK(std::abs(split.position() - 173.0 / (rate * seconds)) < 1e-6);
    double real = 0, imag = 0;
    for (size_t i = 0; i < audio.size(); ++i) {
        CHECK(std::abs(audio[i] - other[i]) < 1e-6);
        const double phase = 6.283185307179586 * 440 * i / rate;
        real += audio[i] * std::cos(phase);
        imag += audio[i] * std::sin(phase);
    }
    CHECK(std::hypot(real, imag) / audio.size() > 0.04);
    split.render(other.data(), other.size(), false);
    CHECK(split.position() == 0);
    CHECK(std::all_of(other.begin() + rate / 200, other.end(), [](float f) { return f == 0; }));
    std::fill(other.begin(), other.end(), 1);
    split.render(other.data(), other.size(), false);
    CHECK(silent(other));
}

void denseTest() {
    auto image = std::make_unique<Painting>();
    for (int x = 0; x < 40; ++x) {
        image->beginStroke({double(x), 0});
        image->lineTo({double(x), bands - 1});
    }
    Synth synth(*image, 48000);
    std::vector<float> out(6000);
    synth.render(out.data(), out.size(), true);
    CHECK(!silent(out));
    for (auto sample : out) CHECK(std::abs(sample) <= 1);
}

int main() {
    paintingTests();
    for (int rate : {44100, 48000, 96000}) playbackTests(rate);
    denseTest();
}
