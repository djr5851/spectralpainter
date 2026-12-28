#include "Instrument.h"
#include "IPlug_include_in_plug_src.h"

using namespace iplug;
using namespace iplug::igraphics;

SpectralPainter::SpectralPainter(const InstanceInfo& info)
    : Plugin(info, MakeConfig(0, 1)) {
    mMakeGraphicsFunc = [this] {
        return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS,
                            GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
    };
    mLayoutFunc = [this](IGraphics* ui) { layout(*ui); };
}

void SpectralPainter::OnReset() {
    synth_.emplace(painting_, GetSampleRate());
    position_.store(0, std::memory_order_relaxed);
}

void SpectralPainter::ProcessBlock(sample**, sample** outputs, int frames) {
    const bool play = playing_.load(std::memory_order_relaxed);
    const int channels = NOutChansConnected();
    // iPlug can supply float or double buffers. Keep the synth mono and
    // convert in fixed-size chunks independent of the device block size.
    float mono[512];
    for (int offset = 0; offset < frames; offset += 512) {
        const int n = std::min(512, frames - offset);
        if (synth_) synth_->render(mono, n, play);
        else std::fill_n(mono, n, 0.f);
        for (int ch = 0; ch < channels; ++ch)
            std::copy_n(mono, n, outputs[ch] + offset);
    }
    if (synth_) position_.store(synth_->position(), std::memory_order_relaxed);
}
