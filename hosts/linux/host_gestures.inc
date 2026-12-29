// host_gestures.inc: pinches (prop 108) and double taps (109) on Linux (part of host.cpp).

// A pinch under way on a node: from two fingers on a touch screen, a touchpad's own pinch, or
// Ctrl with the wheel, which ends when the wheel rests.
struct Pinching {
    int id = 0;
    double reach = 0, angle = 0, scale = 1, turn = 0, x = 0, y = 0;
    guint rest = 0;
};
static Pinching pinching;

static void pinchSend(int phase) {
    auto found = nodes.find(pinching.id);
    if (found == nodes.end() || !live(found->second)) return;
    ui_dispatch_pinch(pinching.id, found->second->generation, phase, (int)std::lround(pinching.scale * 1000), (int)std::lround(pinching.turn * 100),
                      (int)std::lround(pinching.x), (int)std::lround(pinching.y));
}
static void pinchEnd(bool cancelled) {
    if (!pinching.id) return;
    if (pinching.rest) g_source_remove(pinching.rest);
    pinching.rest = 0;
    pinchSend(cancelled ? 3 : 2);
    pinching.id = 0;
}
static void pinchBegin(Node *node) {
    pinchEnd(true);
    pinching = Pinching{};
    pinching.id = node->id;
}

// Where an event is, in points from the top left of the node's box as laid out: without the
// node's own transform, so a handler that scales it with the fingers keeps getting the same points.
static bool eventPoint(Node *node, GdkEvent *event, double *x, double *y) {
    GtkWidget *parent = gtk_widget_get_parent(node->box);
    GtkNative *native = parent ? gtk_widget_get_native(parent) : nullptr;
    double ex, ey, ox, oy;
    if (!native || !event) return false;
    if (!gdk_event_get_position(event, &ex, &ey)) {
        // A wheel's events say no position: the pointer's is asked for. X takes only the seat's
        // own pointer there, not the device that turned.
        GdkSeat *seat = gdk_event_get_seat(event);
        GdkDevice *pointer = seat ? gdk_seat_get_pointer(seat) : nullptr;
        if (!pointer || !gdk_surface_get_device_position(gdk_event_get_surface(event), pointer, &ex, &ey, nullptr)) return false;
    }
    gtk_native_get_surface_transform(native, &ox, &oy);
    graphene_point_t from = {(float)(ex - ox), (float)(ey - oy)}, to;
    if (!gtk_widget_compute_point(GTK_WIDGET(native), parent, &from, &to)) return false;
    *x = to.x - node->x;
    *y = to.y - node->y;
    return true;
}

static void onPinchUpdate(GtkGesture *gesture, GdkEventSequence *, gpointer) {
    Node *node = nodeOfBox(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture)));
    if (!live(node) || pinching.id != node->id) return;
    GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
    if (event && gdk_event_get_event_type(event) == GDK_TOUCHPAD_PINCH) {
        if (gdk_touchpad_event_get_gesture_phase(event) == GDK_TOUCHPAD_GESTURE_PHASE_UPDATE) {
            pinching.scale = gdk_touchpad_event_get_pinch_scale(event);
            pinching.turn += gdk_touchpad_event_get_pinch_angle_delta(event) * 180 / G_PI;
        }
        eventPoint(node, event, &pinching.x, &pinching.y);
        pinchSend(1);
        return;
    }
    // Both fingers' points in the node's parent, from their last events.
    GList *fingers = gtk_gesture_get_sequences(gesture);
    double at[2][2];
    int found = 0;
    for (GList *finger = fingers; finger && found < 2; finger = finger->next)
        if (eventPoint(node, gtk_gesture_get_last_event(gesture, (GdkEventSequence *)finger->data), &at[found][0], &at[found][1])) found++;
    g_list_free(fingers);
    if (found < 2) return;
    // The order of the two may change between events: the angle is kept within a quarter turn
    // of the last one.
    double reach = std::max(1.0, std::hypot(at[1][0] - at[0][0], at[1][1] - at[0][1]));
    double angle = std::atan2(at[1][1] - at[0][1], at[1][0] - at[0][0]) * 180 / G_PI;
    pinching.x = (at[0][0] + at[1][0]) / 2;
    pinching.y = (at[0][1] + at[1][1]) / 2;
    if (!pinching.reach) { pinching.reach = reach; pinching.angle = angle; }
    pinching.scale = reach / pinching.reach;
    double turn = angle - pinching.angle;
    pinching.turn = turn - std::round((turn - pinching.turn) / 180) * 180;
    pinchSend(1);
}
static void onPinchBegin(GtkGesture *gesture, GdkEventSequence *sequence, gpointer) {
    Node *node = nodeOfBox(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture)));
    if (!live(node)) return;
    pinchBegin(node);
    // It takes the fingers: a drag on the element, or a scroll around it, hears it was cancelled.
    gtk_gesture_set_state(gesture, GTK_EVENT_SEQUENCE_CLAIMED);
    pinchSend(0);
    onPinchUpdate(gesture, sequence, nullptr);
}
static void onPinchEnd(GtkGesture *gesture, GdkEventSequence *, gpointer cancelled) {
    Node *node = nodeOfBox(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture)));
    if (node && pinching.id == node->id) pinchEnd(cancelled != nullptr);
}

static gboolean onPinchWheel(GtkEventControllerScroll *controller, double, double dy, gpointer) {
    Node *node = nodeOfBox(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller)));
    if (!live(node) || !(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller)) & GDK_CONTROL_MASK)) return FALSE;
    bool pixels = gtk_event_controller_scroll_get_unit(controller) == GDK_SCROLL_UNIT_SURFACE;
    GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller));
    if (pinching.id != node->id || !pinching.rest) {
        pinchBegin(node);
        eventPoint(node, event, &pinching.x, &pinching.y);
        pinchSend(0);
    } else {
        g_source_remove(pinching.rest);
        eventPoint(node, event, &pinching.x, &pinching.y);
    }
    pinching.scale *= std::exp(-std::max(-0.5, std::min(0.5, dy * (pixels ? 0.01 : 0.2))));
    pinching.rest = g_timeout_add(200, [](gpointer) -> gboolean { pinching.rest = 0; pinchEnd(false); return G_SOURCE_REMOVE; }, nullptr);
    pinchSend(1);
    return TRUE;
}

// Counted here: GTK starts again from one when a button inside takes the click.
static void onDoubleTap(GtkGestureClick *gesture, int, double, double, gpointer) {
    static int lastId = 0;
    static double lastX = 0, lastY = 0, lastTime = 0;
    Node *node = nodeOfBox(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture)));
    double x = 0, y = 0, now = monotonic();
    if (!live(node)) return;
    eventPoint(node, gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture)), &x, &y);
    int wait = 400;
    g_object_get(gtk_widget_get_settings(node->box), "gtk-double-click-time", &wait, nullptr);
    bool second = lastId == node->id && now - lastTime < wait / 1000.0 && std::hypot(x - lastX, y - lastY) < 30;
    lastId = second ? 0 : node->id;
    lastX = x; lastY = y; lastTime = now;
    if (second) ui_dispatch_double_tap(node->id, node->generation, (int)std::lround(x), (int)std::lround(y));
}

// Props 108 and 109 on a node: their controllers, added or removed.
static void pinchListen(Node *node, bool on) {
    setController(node, GTK_TYPE_GESTURE_ZOOM, on, []() {
        GtkGesture *zoom = gtk_gesture_zoom_new();
        g_signal_connect(zoom, "begin", G_CALLBACK(onPinchBegin), nullptr);
        g_signal_connect(zoom, "update", G_CALLBACK(onPinchUpdate), nullptr);
        g_signal_connect(zoom, "end", G_CALLBACK(onPinchEnd), nullptr);
        g_signal_connect(zoom, "cancel", G_CALLBACK(onPinchEnd), GINT_TO_POINTER(1));
        return GTK_EVENT_CONTROLLER(zoom);
    });
    setController(node, GTK_TYPE_EVENT_CONTROLLER_SCROLL, on, []() {
        GtkEventController *wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
        g_signal_connect(wheel, "scroll", G_CALLBACK(onPinchWheel), nullptr);
        return wheel;
    });
}
static void doubleTapListen(Node *node, bool on) {
    // The buttons inside take the click for themselves: this one hears it on its way down.
    setController(node, GTK_TYPE_GESTURE_CLICK, on, []() {
        GtkGesture *click = gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
        g_signal_connect(click, "pressed", G_CALLBACK(onDoubleTap), nullptr);
        return GTK_EVENT_CONTROLLER(click);
    });
}
