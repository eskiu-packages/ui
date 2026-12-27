// apple_input.inc: the focus navigation and gamepads on iOS and macOS (docs/hosts.md): the ring
// (props 94 to 97), where an element is, a scroll moved to show one (command 14), and
// GameController's pads. Part of both hosts' host.mm, which #include it after their views.

#import <GameController/GameController.h>

#if TARGET_OS_IPHONE
#define UiAppleView UIView
#else
#define UiAppleView NSView
#endif

// ---- the ring ----

// The element with the ring, its props by code from 94, and the layer that draws it: beside
// the element's own layer, so it is not cut by the element's corners, and it scrolls with it.
static __weak UiHostNode *ringNode;
static int ringProps[4];
static CALayer *ringLayer;
static bool ringArrived;

// Props 94 to 97; false for any other code.
static bool ringProp(UiHostNode *node, int code, int value) {
    if (code < 94 || code > 97) return false;
    if (code == 94 && !value) {
        if (ringNode == node) ringNode = nil;
        return true;
    }
    ringProps[code - 94] = value;
    if (code == 94 && ringNode != node) { ringNode = node; ringArrived = true; }
    return true;
}

// The layer around its element, once the commit is laid out: the element's frame with its
// transform, so it follows a scaled one.
static void placeRing(void) {
    CALayer *layer = ringNode.view.layer, *parent = layer.superlayer;
    if (!parent) { [ringLayer removeFromSuperlayer]; return; }
    if (!ringLayer) ringLayer = [CALayer layer];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    if (ringLayer.superlayer != parent) [parent addSublayer:ringLayer];
    CGFloat width = ringProps[0], out = width + ringProps[2];
    CGRect frame = CGRectInset(layer.frame, -out, -out);
    ringLayer.zPosition = 100000;
    ringLayer.frame = frame;
    ringLayer.borderWidth = width;
    ringLayer.borderColor = colorOf(ringProps[1]).CGColor;
    CGFloat most = std::min(frame.size.width, frame.size.height) / 2;
    ringLayer.cornerRadius = ringProps[3] > 0 ? std::min<CGFloat>(ringProps[3] + width, most) : 0;
    [CATransaction commit];
    if (!ringArrived) return;
    ringArrived = false;
#if TARGET_OS_IPHONE
    if (UIAccessibilityIsVoiceOverRunning()) UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, ringNode.view);
#else
    // VoiceOver's own cursor follows the keyboard's focus, which a button only has with Full
    // Keyboard Access: it says the element instead.
    NSString *label = ringNode.view.accessibilityLabel.length ? ringNode.view.accessibilityLabel : ringNode.title ?: ringNode.placeholder;
    if (label.length && NSWorkspace.sharedWorkspace.voiceOverEnabled) {
        NSAccessibilityPostNotificationWithUserInfo(mainWindow, NSAccessibilityAnnouncementRequestedNotification, @{
            NSAccessibilityAnnouncementKey: label, NSAccessibilityPriorityKey: @(NSAccessibilityPriorityHigh)});
    }
#endif
}

// ---- where an element is ----

static bool isScroll(UiAppleView *view) {
    UiHostNode *node = nodeOf(view);
    return node.kind == 6 && node.view == view;
}

// An element's frame from the window's top left.
static CGRect frameInWindow(UiAppleView *view) {
#if TARGET_OS_IPHONE
    return [view convertRect:view.bounds toView:nil];
#else
    return NSRectToCGRect([view convertRect:view.bounds toView:view.window.contentView]);
#endif
}

extern "C" int ui_host_frame_of(int id, int *x, int *y, int *width, int *height) {
    UiAppleView *view = nodes[@(id)].view;
    if (!view.window) return 0;
    CGRect box = frameInWindow(view);
    *x = (int)std::lround(box.origin.x);
    *y = (int)std::lround(box.origin.y);
    *width = (int)std::lround(box.size.width);
    *height = (int)std::lround(box.size.height);
    int state = 1;
    for (UiAppleView *up = view; up; up = up.superview) {
        if (up.hidden) return 0;
        if (up != view && state == 1 && isScroll(up) && !CGRectIntersectsRect(box, frameInWindow(up))) state = 2;
    }
#if TARGET_OS_IPHONE
    CGRect window = view.window.bounds;
#else
    CGRect window = NSRectToCGRect(view.window.contentView.bounds);
#endif
    return state == 1 && !CGRectIntersectsRect(box, window) ? 0 : state;
}

// Command 14: the element to show and its margin, until the commit is laid out.
static int revealId;
static CGFloat revealMargin;
static void wantReveal(int id, int margin) { revealId = id; revealMargin = margin; }
static void revealWanted(void) {
    UiAppleView *view = nodes[@(revealId)].view;
    revealId = 0;
    if (!view.window) return;
    bool animate = true;
#ifdef UI_TEST
    animate = !clockFrozen;
#endif
#if TARGET_OS_IPHONE
    if (UIAccessibilityIsReduceMotionEnabled()) animate = false;
#else
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) animate = false;
#endif
    // Each scroll around it moves as little as it takes; the ones outside see it where the
    // ones inside leave it.
    CGFloat moved = 0;
    for (UiAppleView *up = view.superview; up; up = up.superview) {
        if (!isScroll(up)) continue;
        CGRect box = CGRectInset(CGRectOffset(frameInWindow(view), 0, -moved), 0, -revealMargin), room = frameInWindow(up);
        CGFloat above = CGRectGetMinY(box) - CGRectGetMinY(room), below = CGRectGetMaxY(box) - CGRectGetMaxY(room);
        CGFloat want = above < 0 || (below > 0 && box.size.height > room.size.height) ? above : below > 0 ? below : 0;
#if TARGET_OS_IPHONE
        UIScrollView *scroll = (UIScrollView *)up;
        CGFloat from = scroll.contentOffset.y, most = scroll.contentSize.height - scroll.bounds.size.height;
#else
        NSScrollView *scroll = (NSScrollView *)up;
        NSClipView *clip = scroll.contentView;
        CGFloat from = clip.bounds.origin.y, most = NSHeight(scroll.documentView.frame) - NSHeight(clip.bounds);
#endif
        CGFloat to = std::max<CGFloat>(0, std::min(most, from + want));
        if (!want || to == from) continue;
        moved += to - from;
#if TARGET_OS_IPHONE
        [scroll setContentOffset:CGPointMake(scroll.contentOffset.x, to) animated:animate];
#else
        if (animate) [clip.animator setBoundsOrigin:NSMakePoint(clip.bounds.origin.x, to)];
        else [clip scrollToPoint:NSMakePoint(clip.bounds.origin.x, to)];
        [scroll reflectScrolledClipView:clip];
#endif
    }
}

// What the navigation draws of a commit, once it is laid out.
static void settleInput(void) {
    if (revealId) revealWanted();
    if (ringNode || ringLayer.superlayer) placeRing();
}

// ---- gamepads ----

// The pads by their controller, each with the id the core knows and its buttons as sent.
@interface UiPadState : NSObject
@property(nonatomic) int padId;
@property(nonatomic) unsigned down;
@end
@implementation UiPadState
@end
static NSMapTable<GCController *, UiPadState *> *pads;

// A PadKind (src/elements/gamepad.esk) by what the system calls the controller.
static int padKind(GCController *controller) {
    NSString *name = [NSString stringWithFormat:@"%@ %@", controller.productCategory, controller.vendorName ?: @""].lowercaseString;
    if ([name containsString:@"xbox"]) return 2;
    if ([name containsString:@"dualshock"] || [name containsString:@"dualsense"] || [name containsString:@"playstation"]) return 3;
    if ([name containsString:@"switch"] || [name containsString:@"joy-con"] || [name containsString:@"nintendo"]) return 4;
    return 1;
}

// A pad's buttons that changed, and its axes; the core has the dead zones.
static void sendPad(GCExtendedGamepad *pad, UiPadState *state) {
    // In PadButton's order; the triggers are axes and the last ones may be missing.
    GCControllerButtonInput *buttons[] = {pad.buttonA, pad.buttonB, pad.buttonX, pad.buttonY, pad.leftShoulder, pad.rightShoulder,
        nil, nil, pad.leftThumbstickButton, pad.rightThumbstickButton, pad.dpad.up, pad.dpad.down, pad.dpad.left, pad.dpad.right,
        pad.buttonMenu, pad.buttonOptions};
    unsigned down = 0;
    for (int i = 0; i < 16; i++) if (buttons[i].pressed) down |= 1u << i;
    unsigned changed = down ^ state.down;
    state.down = down;
    for (int i = 0; i < 16; i++) if (changed >> i & 1) ui_dispatch_gamepad_button(state.padId, i, down >> i & 1);
    ui_dispatch_gamepad_axes(state.padId, pad.leftThumbstick.xAxis.value, -pad.leftThumbstick.yAxis.value,
                             pad.rightThumbstick.xAxis.value, -pad.rightThumbstick.yAxis.value, pad.leftTrigger.value, pad.rightTrigger.value);
}

static void padArrived(GCController *controller) {
    static int lastId;
    if (!controller.extendedGamepad) return;
    UiPadState *state = [pads objectForKey:controller];
    if (!state) {
        state = [UiPadState new];
        state.padId = ++lastId;
        [pads setObject:state forKey:controller];
    }
    ui_dispatch_gamepad(state.padId, padKind(controller), 1);
    controller.extendedGamepad.valueChangedHandler = ^(GCExtendedGamepad *pad, GCControllerElement *element) { sendPad(pad, state); };
}

// The connected pads, to a core that just started: listens for them the first time.
static void reportPads(void) {
    if (!pads) {
        pads = [NSMapTable strongToStrongObjectsMapTable];
        [NSNotificationCenter.defaultCenter addObserverForName:GCControllerDidConnectNotification object:nil queue:NSOperationQueue.mainQueue
            usingBlock:^(NSNotification *note) { padArrived(note.object); }];
        [NSNotificationCenter.defaultCenter addObserverForName:GCControllerDidDisconnectNotification object:nil queue:NSOperationQueue.mainQueue
            usingBlock:^(NSNotification *note) {
                UiPadState *state = [pads objectForKey:note.object];
                if (!state) return;
                [pads removeObjectForKey:note.object];
                ui_dispatch_gamepad(state.padId, 0, 0);
            }];
    }
    for (GCController *controller in GCController.controllers) padArrived(controller);
}

// ---- keys ----

// The button (src/elements/gamepad.esk's PadButton) a key stands for by its USB usage, or -1.
static int keyButton(long usage) {
    return usage == 0x52 ? 10 : usage == 0x51 ? 11 : usage == 0x50 ? 12 : usage == 0x4F ? 13 : usage == 0x28 || usage == 0x58 ? 0
         : usage == 0x29 ? 1 : -1;
}

// Whether what has the keyboard keeps its keys: a text input, or something in a native view.
static bool keepsKeys(id responder) {
#if TARGET_OS_IPHONE
    if ([responder conformsToProtocol:@protocol(UITextInput)]) return true;
#else
    if ([responder isKindOfClass:NSText.class]) return true;
#endif
    if (![responder isKindOfClass:UiAppleView.class]) return false;
    for (UiAppleView *up = responder; up; up = up.superview) if (nodeOf(up).kind == 13) return true;
    return false;
}

#if TARGET_OS_IPHONE
static UIView *firstResponderIn(UIView *view) {
    if (view.isFirstResponder) return view;
    for (UIView *sub in view.subviews) if (UIView *found = firstResponderIn(sub)) return found;
    return nil;
}

// The app's window: touches, pointers and a keyboard's keys, before the views see them.
@interface UiWindow : UIWindow
@end
@implementation UiWindow
- (bool)takes:(UIPressesEvent *)event {
    const UIKeyModifierFlags held = UIKeyModifierCommand | UIKeyModifierControl | UIKeyModifierAlternate;
    bool taken = false;
    for (UIPress *press in event.allPresses) {
        if (press.phase != UIPressPhaseBegan || !press.key || press.key.modifierFlags & held) continue;
        if (self.rootViewController.presentedViewController || keepsKeys(firstResponderIn(self))) continue;
        // The key goes before its kind of input: with the focus hidden it only shows it.
        int button = keyButton(press.key.keyCode);
        if (button >= 0 && ui_dispatch_key(button)) taken = true;
        ui_dispatch_input_kind(2);
    }
    return taken;
}
- (void)sendEvent:(UIEvent *)event {
    if (event.type == UIEventTypeTouches) {
        for (UITouch *touch in event.allTouches) {
            if (touch.phase == UITouchPhaseBegan) ui_dispatch_input_kind(touch.type == UITouchTypeIndirectPointer ? 1 : 0);
        }
    } else if (event.type == UIEventTypePresses && [self takes:(UIPressesEvent *)event]) return;
    [super sendEvent:event];
}
@end
#else
// The mouse and the keys of the app's windows, before the views see them.
static void watchInput(void) {
    mainWindow.acceptsMouseMovedEvents = YES;
    NSEventMask mask = NSEventMaskKeyDown | NSEventMaskMouseMoved | NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown;
    [NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent *(NSEvent *event) {
        static bool taken;
        bool ours = event.window == mainWindow;
        for (UiHostNode *modal in modals) if (modal.sheet && modal.sheet == event.window) ours = true;
        if (!ours) return event;
        if (event.type != NSEventTypeKeyDown) { ui_dispatch_input_kind(1); return event; }
        const NSEventModifierFlags held = NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption;
        if (event.modifierFlags & held || keepsKeys(event.window.firstResponder)) return event;
        int code = event.keyCode;
        int button = keyButton(code == 126 ? 0x52 : code == 125 ? 0x51 : code == 123 ? 0x50 : code == 124 ? 0x4F
                             : code == 36 || code == 76 ? 0x28 : code == 53 ? 0x29 : 0);
        // The key goes before its kind of input: with the focus hidden it only shows it.
        // Return and Escape held are one press.
        if (button < 0) taken = false;
        else if (!event.isARepeat || button >= 10) taken = ui_dispatch_key(button) != 0;
        ui_dispatch_input_kind(2);
        return taken ? nil : event;
    }];
}
#endif
