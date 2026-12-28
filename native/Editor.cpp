#include "Instrument.h"
#include "IControl.h"
#include "IGraphics.h"
#include "Texture.h"
#include <cstdio>

using namespace iplug;
using namespace iplug::igraphics;

namespace {
using namespace spectral;

IColor rgb(int code) { return IColor::FromColorCode(code); }
constexpr int accent = 0xffaa80, text = 0xf5f4f9, muted = 0xaeb0bf, ink = 0x241510;
constexpr int editorTag = 1;
const IRECT play{440, 18, 534, 54}, undo{911, 19, 999, 53}, clear{1008, 19, 1096, 53};
const IRECT plain{24, 616, 108, 648}, chord{114, 616, 204, 648};
const IRECT minusButton{34, 562, 66, 594}, plusButton{133, 562, 165, 594};
IRECT field(int i) { return {247.f + 69*i, 564, 309.f + 69*i, 592}; }

void label(IGraphics& g, const char* str, float x, float y, float size, int color,
           EAlign align = EAlign::Center, bool bold = false) {
    g.DrawText(IText(size, rgb(color), bold ? "Bold" : DEFAULT_FONT, align), str, x, y);
}

// The whole editor uses design coordinates. IGraphics scales them for the
// window and display, and supplies mouse events in the same coordinates.
enum class Icon { None, Play, Stop, Plain, Chord };

class Editor final : public IControl {
public:
    Editor(const IRECT& bounds, SpectralPainter& owner, Painting& image, BrushSettings& settings,
           std::atomic<bool>& playing, std::atomic<float>& position)
        : IControl(bounds), owner_(owner), image_(image), settings_(settings), texture_(image),
          playing_(playing), position_(position) {
        mDblAsSingleClick = true;
        SetTextEntryLength(12);
    }

    bool IsDirty() override {
        return IControl::IsDirty() || showingPlayhead_ != playing_.load() ||
               (showingPlayhead_ && progress_ != position_.load());
    }

    void reload() {
        drawing_ = false;
        editing_ = 0;
        texture_.refresh();
        SetDirty(false);
    }

    void Draw(IGraphics& g) override {
        const bool running = playing_.load();
        showingPlayhead_ = running;
        progress_ = running ? position_.load() : 0;
        drawHeader(g, running);
        drawPlot(g, running);
        if (settings_.chord) drawPanel(g);
        button(g, plain, "Plain", !settings_.chord, true, Icon::Plain);
        button(g, chord, "Chord", settings_.chord, true, Icon::Chord);
        label(g, "Drag to paint     ·     Right-drag to erase     ·     Space to play / stop",
              225, 632, 13, muted, EAlign::Near);
        if (plot().Contains(mx_, my_)) {
            auto p = grid(mx_, my_);
            char info[64];
            std::snprintf(info, sizeof info, "%.3f s     %.1f Hz", p.x * seconds / columns, frequency(p.y));
            label(g, info, 1094, 632, 13, accent, EAlign::Far);
        }
    }

    void OnMouseDown(float x, float y, const IMouseMod& mod) override {
        mx_ = x;
        my_ = y;
        if (plot().Contains(x,y)) {
            drawing_ = true;
            stroke_ = settings_.current();
            last_ = grid(x, y);
            image_.beginStroke(last_, mod.R || mod.C, stroke_);
            texture_.refresh(InkBounds::stroke(last_, last_, stroke_));
        } else if (play.Contains(x,y)) toggle();
        else if (undo.Contains(x,y)) undoStroke();
        else if (clear.Contains(x,y)) {
            image_.clear();
            texture_.refresh();
            owner_.projectEdited();
        } else if (plain.Contains(x,y) || chord.Contains(x,y)) {
            bool selected = chord.Contains(x,y);
            if (settings_.chord != selected) {
                settings_.chord = selected;
                owner_.projectEdited();
            }
        } else if (settings_.chord) panelClick(x,y);
        SetDirty(false);
    }

    void OnMouseDrag(float x, float y, float, float, const IMouseMod&) override {
        if (!drawing_) return;
        mx_ = x;
        my_ = y;
        spectral::Point next = grid(x,y);
        image_.lineTo(next);
        texture_.refresh(InkBounds::stroke(last_, next, stroke_));
        last_ = next;
        SetDirty(false);
    }

    void OnMouseUp(float x, float y, const IMouseMod& mod) override {
        if (!drawing_) return;
        OnMouseDrag(x,y,0,0,mod);
        drawing_ = false;
        owner_.projectEdited();
    }

    void OnMouseOver(float x, float y, const IMouseMod&) override {
        if (mx_ == x && my_ == y) return;
        mx_ = x;
        my_ = y;
        GetUI()->SetMouseCursor(plot().Contains(x,y) ? ECursor::CROSS : ECursor::ARROW);
        SetDirty(false);
    }

    void OnMouseOut() override {
        mx_ = my_ = -1;
        GetUI()->SetMouseCursor(ECursor::ARROW);
        SetDirty(false);
    }

    bool key(const IKeyPress& key, bool up) {
        if (key.VK == kVK_SPACE) {
            if (!up && !spaceHeld_) toggle();
            spaceHeld_ = !up;
            return true;
        }
        if (key.C && key.VK == kVK_Z && !key.S) {
            if (!up) undoStroke();
            return true;
        }
        return false;
    }

    void OnTextEntryCompletion(const char* str, int) override {
        if (str && settings_.edit(editing_, str)) owner_.projectEdited();
        SetDirty(false);
    }

private:
    IRECT plot() const { return {76, 96, 1096, settings_.chord ? 540.f : 604.f}; }
    spectral::Point grid(float x, float y) const {
        IRECT r = plot();
        return {std::clamp((x-r.L)*columns/double(r.W()) - 0.5, 0., columns - 1.),
                std::clamp((r.B-y)*bands/double(r.H()) - 0.5, 0., bands - 1.)};
    }

    void toggle() {
        playing_.store(!playing_.load());
        SetDirty(false);
    }

    void undoStroke() {
        if (!image_.canUndo()) return;
        drawing_ = false;
        image_.undo();
        texture_.refresh();
        owner_.projectEdited();
        SetDirty(false);
    }

    void panelClick(float x, float y) {
        const auto previous = settings_.count;
        if (minusButton.Contains(x,y) && settings_.count > 2) --settings_.count;
        if (plusButton.Contains(x,y) && settings_.count < Brush::maxNotes) ++settings_.count;
        if (previous != settings_.count) owner_.projectEdited();
        for (int i = 1; i < settings_.count; ++i) {
            if (!field(i).Contains(x,y)) continue;
            editing_ = i;
            char value[20];
            std::snprintf(value, sizeof value, "%g", settings_.intervals[i]);
            GetUI()->CreateTextEntry(*this, IText(14, rgb(text)), field(i), value, kNoValIdx);
            break;
        }
    }

    void button(IGraphics& g, const IRECT& r, const char* title, bool selected = false,
                bool enabled = true, Icon icon = Icon::None) {
        const bool hover = enabled && r.Contains(mx_, my_);
        g.FillRoundRect(rgb(selected ? (hover ? 0xffbc99 : accent) :
                            (hover ? 0x40414d : 0x2c2d36)), r, 8);
        const auto fg = selected ? ink : (enabled ? text : 0x767787);
        float x = r.MW(), y = r.MH();
        if (icon == Icon::Play || icon == Icon::Stop) {
            if (icon == Icon::Stop) g.FillRoundRect(rgb(fg), {x-27,y-6,x-15,y+6}, 2);
            else g.FillTriangle(rgb(fg), x-26,y-7, x-26,y+7, x-14,y);
            x += 10;
        } else if (icon == Icon::Plain || icon == Icon::Chord) {
            const int n = icon == Icon::Plain ? 0 : 1;
            for (int i = -n; i <= n; ++i)
                g.FillRoundRect(rgb(fg), {x-31,y+4*i-1,x-18,y+4*i+1}, 1);
            x += 10;
        }
        label(g, title, x, y, 14, fg, EAlign::Center, true);
    }

    void drawHeader(IGraphics& g, bool running) {
        const int heights[] = {9, 19, 30, 15, 24, 12};
        for (int i = 0; i < 6; ++i) {
            const float x = 26.f + 5*i, h = heights[i]*.5f;
            g.FillRoundRect(rgb(i<2 ? 0xcf79ff : i<4 ? 0xff728d : 0xffb17f), {x,36-h,x+3.5f,36+h}, 1.75f);
        }
        label(g, "Spectral Painter", 65, 36, 21, text, EAlign::Near, true);
        button(g, play, running ? "Stop" : "Play", true, true, running ? Icon::Stop : Icon::Play);
        char time[24];
        std::snprintf(time, sizeof time, "%.3f", progress_ * seconds);
        label(g, time, 602, 36, 16, text, EAlign::Far, true);
        std::snprintf(time, sizeof time, "/  %.3f s", seconds);
        label(g, time, 612, 36, 15, muted, EAlign::Near);
        button(g, undo, "Undo", false, image_.canUndo());
        button(g, clear, "Clear");
    }

    void drawPanel(IGraphics& g) {
        g.FillRoundRect(rgb(0x23242b), {24,552,1096,604}, 9);
        button(g, minusButton, "-", false, settings_.count > 2);
        button(g, plusButton, "+", false, settings_.count < Brush::maxNotes);
        char s[24];
        std::snprintf(s, sizeof s, "%d notes", settings_.count);
        label(g, s, 99, 578, 13, text, EAlign::Center, true);
        label(g, "Semitones", 211, 571, 12, muted);
        label(g, "above root", 211, 585, 12, muted);
        label(g, "Root", 273, 578, 14, accent, EAlign::Center, true);
        for (int i = 1; i < settings_.count; ++i) {
            auto box = field(i);
            g.FillRoundRect(rgb(0x15161c), box, 6);
            g.DrawRoundRect(rgb(box.Contains(mx_,my_) ? accent : 0x40414d), box, 6);
            std::snprintf(s, sizeof s, "%g", settings_.intervals[i]);
            label(g, s, box.MW(), box.MH(), 14, text);
        }
    }

    void drawPlot(IGraphics& g, bool running) {
        const auto r = plot();
        g.FillRoundRect(rgb(0x0b0c12), r, 6);
        char s[24];
        label(g, "Hz", 60, 78, 12, muted, EAlign::Far);
        for (int i = 0; i <= 32; ++i) {
            float x = r.L + r.W()*i/32;
            if (i && i < 32)
                g.DrawLine(rgb(i%4 ? 0x16171f : 0x292a36), x,r.T,x,r.B);
            if (i%4 == 0) {
                std::snprintf(s, sizeof s, "%.1f s", seconds*i/32);
                label(g, s, x, 78, 12, muted, i==0 ? EAlign::Near : i==32 ? EAlign::Far : EAlign::Center);
            }
        }
        for (int band = 0; band < bands; band += bandsPerOctave/4) {
            float y = r.B - (band + 0.5f)*r.H()/bands;
            bool octave = band%bandsPerOctave == 0;
            if (band && band < bands-1)
                g.DrawLine(rgb(octave ? 0x2b2c39 : 0x171822), r.L,y,r.R,y);
            if (octave) {
                std::snprintf(s, sizeof s, "%.0f", frequency(band));
                label(g, s, 60, y, 13, muted, EAlign::Far);
            }
        }
        texture_.draw(static_cast<NVGcontext*>(g.GetDrawContext()), r.L, r.T, r.W(), r.H());
        g.DrawRoundRect(rgb(0x383943), r, 6);
        if (running) {
            float x = r.L + progress_*r.W();
            g.DrawLine(rgb(0xffc399), x,r.T,x,r.B,nullptr,2);
        }
        if (!drawing_ && r.Contains(mx_,my_)) {
            const auto brush = settings_.current();
            const auto p = grid(mx_,my_);
            for (int i = 0; i < brush.count(); ++i) {
                if (p.y + brush.offset(i) > bands-1) continue;
                g.DrawEllipse(rgb(0xffbc98), mx_, my_ - brush.offset(i)*r.H()/bands,
                              Painting::radiusX*r.W()/columns, Painting::radiusY*r.H()/bands);
            }
        }
    }

    SpectralPainter& owner_;
    Painting& image_;
    BrushSettings& settings_;
    Texture texture_;
    std::atomic<bool>& playing_;
    std::atomic<float>& position_;
    float progress_ = 0, mx_ = -1, my_ = -1;
    int editing_ = 0;
    bool drawing_ = false, spaceHeld_ = false, showingPlayhead_ = false;
    spectral::Point last_{};
    Brush stroke_;
};
} // namespace

void SpectralPainter::layout(IGraphics& g) {
    g.LoadFont(DEFAULT_FONT, "Arial", ETextStyle::Normal);
    g.LoadFont("Bold", "Arial", ETextStyle::Bold);
    g.EnableMouseOver(true);
    g.SetScaleConstraints(0.72f, 2.f);
    g.AttachPanelBackground(rgb(0x191a20));
    g.AttachCornerResizer(EUIResizerMode::Scale, false, rgb(0x525360), rgb(accent));
    auto* editor = new Editor(g.GetBounds(), *this, painting_, settings_, playing_, position_);
    g.AttachControl(editor, editorTag);
    g.SetKeyHandlerFunc([editor](const IKeyPress& key, bool up) { return editor->key(key, up); });
}

void SpectralPainter::refreshEditor() {
    if (auto* ui = GetUI()) {
        if (auto* control = ui->GetControlWithTag(editorTag))
            static_cast<Editor*>(control)->reload();
    }
}
