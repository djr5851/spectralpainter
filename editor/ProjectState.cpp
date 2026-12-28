#include "ProjectState.h"
#include <algorithm>

namespace spectral {
namespace {
// SPNT version 1: dimensions, brush, count, all 11 intervals in thousandths
// of a semitone, then runs of zero or literal intensities in column order.
// Integer fields are explicitly little endian, independent of compiler layout.
constexpr uint8_t header[] = {'S', 'P', 'N', 'T', 1, columns & 255, columns >> 8,
                              bands & 255, bands >> 8};
constexpr size_t cellCount = columns * bands;
constexpr int slots = 11;
static_assert(Brush::maxNotes == slots + 1);

// iPlug2 reads 128-byte blocks. Keep its appended bypass field in a
// separate block in case a host rejects short reads at end of stream.
size_t alignedSize(size_t n) { return (n + 127) / 128 * 128; }
}

std::vector<uint8_t> saveProject(const Painting& image, const BrushSettings& settings) {
    std::vector<uint8_t> bytes(std::begin(header), std::end(header));
    bytes.push_back(settings.chord);
    bytes.push_back(static_cast<uint8_t>(settings.count));
    for (int i = 1; i <= slots; ++i) {
        const auto value = static_cast<uint32_t>(std::lround(settings.intervals[i] * 1000));
        for (int shift : {0, 8, 16}) bytes.push_back(static_cast<uint8_t>(value >> shift));
    }

    auto pixel = [&](size_t i) { return image.at(int(i / bands), int(i % bands)); };
    size_t i = 0;
    while (i < cellCount) {
        const size_t start = i;
        const bool empty = pixel(i) == 0;
        const size_t tag = bytes.size();
        bytes.push_back(0);
        do {
            if (!empty) bytes.push_back(pixel(i));
            ++i;
        } while (i < cellCount && i - start < 128 && (pixel(i) == 0) == empty);
        bytes[tag] = static_cast<uint8_t>((empty ? 128 : 0) | (i - start - 1));
    }
    bytes.resize(alignedSize(bytes.size()));
    return bytes;
}

size_t restoreProject(const uint8_t* data, size_t size, Painting& image, BrushSettings& settings) {
    if (!data || size < sizeof(header) + 2 + slots * 3 ||
        !std::equal(std::begin(header), std::end(header), data)) return 0;
    size_t pos = sizeof(header);
    BrushSettings next;
    if (data[pos] > 1) return 0;
    next.chord = data[pos++] != 0;
    next.count = data[pos++];
    if (next.count < 2 || next.count > Brush::maxNotes) return 0;
    for (int i = 1; i <= slots; ++i) {
        const int value = data[pos] | (data[pos+1] << 8) | (data[pos+2] << 16);
        pos += 3;
        if (value < 1 || value > Brush::maxSemitones * 1000) return 0;
        next.intervals[i] = value / 1000.;
    }

    std::vector<uint8_t> cells(cellCount);
    for (size_t i = 0; i < cellCount;) {
        if (pos == size) return 0;
        const auto tag = data[pos++];
        const size_t count = (tag & 127) + 1;
        if (count > cellCount - i) return 0;
        if (!(tag & 128)) {
            if (count > size - pos) return 0;
            std::copy_n(data + pos, count, cells.data() + i);
            pos += count;
        }
        i += count;
    }
    const auto end = alignedSize(pos);
    if (end > size || !std::all_of(data + pos, data + end, [](uint8_t v) { return v == 0; }))
        return 0;
    if (!image.restore(cells)) return 0;
    settings = next;
    return end;
}

} // namespace spectral
