// host_pads.inc: the focus navigation's ring, scrolls, keys and kind of input (desktop_input.inc
// has what Windows shares). Part of host.cpp, which #includes it (one translation unit).

static Node *navParent(Node *node) {
    YGNodeRef up = YGNodeGetParent(node->yoga);
    return up ? (Node *)YGNodeGetContext(up) : nullptr;
}
// A node's top left in the window; false when it is in no layout.
static bool navPoint(Node *node, double &x, double &y) {
    windowPoint(node, x, y);
    YGNodeRef top = node->yoga;
    while (YGNodeGetParent(top)) top = YGNodeGetParent(top);
    if (top == root->yoga) return true;
    for (Node *modal : modals) if (modal->yoga == top) return true;
    return false;
}
static void navWindow(double &w, double &h) { w = stageWidth; h = stageHeight; }
// At `to` points from its start.
static void scrollJump(Node *node, double to) {
    GtkAdjustment *a = node->adjustment;
    gtk_adjustment_set_value(a, scrollFromRight(node) ? gtk_adjustment_get_upper(a) - gtk_adjustment_get_page_size(a) - to : to);
}
static void scrollTurned(Node *node) {
    GtkScrolledWindow *scroll = GTK_SCROLLED_WINDOW(node->content);
    GtkPolicyType bar = node->hidesBar ? GTK_POLICY_EXTERNAL : GTK_POLICY_AUTOMATIC;
    gtk_scrolled_window_set_policy(scroll, node->sideways ? bar : GTK_POLICY_NEVER, node->sideways ? GTK_POLICY_NEVER : bar);
    GtkAdjustment *way = node->sideways ? gtk_scrolled_window_get_hadjustment(scroll) : gtk_scrolled_window_get_vadjustment(scroll);
    if (way == node->adjustment) return;
    g_signal_handlers_disconnect_by_func(node->adjustment, (gpointer)onScroll, node);
    node->adjustment = way;
    g_signal_connect(way, "value-changed", G_CALLBACK(onScroll), node);
}
static bool scrollHeld(void) {
    if (clockFrozen) return true;
    // A button down on its bar, or a finger on it.
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
    GdkSeat *seat = gdk_display_get_default_seat(gtk_widget_get_display(GTK_WIDGET(window)));
    GdkDevice *pointer = seat ? gdk_seat_get_pointer(seat) : nullptr;
    GdkModifierType state = (GdkModifierType)0;
    if (surface && pointer) gdk_surface_get_device_position(surface, pointer, nullptr, nullptr, &state);
    return state & GDK_BUTTON1_MASK;
}

// Scrolls on their way to show an element, by node id: from, to and when they started.
struct ScrollMove { double from, to, start; };
static std::map<int, ScrollMove> scrollMoves;
static gboolean onScrollMoves(gpointer) {
    for (auto at = scrollMoves.begin(); at != scrollMoves.end();) {
        auto found = nodes.find(at->first);
        ScrollMove move = at->second;
        double p = std::min(1.0, (monotonic() - move.start) / 0.2);
        if (found == nodes.end() || !found->second->adjustment) { at = scrollMoves.erase(at); continue; }
        scrollJump(found->second, move.from + (move.to - move.from) * ease(1, p));
        if (p >= 1) at = scrollMoves.erase(at); else ++at;
    }
    return scrollMoves.empty() ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
}
static void navScroll(Node *node, double to) {
    gboolean animate = TRUE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &animate, nullptr);
    if (!animate || clockFrozen) { scrollMoves.erase(node->id); scrollJump(node, to); return; }
    if (scrollMoves.empty()) g_timeout_add(16, onScrollMoves, nullptr);
    scrollMoves[node->id] = {node->scrolled, to, monotonic()};
}
static void navSay(const std::string &label) { announce(label.c_str()); }

// The widget the ring is drawn in: its element's parent, after its children (ringOn).
static GtkWidget *ringParent;
#include "../desktop_input.inc"

static std::string ringLabel(Node *node) { return !node->label.empty() ? node->label : !node->title.empty() ? node->title : node->placeholder; }

static void placeRing(void) {
    Node *node = ringNode();
    GtkWidget *parent = node && node->box ? gtk_widget_get_parent(node->box) : nullptr;
    if (ringParent && ringParent != parent) gtk_widget_queue_draw(ringParent);
    if (ringParent != parent) g_set_weak_pointer(&ringParent, parent);
    if (parent) gtk_widget_queue_draw(parent);
}

// Draws the ring if its element is a child of `widget`: beside the element, so its corners do
// not cut it, and with its transform.
static void ringOn(GtkWidget *widget, GtkSnapshot *snapshot) {
    Node *node = ringNode();
    graphene_rect_t box;
    if (!node || !node->box || gtk_widget_get_parent(node->box) != widget || !gtk_widget_compute_bounds(node->box, widget, &box)) return;
    float width = (float)ringProps[0], out = width + (float)ringProps[2];
    graphene_rect_inset(&box, -out, -out);
    GskRoundedRect shape;
    gsk_rounded_rect_init_from_rect(&shape, &box, ringProps[3] > 0 ? (float)ringProps[3] + width : 0);
    double c[4];
    rgbaOf(ringProps[1], c);
    GdkRGBA color = gdkColor(c), colors[4] = {color, color, color, color};
    float widths[4] = {width, width, width, width};
    gtk_snapshot_append_border(snapshot, &shape, widths, colors);
}

// ---- keys, touches and the pointer ----

// The button (src/elements/gamepad.esk's PadButton) a key stands for, or -1.
static int keyButton(guint key) {
    switch (key) {
    case GDK_KEY_Up: case GDK_KEY_KP_Up: return 10;
    case GDK_KEY_Down: case GDK_KEY_KP_Down: return 11;
    case GDK_KEY_Left: case GDK_KEY_KP_Left: return 12;
    case GDK_KEY_Right: case GDK_KEY_KP_Right: return 13;
    case GDK_KEY_Return: case GDK_KEY_KP_Enter: case GDK_KEY_ISO_Enter: return 0;
    case GDK_KEY_Escape: return 1;
    default: return -1;
    }
}

// Whether what has the keyboard keeps its keys: a text input, or something in a native view.
static bool keepsKeys(void) {
    GtkWidget *focus = gtk_root_get_focus(GTK_ROOT(window));
    if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus))) return true;
    for (GtkWidget *up = focus; up; up = gtk_widget_get_parent(up)) {
        Node *node = nodeOfBox(up);
        if (node && node->kind == 13) return true;
    }
    return false;
}

static gboolean onInput(GtkEventControllerLegacy *, GdkEvent *event, gpointer) {
    // The keys held down: GTK does not say which press is a repeat.
    static std::set<guint> held;
    static double lastX = -1, lastY = -1;
    if (quitting) return FALSE;
    GdkEventType type = gdk_event_get_event_type(event);
    if (type == GDK_TOUCH_BEGIN) ui_dispatch_input_kind(0);
    else if (type == GDK_BUTTON_PRESS) ui_dispatch_input_kind(1);
    else if (type == GDK_MOTION_NOTIFY) {
        // What moves under a still pointer also counts as a motion.
        double x = 0, y = 0;
        gdk_event_get_position(event, &x, &y);
        if (lastX >= 0 && (x != lastX || y != lastY)) ui_dispatch_input_kind(1);
        lastX = x; lastY = y;
    } else if (type == GDK_KEY_RELEASE) held.erase(gdk_key_event_get_keycode(event));
    else if (type == GDK_KEY_PRESS) {
        bool repeat = !held.insert(gdk_key_event_get_keycode(event)).second;
        if (gdk_key_event_is_modifier(event) || keepsKeys()) return FALSE;
        if (gdk_event_get_modifier_state(event) & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) return FALSE;
        // Return and Escape held are one press. The key goes before its kind of input: with the
        // focus hidden it only shows it.
        static bool taken;
        int button = keyButton(gdk_key_event_get_keyval(event));
        if (button < 0) taken = false;
        else if (!repeat || button >= 10) taken = ui_dispatch_key(button) != 0;
        ui_dispatch_input_kind(2);
        return taken;
    }
    return FALSE;
}

// Before the widgets and the window's shortcuts: added last, it runs first.
static void watchInput(void) {
    GtkEventController *input = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(input, GTK_PHASE_CAPTURE);
    g_signal_connect(input, "event", G_CALLBACK(onInput), nullptr);
    gtk_widget_add_controller(window, input);
}
