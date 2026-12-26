#import "Canvas.h"

@interface App : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end

@implementation App {
    NSWindow* _window;
    Canvas* _canvas;
}

- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    NSApp.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSMenu* menu = [NSMenu new];
    NSMenu* app = [NSMenu new];
    [menu addItemWithTitle:@"" action:NULL keyEquivalent:@""].submenu = app;
    [app addItemWithTitle:@"Hide Spectral Painter" action:@selector(hide:) keyEquivalent:@"h"];
    [app addItemWithTitle:@"Quit Spectral Painter" action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenu* edit = [[NSMenu alloc] initWithTitle:@"Edit"];
    [menu addItemWithTitle:@"" action:NULL keyEquivalent:@""].submenu = edit;
    [edit addItemWithTitle:@"Undo" action:@selector(undo:) keyEquivalent:@"z"];
    [edit addItem:NSMenuItem.separatorItem];
    [edit addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    NSMenu* window = [[NSMenu alloc] initWithTitle:@"Window"];
    [menu addItemWithTitle:@"" action:NULL keyEquivalent:@""].submenu = window;
    [window addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [window addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
    NSApp.mainMenu = menu;
    NSApp.windowsMenu = window;

    const NSRect frame = NSMakeRect(0, 0, 1120, 680);
    _window = [[NSWindow alloc] initWithContentRect:frame
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable |
                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    _window.title = @"Spectral Painter";
    _window.titleVisibility = NSWindowTitleHidden;
    _window.titlebarAppearsTransparent = YES;
    _window.minSize = NSMakeSize(800, 470);
    _window.releasedWhenClosed = NO;
    _window.delegate = self;
    _window.acceptsMouseMovedEvents = YES;
    _canvas = [[Canvas alloc] initWithFrame:frame instrument:std::make_shared<Instrument>()];
    _window.contentView = _canvas;
    [_window center];
    [_window makeKeyAndOrderFront:nil];
    [_window makeFirstResponder:_canvas];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)windowWillClose:(NSNotification*)notification { [_canvas stop]; }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender { return YES; }
@end

int main() {
    @autoreleasepool {
        NSApplication* app = NSApplication.sharedApplication;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        App* __attribute__((objc_precise_lifetime)) delegate = [App new];
        app.delegate = delegate;
        [app run];
    }
}
