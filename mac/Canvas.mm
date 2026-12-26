#import "Canvas.h"
#import "ChordPanel.h"
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>

using namespace spectral;

namespace {
NSColor* rgb(int hex) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0
                              green:((hex >> 8) & 255) / 255.0
                               blue:(hex & 255) / 255.0 alpha:1];
}

NSFont* mono(CGFloat size) {
    return [NSFont monospacedDigitSystemFontOfSize:size weight:NSFontWeightMedium];
}

void label(NSString* text, NSPoint p, NSFont* font, int color, CGFloat anchor = 0) {
    NSDictionary* attrs = @{NSFontAttributeName:font, NSForegroundColorAttributeName:rgb(color)};
    NSSize size = [text sizeWithAttributes:attrs];
    [text drawAtPoint:NSMakePoint(round(p.x - anchor * size.width), round(p.y - size.height/2))
       withAttributes:attrs];
}

void fill(NSRect rect, CGFloat radius, int color) {
    [rgb(color) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:rect xRadius:radius yRadius:radius] fill];
}

void line(CGFloat x1, CGFloat y1, CGFloat x2, CGFloat y2, int color) {
    [rgb(color) setStroke];
    [NSBezierPath strokeLineFromPoint:NSMakePoint(x1, y1) toPoint:NSMakePoint(x2, y2)];
}

// Premultiplied RGBA. Low-level ink blends into the grid beneath it.
struct Pixel { uint8_t r, g, b, a; };
Pixel colorForInk(int ink) {
    constexpr Pixel stops[] = {{0,0,0,0}, {81,37,155,188}, {176,54,184,245},
                               {247,76,119,255}, {255,134,77,255}, {255,207,114,255}, {255,252,204,255}};
    double s = std::sqrt(ink / 255.0) * 6;
    int i = std::min(5, int(s));
    auto mix = [t = s - i](int a, int b) { return uint8_t(a + t * (b - a)); };
    Pixel a = stops[i], b = stops[i+1];
    return {mix(a.r,b.r), mix(a.g,b.g), mix(a.b,b.b), mix(a.a,b.a)};
}

NSTextField* readout(NSFont* font, int color) {
    NSTextField* field = [NSTextField labelWithString:@""];
    field.font = font;
    field.textColor = rgb(color);
    field.alignment = NSTextAlignmentRight;
    return field;
}
} // namespace

@interface TransportButton : NSButton
@property BOOL primary;
@property(copy) NSString* symbol;
@end

@implementation TransportButton
- (BOOL)acceptsFirstResponder { return NO; }
- (void)drawRect:(NSRect)rect {
    BOOL down = self.highlighted;
    int bg = _primary ? (down ? 0xe38967 : 0xffaa80) : (down ? 0x41414b : 0x2a2b33);
    int fg = _primary ? 0x241510 : (self.enabled ? 0xe3e3eb : 0x80818c);
    fill(self.bounds, 8, bg);
    NSImage* icon = [NSImage imageWithSystemSymbolName:_symbol accessibilityDescription:nil];
    NSFont* font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
    CGFloat x = floor((self.bounds.size.width - [self.title sizeWithAttributes:@{NSFontAttributeName:font}].width - 21) / 2);
    NSImage* tinted = [NSImage imageWithSize:NSMakeSize(14, 14) flipped:NO
        drawingHandler:^BOOL(NSRect dst) {
            [icon drawInRect:dst];
            [rgb(fg) setFill];
            NSRectFillUsingOperation(dst, NSCompositingOperationSourceIn);
            return YES;
        }];
    [tinted drawInRect:NSMakeRect(x, NSMidY(self.bounds)-7, 14, 14)];
    label(self.title, NSMakePoint(x + 21, NSMidY(self.bounds)), font, fg);
}
@end

@implementation Canvas {
    std::shared_ptr<Instrument> _instrument;
    AVAudioEngine* _engine;
    NSTimer* _timer;
    TransportButton *_play, *_undo, *_clear, *_plain, *_chord;
    ChordPanel* _panel;
    CAShapeLayer* _preview;
    Brush _stroke;
    NSTextField *_time, *_hover;
    CALayer* _head;
    NSBitmapImageRep* _bitmap;
    Pixel _palette[256];
    NSTrackingArea* _tracking;
    BOOL _drawing;
    spectral::Point _previous;
}

- (TransportButton*)button:(NSString*)title symbol:(NSString*)symbol action:(SEL)action {
    TransportButton* button = [[TransportButton alloc] initWithFrame:NSZeroRect];
    button.title = title;
    button.symbol = symbol;
    button.bordered = NO;
    button.target = self;
    button.action = action;
    [self addSubview:button];
    return button;
}

- (instancetype)initWithFrame:(NSRect)frame instrument:(std::shared_ptr<Instrument>)instrument {
    if (!(self = [super initWithFrame:frame])) return nil;
    _instrument = instrument;
    self.wantsLayer = YES;
    _play = [self button:@"Play" symbol:@"play.fill" action:@selector(togglePlay:)];
    _play.primary = YES;
    _undo = [self button:@"Undo" symbol:@"arrow.uturn.backward" action:@selector(undo:)];
    _undo.enabled = NO;
    _clear = [self button:@"Clear" symbol:@"trash" action:@selector(clear:)];
    _plain = [self button:@"Plain" symbol:@"paintbrush.pointed.fill" action:@selector(selectBrush:)];
    _chord = [self button:@"Chord" symbol:@"line.3.horizontal" action:@selector(selectBrush:)];
    _plain.primary = YES;
    _panel = [[ChordPanel alloc] initWithFrame:NSZeroRect];
    _panel.hidden = YES;
    [self addSubview:_panel];
    _preview = [CAShapeLayer layer];
    _preview.strokeColor = rgb(0xffbc98).CGColor;
    _preview.fillColor = [rgb(0xffaa80) colorWithAlphaComponent:0.18].CGColor;
    _preview.masksToBounds = YES;
    [self.layer addSublayer:_preview];
    _time = readout(mono(15), 0xf1f1f5);
    _time.stringValue = @"0.000";
    _hover = readout(mono(12), 0xffb48f);
    [self addSubview:_time];
    [self addSubview:_hover];

    _bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:columns
        pixelsHigh:bands bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:columns * 4 bitsPerPixel:32];
    std::fill_n(reinterpret_cast<Pixel*>(_bitmap.bitmapData), columns * bands, Pixel{});
    for (int i = 0; i < 256; ++i) _palette[i] = colorForInk(i);
    _head = [CALayer layer];
    _head.backgroundColor = rgb(0xffc399).CGColor;
    _head.hidden = YES;
    [self.layer addSublayer:_head];
    self.needsLayout = YES;
    return self;
}

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isOpaque { return YES; }
- (NSRect)plot {
    CGFloat bottom = _panel.hidden ? 56 : 120;
    return NSMakeRect(76, bottom, self.bounds.size.width - 100, self.bounds.size.height - 114 - bottom);
}

- (void)selectBrush:(TransportButton*)sender {
    [self.window makeFirstResponder:self];
    _plain.primary = sender == _plain;
    _chord.primary = sender == _chord;
    _plain.needsDisplay = _chord.needsDisplay = YES;
    _panel.hidden = !_chord.primary;
    _preview.path = nil;
    self.needsLayout = YES;
    self.needsDisplay = YES;
    [self updateTrackingAreas];
    [self.window invalidateCursorRectsForView:self];
}

- (void)layout {
    [super layout];
    CGFloat w = self.bounds.size.width, y = self.bounds.size.height - 68;
    _play.frame = NSMakeRect(round(w/2) - 120, y, 94, 36);
    _time.frame = NSMakeRect(round(w/2) - 20, y + 7, 64, 21);
    _undo.frame = NSMakeRect(w - 209, y + 1, 88, 34);
    _clear.frame = NSMakeRect(w - 112, y + 1, 88, 34);
    _plain.frame = NSMakeRect(24, 12, 84, 32);
    _chord.frame = NSMakeRect(114, 12, 90, 32);
    _panel.frame = NSMakeRect(24, 56, w - 48, 52);
    _hover.frame = NSMakeRect(w - 194, 18, 172, 18);
    if (!NSEqualRects(_preview.frame, self.plot)) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        _preview.frame = self.plot;
        _preview.path = nil;
        [CATransaction commit];
    }
}

- (void)drawRect:(NSRect)dirty {
    NSRect plot = self.plot;
    CGFloat w = self.bounds.size.width, h = self.bounds.size.height;
    [rgb(0x191a20) setFill];
    NSRectFill(dirty);
    const int heights[] = {9, 19, 30, 15, 24, 12};
    for (int i = 0; i < 6; ++i)
        fill(NSMakeRect(26 + i*5, h - 50 - heights[i]/2, 3.5, heights[i]), 1.75,
             i < 2 ? 0xcf79ff : (i < 4 ? 0xff728d : 0xffb17f));
    label(@"Spectral Painter", NSMakePoint(65, h - 50), [NSFont systemFontOfSize:19 weight:NSFontWeightSemibold], 0xf5f4f9);
    label([NSString stringWithFormat:@"/  %.3f s", seconds],
          NSMakePoint(round(w/2) + 52, h - 50), mono(14), 0xa4a5b1);
    label(@"Drag to paint    ·    Right-drag to erase    ·    Space to play / stop",
          NSMakePoint(225, 28), [NSFont systemFontOfSize:12 weight:NSFontWeightMedium], 0xa4a5b1);
    label(@"Hz", NSMakePoint(60, NSMaxY(plot)+17), mono(11), 0xa4a5b1, 1);
    fill(plot, 6, 0x0b0c12);
    for (int i = 0; i <= 32; ++i) {
        CGFloat x = round(NSMinX(plot) + i * plot.size.width / 32);
        if (i > 0 && i < 32)
            line(x+0.5, NSMinY(plot), x+0.5, NSMaxY(plot), i%4 ? 0x16171f : 0x292a36);
        if (i%4 == 0)
            label([NSString stringWithFormat:@"%.1f s", seconds*i/32], NSMakePoint(x, NSMaxY(plot)+17),
                  mono(11), 0xb1b2be, i == 0 ? 0 : (i == 32 ? 1 : 0.5));
    }
    for (int band = 0; band < bands; band += bandsPerOctave / 4) {
        CGFloat y = round(NSMinY(plot) + (band + 0.5) * plot.size.height / bands);
        if (band > 0 && band < bands-1)
            line(NSMinX(plot), y+0.5, NSMaxX(plot), y+0.5, band%bandsPerOctave ? 0x171822 : 0x2b2c39);
        if (band%bandsPerOctave == 0)
            label([NSString stringWithFormat:@"%.0f", frequency(band)], NSMakePoint(60, y), mono(12), 0xb1b2be, 1);
    }
    NSBezierPath* outline = [NSBezierPath bezierPathWithRoundedRect:plot xRadius:6 yRadius:6];
    [rgb(0x383943) setStroke];
    [outline stroke];
    [outline addClip];
    [_bitmap drawInRect:plot fromRect:NSZeroRect operation:NSCompositingOperationSourceOver
               fraction:1 respectFlipped:NO hints:@{NSImageHintInterpolation:@(NSImageInterpolationHigh)}];
}

- (void)refreshFrom:(spectral::Point)a to:(spectral::Point)b {
    const int x0 = std::max(0, int(std::min(a.x,b.x) - Painting::radiusX));
    const int x1 = std::min(columns, int(std::max(a.x,b.x) + Painting::radiusX + 1));
    const int y0 = std::max(0, int(std::min(a.y,b.y) - Painting::radiusY));
    const int y1 = std::min(bands, int(std::max(a.y,b.y) + _stroke.height() + Painting::radiusY + 1));
    auto* pixels = reinterpret_cast<Pixel*>(_bitmap.bitmapData);
    for (int x = x0; x < x1; ++x)
        for (int y = y0; y < y1; ++y)
            pixels[(bands-1-y)*columns+x] = _palette[_instrument->painting.at(x,y)];
    NSRect plot = self.plot;
    double sx = plot.size.width / columns, sy = plot.size.height / bands;
    [self setNeedsDisplayInRect:NSInsetRect(NSMakeRect(plot.origin.x + sx*x0, plot.origin.y + sy*y0,
        sx*(x1-x0), sy*(y1-y0)), -4, -4)];
    _undo.enabled = _instrument->painting.canUndo();
}

- (void)undo:(id)sender {
    _drawing = NO;
    _instrument->painting.undo();
    [self refreshFrom:{0,0} to:{columns-1,bands-1}];
}

- (void)clear:(id)sender {
    _drawing = NO;
    _instrument->painting.clear();
    [self refreshFrom:{0,0} to:{columns-1,bands-1}];
}

- (void)resetCursorRects {
    [super resetCursorRects];
    [self addCursorRect:self.plot cursor:NSCursor.crosshairCursor];
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_tracking) [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc] initWithRect:self.plot
        options:NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow | NSTrackingMouseMoved
        owner:self userInfo:nil];
    [self addTrackingArea:_tracking];
}

- (spectral::Point)gridPoint:(NSEvent*)event {
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    NSRect plot = self.plot;
    return {std::clamp((point.x - plot.origin.x) * columns / plot.size.width - 0.5, 0., columns - 1.),
            std::clamp((point.y - plot.origin.y) * bands / plot.size.height - 0.5, 0., bands - 1.)};
}

- (void)mouseMoved:(NSEvent*)event {
    spectral::Point p = [self gridPoint:event];
    _hover.stringValue = [NSString stringWithFormat:@"%.3f s     %.1f Hz", p.x * seconds / columns, frequency(p.y)];
    if (_panel.hidden || _drawing) return;
    Brush brush = _panel.brush;
    const double sx = self.plot.size.width / columns, sy = self.plot.size.height / bands;
    CGMutablePathRef path = CGPathCreateMutable();
    for (int i = 0; i < brush.count(); ++i) {
        double y = p.y + brush.offset(i);
        if (y > bands - 1) continue;
        CGRect dot = CGRectMake((p.x + 0.5)*sx, (y + 0.5)*sy, 0, 0);
        CGPathAddEllipseInRect(path, nullptr, CGRectInset(dot, -Painting::radiusX*sx, -Painting::radiusY*sy));
    }
    _preview.path = path;
    CGPathRelease(path);
}
- (void)mouseExited:(NSEvent*)event {
    _hover.stringValue = @"";
    _preview.path = nil;
}

- (void)mouseDown:(NSEvent*)event {
    if (!NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], self.plot)) return;
    [self.window makeFirstResponder:self];
    _drawing = YES;
    _preview.path = nil;
    _stroke = _panel.hidden ? Brush{} : _panel.brush;
    _previous = [self gridPoint:event];
    BOOL erase = event.type == NSEventTypeRightMouseDown || (event.modifierFlags & NSEventModifierFlagControl);
    _instrument->painting.beginStroke(_previous, erase, _stroke);
    [self refreshFrom:_previous to:_previous];
}
- (void)mouseDragged:(NSEvent*)event {
    if (!_drawing) return;
    spectral::Point p = [self gridPoint:event];
    _instrument->painting.lineTo(p);
    [self refreshFrom:_previous to:p];
    _previous = p;
    [self mouseMoved:event];
}
- (void)mouseUp:(NSEvent*)event {
    [self mouseDragged:event];
    _drawing = NO;
    if (!NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], self.plot))
        _hover.stringValue = @"";
}
- (void)rightMouseDown:(NSEvent*)event { [self mouseDown:event]; }
- (void)rightMouseDragged:(NSEvent*)event { [self mouseDragged:event]; }
- (void)rightMouseUp:(NSEvent*)event { [self mouseUp:event]; }

- (void)keyDown:(NSEvent*)event {
    if ([event.charactersIgnoringModifiers isEqualToString:@" "]) {
        if (!event.isARepeat) [self togglePlay:self];
    } else [super keyDown:event];
}

- (void)tick:(NSTimer*)timer {
    if (!_engine.running) {
        [self stop];
        _engine = nil;
        return;
    }
    float progress = _instrument->synth.position();
    _time.stringValue = [NSString stringWithFormat:@"%.3f", progress * seconds];
    NSRect plot = self.plot;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _head.frame = NSMakeRect(NSMinX(plot) + round(progress*plot.size.width), NSMinY(plot), 2, plot.size.height);
    _head.hidden = NO;
    [CATransaction commit];
}

- (void)stop {
    _instrument->playing.store(false, std::memory_order_relaxed);
    [_timer invalidate];
    _timer = nil;
    _time.stringValue = @"0.000";
    _play.title = @"Play";
    _play.symbol = @"play.fill";
    _head.hidden = YES;
    // Allow the render thread to finish the release before suspending I/O.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        if (!self->_timer) [self->_engine pause];
    });
}

- (void)togglePlay:(id)sender {
    [self.window makeFirstResponder:self];
    if (_timer) {
        [self stop];
        return;
    }
    NSError* error = nil;
    if (!_engine) _engine = makeEngine(_instrument, &error);
    if (!_engine.running && ![_engine startAndReturnError:&error]) {
        _engine = nil;
        [self presentError:error];
        return;
    }
    _instrument->playing.store(true, std::memory_order_relaxed);
    _play.title = @"Stop";
    _play.symbol = @"stop.fill";
    _timer = [NSTimer timerWithTimeInterval:1./60 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}
@end
