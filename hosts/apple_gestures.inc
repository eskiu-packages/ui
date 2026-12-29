// apple_gestures.inc: pinches (prop 108) and double taps (109) on iOS and macOS. Part of both
// hosts' host.mm, which #include it before their views.

#if TARGET_OS_IPHONE
#define UiGesture UIGestureRecognizer
#define UiGestureDelegate UIGestureRecognizerDelegate
#define UiGestureSpace UIView
typedef UIGestureRecognizerState UiGestureState;
static const UiGestureState kGestureBegan = UIGestureRecognizerStateBegan, kGestureChanged = UIGestureRecognizerStateChanged,
                            kGestureEnded = UIGestureRecognizerStateEnded, kGestureCancelled = UIGestureRecognizerStateCancelled;
#else
#define UiGesture NSGestureRecognizer
#define UiGestureDelegate NSGestureRecognizerDelegate
#define UiGestureSpace NSView
typedef NSGestureRecognizerState UiGestureState;
static const UiGestureState kGestureBegan = NSGestureRecognizerStateBegan, kGestureChanged = NSGestureRecognizerStateChanged,
                            kGestureEnded = NSGestureRecognizerStateEnded, kGestureCancelled = NSGestureRecognizerStateCancelled;
#endif

// Where a gesture is, in points from the top left of its node's box as laid out: without the
// node's own transform, so a handler that scales it with the fingers keeps getting the same points.
static CGPoint gesturePoint(UiGesture *gesture) {
    UiGestureSpace *view = gesture.view, *space = view.superview;
    CGPoint at = [gesture locationInView:space];
#if TARGET_OS_IPHONE
    return CGPointMake(at.x - view.center.x + view.bounds.size.width / 2, at.y - view.center.y + view.bounds.size.height / 2);
#else
    return CGPointMake(at.x - view.frame.origin.x, at.y - view.frame.origin.y);
#endif
}

// The recognizers of one node with a pinch or a double tap handler. A pinch is two of them,
// scale and rotation: it begins with the first one that does and ends with the last.
@interface UiFingers : NSObject <UiGestureDelegate>
@property(nonatomic, weak) UiHostNode *node;
@property(nonatomic, strong) UiGesture *zoom, *turn, *twice;
// Which of the two are under way (1 the scale, 2 the rotation).
@property(nonatomic) int live;
@property(nonatomic) double scale, rotation;
@property(nonatomic) CGPoint at;
@end

@implementation UiFingers
- (void)send:(int)phase {
    UiHostNode *node = self.node;
    if (node) ui_dispatch_pinch(node.nodeId, node.generation, phase, (int)std::lround(self.scale * 1000), (int)std::lround(self.rotation * 100),
                                (int)std::lround(self.at.x), (int)std::lround(self.at.y));
}
// A pinch takes over from a drag on the same element, which hears that it was cancelled.
- (void)holdPan:(bool)hold {
#if TARGET_OS_IPHONE
    self.node.pan.enabled = !hold;
#endif
}
- (void)moved:(UiGesture *)gesture {
    UiGestureState state = gesture.state;
    int bit = gesture == self.zoom ? 1 : 2;
    if (state == kGestureBegan || state == kGestureChanged) {
#if TARGET_OS_IPHONE
        // The point between the fingers jumps to the one that is left as the other goes.
        if (gesture.numberOfTouches >= 2) self.at = gesturePoint(gesture);
        if (gesture == self.zoom) self.scale = ((UIPinchGestureRecognizer *)gesture).scale;
        else self.rotation = ((UIRotationGestureRecognizer *)gesture).rotation * 180 / M_PI;
#else
        self.at = gesturePoint(gesture);
        if (gesture == self.zoom) self.scale = std::max(0.01, 1 + ((NSMagnificationGestureRecognizer *)gesture).magnification);
        else self.rotation = -((NSRotationGestureRecognizer *)gesture).rotationInDegrees;   // AppKit's grows the other way
#endif
        // UIKit may go straight to a change, so the first word of a recognizer is its beginning.
        bool first = self.live == 0;
        self.live |= bit;
        if (first) {
            [self holdPan:true];
            double scale = self.scale, rotation = self.rotation;
            self.scale = 1; self.rotation = 0;
            [self send:0];
            if (gesture == self.zoom) self.scale = scale; else self.rotation = rotation;
        }
        [self send:1];
    } else if (state == kGestureEnded || state == kGestureCancelled) {
        if (!(self.live & bit)) return;
        self.live &= ~bit;
        if (self.live) return;
        [self holdPan:false];
        [self send:state == kGestureEnded ? 2 : 3];
    }
}
- (void)tapped:(UiGesture *)gesture {
    UiHostNode *node = self.node;
    CGPoint at = gesturePoint(gesture);
    if (node && gesture.state == kGestureEnded) ui_dispatch_double_tap(node.nodeId, node.generation, (int)std::lround(at.x), (int)std::lround(at.y));
}
// The node's own gestures go together: a scale with a rotation, both with a drag under way.
- (BOOL)gestureRecognizer:(UiGesture *)gesture shouldRecognizeSimultaneouslyWithGestureRecognizer:(UiGesture *)other {
    return gesture.view == other.view;
}
@end

// Prop 108 or 109 on a node: its recognizers, added or removed.
static void fingersListen(UiHostNode *node, int code, bool on) {
    UiFingers *fingers = node.fingers;
    if (!fingers) {
        if (!on) return;
        fingers = node.fingers = [UiFingers new];
        fingers.node = node;
        fingers.scale = 1;
    }
    UiGestureSpace *view = node.view;
    // Told again as it is: a gesture under way goes on.
    if (on && (code == 108 ? fingers.zoom : fingers.twice).view == view) return;
    for (UiGesture *old in code == 108 ? @[fingers.zoom ?: NSNull.null, fingers.turn ?: NSNull.null] : @[fingers.twice ?: NSNull.null])
        if ((id)old != NSNull.null) [old.view removeGestureRecognizer:old];
    if (code == 108) {
        if (fingers.live) [fingers holdPan:false];
        fingers.zoom = fingers.turn = nil;
        fingers.live = 0;
    } else fingers.twice = nil;
    if (!on) return;
#if TARGET_OS_IPHONE
    view.userInteractionEnabled = YES;
    if (code == 108) {
        view.multipleTouchEnabled = YES;
        fingers.zoom = [[UIPinchGestureRecognizer alloc] initWithTarget:fingers action:@selector(moved:)];
        fingers.turn = [[UIRotationGestureRecognizer alloc] initWithTarget:fingers action:@selector(moved:)];
    } else {
        UITapGestureRecognizer *twice = [[UITapGestureRecognizer alloc] initWithTarget:fingers action:@selector(tapped:)];
        twice.numberOfTapsRequired = 2;
        // Each tap is still a press, at once.
        twice.cancelsTouchesInView = NO;
        twice.delaysTouchesEnded = NO;
        fingers.twice = twice;
    }
#else
    if (code == 108) {
        fingers.zoom = [[NSMagnificationGestureRecognizer alloc] initWithTarget:fingers action:@selector(moved:)];
        fingers.turn = [[NSRotationGestureRecognizer alloc] initWithTarget:fingers action:@selector(moved:)];
    } else {
        NSClickGestureRecognizer *twice = [[NSClickGestureRecognizer alloc] initWithTarget:fingers action:@selector(tapped:)];
        twice.numberOfClicksRequired = 2;
        twice.delaysPrimaryMouseButtonEvents = NO;
        fingers.twice = twice;
    }
#endif
    for (UiGesture *gesture in code == 108 ? @[fingers.zoom, fingers.turn] : @[fingers.twice]) {
        gesture.delegate = fingers;
        [view addGestureRecognizer:gesture];
    }
}
