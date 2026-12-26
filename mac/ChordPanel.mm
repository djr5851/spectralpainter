#import "ChordPanel.h"
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>

using spectral::Brush;

@implementation ChordPanel {
    int _count;
    double _intervals[Brush::maxNotes];
    NSTextField* _fields[Brush::maxNotes];
    NSTextField *_countLabel, *_caption;
    NSButton *_minus, *_plus;
}

- (instancetype)initWithFrame:(NSRect)frame {
    if (!(self = [super initWithFrame:frame])) return nil;
    self.wantsLayer = YES;
    self.layer.backgroundColor = [NSColor colorWithWhite:0.14 alpha:1].CGColor;
    self.layer.cornerRadius = 9;
    _minus = [NSButton buttonWithTitle:@"−" target:self action:@selector(changeCount:)];
    _plus = [NSButton buttonWithTitle:@"+" target:self action:@selector(changeCount:)];
    _minus.toolTip = @"Remove the last note";
    _plus.toolTip = @"Add a note (up to 12 including the root)";
    _countLabel = [NSTextField labelWithString:@""];
    _countLabel.alignment = NSTextAlignmentCenter;
    _countLabel.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightSemibold];
    _caption = [NSTextField labelWithString:@"Semitones\nabove root"];
    _caption.maximumNumberOfLines = 2;
    _caption.font = [NSFont systemFontOfSize:11 weight:NSFontWeightMedium];
    _caption.textColor = NSColor.secondaryLabelColor;
    for (NSView* view in @[_minus, _countLabel, _plus, _caption]) [self addSubview:view];

    _fields[0] = [NSTextField labelWithString:@"Root"];
    _fields[0].textColor = [NSColor colorWithSRGBRed:1 green:0.68 blue:0.51 alpha:1];
    _fields[0].toolTip = @"The root follows the cursor";
    const int triad[] = {0, 4, 7};
    for (int i = 0; i < Brush::maxNotes; ++i) {
        if (i > 0) {
            _intervals[i] = 12 * (i / 3) + triad[i % 3];
            _fields[i] = [NSTextField textFieldWithString:[NSString stringWithFormat:@"%g", _intervals[i]]];
            _fields[i].delegate = self;
            _fields[i].tag = i;
            _fields[i].toolTip = @"Semitones above the cursor, 0.001 to 84. Decimals allowed.";
            [_fields[i] setAccessibilityLabel:[NSString stringWithFormat:@"Note %d, semitones above root", i + 1]];
        }
        _fields[i].alignment = NSTextAlignmentCenter;
        [self addSubview:_fields[i]];
    }
    _count = 3;
    [self updateCount];
    return self;
}

- (void)layout {
    [super layout];
    const CGFloat mid = NSMidY(self.bounds);
    _minus.frame = NSMakeRect(6, mid - 14, 34, 28);
    _countLabel.frame = NSMakeRect(40, mid - 8, 58, 17);
    _plus.frame = NSMakeRect(98, mid - 14, 34, 28);
    _caption.frame = NSMakeRect(148, mid - 14, 68, 29);
    CGFloat step = std::min(70., (self.bounds.size.width - 218) / _count);
    NSFont* font = [NSFont monospacedDigitSystemFontOfSize:step < 54 ? 10 : 12 weight:NSFontWeightMedium];
    for (int i = 0; i < _count; ++i) {
        CGFloat x = 210 + i * step;
        if (![_fields[i].font isEqual:font]) _fields[i].font = font;
        _fields[i].frame = NSMakeRect(round(x), mid - (i ? 11 : 8), floor(step) - 4, i ? 22 : 17);
    }
}

- (void)updateCount {
    _countLabel.stringValue = [NSString stringWithFormat:@"%d notes", _count];
    _minus.enabled = _count > 2;
    _plus.enabled = _count < Brush::maxNotes;
    for (int i = 1; i < Brush::maxNotes; ++i) _fields[i].hidden = i >= _count;
    self.needsLayout = YES;
}

- (void)changeCount:(NSButton*)sender {
    [self.window makeFirstResponder:self.superview];
    _count = std::clamp(_count + (sender == _plus ? 1 : -1), 2, Brush::maxNotes);
    [self updateCount];
}

- (void)controlTextDidEndEditing:(NSNotification*)notification {
    NSTextField* field = notification.object;
    NSScanner* scanner = [NSScanner scannerWithString:
        [field.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];
    double value = 0;
    if ([scanner scanDouble:&value] && scanner.isAtEnd && value >= 0.001 && value <= Brush::maxSemitones)
        _intervals[field.tag] = std::round(value * 1000) / 1000;
    else
        NSBeep();
    field.stringValue = [NSString stringWithFormat:@"%g", _intervals[field.tag]];
    if ([notification.userInfo[@"NSTextMovement"] integerValue] == NSReturnTextMovement)
        [self.window makeFirstResponder:self.superview];
}

- (Brush)brush {
    Brush brush;
    for (int i = 1; i < _count; ++i) brush.addNote(_intervals[i]);
    return brush;
}
@end
