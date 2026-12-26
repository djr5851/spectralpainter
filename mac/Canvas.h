#import <AppKit/AppKit.h>
#import "Audio.h"

@interface Canvas : NSView
- (instancetype)initWithFrame:(NSRect)frame instrument:(std::shared_ptr<Instrument>)instrument;
- (void)togglePlay:(id)sender;
- (void)undo:(id)sender;
- (void)stop;
@end
