#pragma once
#include "../editor/Ink.h"
#include "nanovg.h"
#include <vector>

// One texture per editor, owned by the UI thread. NanoVG destroys the
// context after IGraphics removes the controls. Only edits require uploads.
class Texture {
public:
    explicit Texture(const spectral::Painting& image)
        : image_(image), pixels_(spectral::columns * spectral::bands) {
        refresh();
    }
    ~Texture() {
        if (id_) nvgDeleteImage(context_, id_);
    }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    void refresh(spectral::InkBounds area = {0, spectral::columns, 0, spectral::bands}) {
        area.paint(image_, pixels_.data());
        dirty_ = true;
    }

    void draw(NVGcontext* vg, float x, float y, float w, float h) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(pixels_.data());
        if (!id_) {
            context_ = vg;
            id_ = nvgCreateImageRGBA(vg, spectral::columns, spectral::bands,
                                     NVG_IMAGE_PREMULTIPLIED, bytes);
            if (!id_) return;
        } else if (dirty_) {
            nvgUpdateImage(vg, id_, bytes);
        }
        dirty_ = false;
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, 6.f);
        nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, id_, 1.f));
        nvgFill(vg);
        nvgRestore(vg);
    }

private:
    const spectral::Painting& image_;
    std::vector<spectral::Pixel> pixels_;
    NVGcontext* context_ = nullptr;
    int id_ = 0;
    bool dirty_ = true;
};
