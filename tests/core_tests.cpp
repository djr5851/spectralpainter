#include "Synth.h"
#include "../editor/BrushSettings.h"
#include "../editor/Ink.h"
#include "../editor/ProjectState.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <vector>

using namespace spectral;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::exit(1); } } while (0)

bool silent(const std::vector<float>& data) {
    return std::all_of(data.begin(), data.end(), [](float v) { return v == 0; });
}

void editorTests() {
    BrushSettings settings;
    CHECK(settings.current().count() == 1);
    settings.chord = true;
    CHECK(settings.current().count() == 3);
    CHECK(settings.current().offset(1) == 16 && settings.current().offset(2) == 28);
    CHECK(settings.edit(1, "3,125") && settings.current().offset(1) == 12.5);
    CHECK(!settings.edit(0, "5") && !settings.edit(3, "5"));
    for (auto invalid : {"", "0", "-2", "85", "4abc", "inf", "nan"})
        CHECK(!settings.edit(1, invalid));
    CHECK(settings.current().offset(1) == 12.5);
    settings.count = 12;
    CHECK(settings.edit(11, "47.375"));
    auto brush = settings.current();
    CHECK(brush.height() == 189.5);

    auto painting = std::make_unique<Painting>();
    std::vector<Pixel> incremental(columns * bands), full(columns * bands);
    auto compare = [&](Point a, Point b) {
        InkBounds::stroke(a, b, brush).paint(*painting, incremental.data());
        InkBounds{0, columns, 0, bands}.paint(*painting, full.data());
        CHECK(std::memcmp(incremental.data(), full.data(), full.size() * sizeof(Pixel)) == 0);
    };
    Point a{0, 0}, b{152.1, 135.75}, c{columns-1, bands-1};
    painting->beginStroke(a, false, brush);
    compare(a,a);
    CHECK(incremental[(bands-1)*columns].a == 255 && incremental[0].a == 0);
    painting->lineTo(b);
    compare(a,b);
    painting->lineTo(c);
    compare(b,c);
    CHECK(incremental[columns-1].a == 255);
    painting->beginStroke(b, true, brush);
    compare(b,b);
}

void projectTests() {
    auto image = std::make_unique<Painting>();
    auto restored = std::make_unique<Painting>();
    BrushSettings settings, result;
    auto blank = saveProject(*image, settings);
    CHECK(blank.size() < 4096);
    settings.chord = true;
    settings.count = 12;
    CHECK(settings.edit(1, "3.125") && settings.edit(11, "70.999"));
    image->beginStroke({0,0}, false, settings.current());
    image->lineTo({columns-1,bands-1});
    settings.count = 4; // Slots hidden by the smaller chord must survive recall.
    auto bytes = saveProject(*image, settings);
    const auto size = bytes.size();
    bytes.insert(bytes.end(), {1,0,0,0});
    restored->beginStroke({33,27});
    CHECK(restoreProject(bytes.data(), bytes.size(), *restored, result) == size);
    CHECK(!restored->canUndo());
    CHECK(result.chord && result.count == 4 && result.intervals == settings.intervals);
    for (int x = 0; x < columns; ++x)
        for (int y = 0; y < bands; ++y)
            CHECK(image->at(x,y) == restored->at(x,y));

    // Reject malformed chunks without modifying the open project or undo stack.
    restored->beginStroke({0,0}, true);
    const auto intact = saveProject(*restored, result);
    for (size_t cut : {size_t(0), size_t(1), size_t(44), size/2, size-1})
        CHECK(!restoreProject(bytes.data(), cut, *restored, result));
    for (int field : {0, 4, 5, 9, 10, 13}) {
        auto corrupt = bytes;
        corrupt[field] = 255;
        CHECK(!restoreProject(corrupt.data(), corrupt.size(), *restored, result));
    }
    CHECK(saveProject(*restored, result) == intact && restored->canUndo());
    CHECK(restoreProject(blank.data(), blank.size(), *restored, result) == blank.size());
    CHECK(!result.chord && !restored->canUndo() && saveProject(*restored, result) == blank);

    std::vector<uint8_t> dense(columns * bands, 255);
    CHECK(image->restore(dense));
    bytes = saveProject(*image, settings);
    CHECK(restoreProject(bytes.data(), bytes.size(), *restored, result) == bytes.size());
    CHECK(saveProject(*restored, result) == bytes);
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

void chordTests() {
    Brush chord;
    CHECK(chord.count() == 1 && chord.offset(0) == 0);
    CHECK(!chord.addNote(-1) && !chord.addNote(0) && !chord.addNote(85));
    CHECK(!chord.addNote(std::numeric_limits<double>::quiet_NaN()));
    CHECK(chord.addNote(7) && chord.addNote(3.125));
    CHECK(chord.height() == 28);
    for (double root : {0.25, 88.375, 235.9}) {
        CHECK(std::abs(frequency(root + chord.offset(2)) / frequency(root)
                       - std::exp2(3.125 / 12.0)) < 1e-12);
    }

    // A freehand chord must exactly match independently translated plain
    // strokes, even at fractional x, y and interval values.
    auto image = std::make_unique<Painting>();
    auto expected = std::make_unique<Painting>();
    auto stroke = [](Painting& p, const Brush& brush, double dy, bool erase) {
        p.beginStroke({10.75, 62.125 + dy}, erase, brush);
        p.lineTo({62.25, 98.75 + dy});
        p.lineTo({178.5, 36.375 + dy});
    };
    stroke(*image, chord, 0, false);
    for (double dy : {0., 28., 12.5}) stroke(*expected, {}, dy, false);
    for (int x = 0; x < 200; ++x)
        for (int y = 0; y < bands; ++y)
            CHECK(image->at(x, y) == expected->at(x, y));
    stroke(*image, chord, 0, true);
    for (int y = 0; y < bands; ++y) CHECK(!image->at(62, y));
    image->undo();
    CHECK(image->at(62, 127) > 220);
    image->undo();
    CHECK(!image->canUndo() && !image->at(62, 127));

    Brush full;
    for (int i = 1; i < Brush::maxNotes; ++i) CHECK(full.addNote(i * 3));
    CHECK(!full.addNote(36));
    image->beginStroke({200, 12}, false, full);
    for (int i = 0; i < 12; ++i) CHECK(image->at(200, 12 + 12*i) == 255);
    image->beginStroke({400, 325}, false, full);
    CHECK(image->at(400, 325) == 255);
    CHECK(!image->at(400, 336)); // skip off-canvas centers, never clamp
    image->lineTo({500, 324});
    CHECK(image->at(500, 336) == 255);
}

double magnitude(const std::vector<float>& audio, double hz, int rate) {
    double real = 0, imag = 0;
    for (size_t i = 0; i < audio.size(); ++i) {
        const double phase = 6.283185307179586 * hz * i / rate;
        real += audio[i] * std::cos(phase);
        imag += audio[i] * std::sin(phase);
    }
    return std::hypot(real, imag) / audio.size();
}

void chordAudioTest() {
    auto image = std::make_unique<Painting>();
    Brush chord;
    CHECK(chord.addNote(4) && chord.addNote(7));
    image->beginStroke({0,144}, false, chord);
    image->lineTo({columns - 1,144});
    Synth synth(*image, 48000);
    std::vector<float> audio(48000 * seconds);
    synth.render(audio.data(), audio.size(), true);
    for (int interval : {0, 4, 7}) {
        const double hz = 440.0 * std::exp2(interval / 12.0);
        CHECK(magnitude(audio, hz, 48000) > 0.04);
    }
    CHECK(magnitude(audio, 220, 48000) < 0.005);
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
    for (size_t i = 0; i < audio.size(); ++i)
        CHECK(std::abs(audio[i] - other[i]) < 1e-6);
    CHECK(magnitude(audio, 440, rate) > 0.04);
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
    projectTests();
    editorTests();
    paintingTests();
    chordTests();
    chordAudioTest();
    for (int rate : {44100, 48000, 96000}) playbackTests(rate);
    denseTest();
}
