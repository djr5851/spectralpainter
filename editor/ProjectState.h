#pragma once
#include "BrushSettings.h"
#include <cstddef>

namespace spectral {

// Editor thread only. Restore returns bytes consumed (the host may append its
// own data), or zero without changing the current project on a bad chunk.
std::vector<uint8_t> saveProject(const Painting& image, const BrushSettings& settings);
size_t restoreProject(const uint8_t* data, size_t size, Painting& image, BrushSettings& settings);

} // namespace spectral
