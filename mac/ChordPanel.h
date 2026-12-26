#import <AppKit/AppKit.h>
#include "Painting.h"

@interface ChordPanel : NSView <NSTextFieldDelegate>
- (spectral::Brush)brush;
@end
