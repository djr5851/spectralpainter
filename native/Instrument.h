#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "Synth.h"
#include "../editor/BrushSettings.h"
#include <optional>

class SpectralPainter final : public iplug::Plugin {
public:
    explicit SpectralPainter(const iplug::InstanceInfo& info);
    void OnReset() override;
    void ProcessBlock(iplug::sample** inputs, iplug::sample** outputs, int frames) override;

private:
    void layout(iplug::igraphics::IGraphics& graphics);
    spectral::Painting painting_;
    spectral::BrushSettings settings_;
    std::optional<spectral::Synth> synth_;
    std::atomic<bool> playing_{false};
    std::atomic<float> position_{0};
};
