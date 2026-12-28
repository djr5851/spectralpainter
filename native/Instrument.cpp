#include "Instrument.h"
#include "../editor/ProjectState.h"
#include "IPlug_include_in_plug_src.h"

using namespace iplug;
using namespace iplug::igraphics;

SpectralPainter::SpectralPainter(const InstanceInfo& info)
    : Plugin(info, MakeConfig(0, 1)) {
#ifdef VST3_API
    processContextRequirements.needTransportState();
#endif
    mMakeGraphicsFunc = [this] {
        return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS,
                            GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
    };
    mLayoutFunc = [this](IGraphics* ui) { layout(*ui); };
}

void SpectralPainter::OnReset() {
    const auto rate = GetSampleRate();
    if (rate >= 8000 && rate <= 768000) synth_.emplace(painting_, rate);
    else synth_.reset();
    if (hostPlaying_) playing_.store(false);
    hostPlaying_ = false;
    position_.store(0, std::memory_order_relaxed);
}

bool SpectralPainter::SerializeState(IByteChunk& chunk) const {
    const auto bytes = spectral::saveProject(painting_, settings_);
    const int size = static_cast<int>(bytes.size());
    const int before = chunk.Size();
    return chunk.PutBytes(bytes.data(), size) == before + size;
}

int SpectralPainter::UnserializeState(const IByteChunk& chunk, int startPos) {
    if (startPos < 0 || startPos >= chunk.Size()) return -1;
    const auto used = spectral::restoreProject(chunk.GetData() + startPos, chunk.Size() - startPos,
                                               painting_, settings_);
    if (!used) return -1;
    refreshEditor();
    return startPos + static_cast<int>(used);
}

void SpectralPainter::projectEdited() {
#ifdef VST3_API
    // Notify the host about edits that have no automatable parameter.
    setDirty(true);
#endif
}

void SpectralPainter::ProcessBlock(sample**, sample** outputs, int frames) {
#ifdef VST3_API
    // Follow transport changes while allowing manual audition between them.
    const bool running = GetTransportIsRunning();
    if (running != hostPlaying_) {
        hostPlaying_ = running;
        playing_.store(running);
    }
#endif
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
