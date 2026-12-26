// The "stage" view on macOS: plain green; it reports its clicks.
#import "ui_native.h"

@interface GlassStage : NSView
@property(nonatomic, copy) UiViewEmit emit;
@end
@implementation GlassStage
- (void)mouseDown:(NSEvent *)event { self.emit(@"click", @""); }
@end

UI_NATIVE_SETUP(stage) {
    ui_register_view(@"stage", ^NSView *(UiViewEmit emit) {
        GlassStage *view = [GlassStage new];
        view.emit = emit;
        view.wantsLayer = YES;
        view.layer.backgroundColor = [NSColor colorWithSRGBRed:0 green:200 / 255.0 blue:0 alpha:1].CGColor;
        return view;
    }, ^(NSView *view, NSString *name, NSString *value) {});
}
