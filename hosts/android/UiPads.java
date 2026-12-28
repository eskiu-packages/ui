package org.eskiu.ui;

import android.graphics.Rect;
import android.graphics.drawable.GradientDrawable;
import android.hardware.input.InputManager;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;
import android.widget.EditText;
import java.util.HashMap;

// The focus navigation and gamepads (docs/hosts.md): the pads, the keys and the kind of input
// the core hears of, the ring (props 94 to 97), where an element is, and a scroll moved to
// show one (command 14).
final class UiPads implements InputManager.InputDeviceListener {
    static native void nativeGamepad(int pad, int kind, int connected);
    static native void nativeButton(int pad, int button, int down);
    static native void nativeAxes(int pad, float lx, float ly, float rx, float ry, float lt, float rt);
    static native void nativeKind(int kind);
    static native int nativeKey(int button);

    private static final int TOUCH = 0, POINTER = 1, KEYBOARD = 2;
    // PadButton's values (src/elements/gamepad.esk).
    private static final int SOUTH = 0, EAST = 1, L2 = 6, R2 = 7, UP = 10, DOWN = 11, LEFT = 12, RIGHT = 13;

    private final UiActivity activity;
    UiPads(UiActivity activity) { this.activity = activity; }

    // Per connected pad: the d-pad's directions held by its keys (bits 0 to 3) and by its hat
    // axes (4 to 7), which some pads send both of.
    private final HashMap<Integer, Integer> crosses = new HashMap<>();
    // The keys the navigation took, whose release is not anyone else's either.
    private final java.util.HashSet<Integer> takenKeys = new java.util.HashSet<>();

    // ---- pads ----

    private InputManager manager() { return (InputManager)activity.getSystemService(UiActivity.INPUT_SERVICE); }
    void listen() { manager().registerInputDeviceListener(this, null); }
    void unlisten() { manager().unregisterInputDeviceListener(this); }
    // The connected pads, to a core that just started.
    void report() {
        crosses.clear();
        for (int id : InputDevice.getDeviceIds()) onInputDeviceAdded(id);
    }
    private static boolean isPad(InputDevice device) {
        if (device == null || device.isVirtual()) return false;
        int sources = device.getSources();
        return (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
               (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }
    // A PadKind by who made it.
    private static int kindOf(InputDevice device) {
        String name = String.valueOf(device.getName()).toLowerCase(java.util.Locale.ROOT);
        switch (device.getVendorId()) {
            case 0x045e: return 2;
            case 0x054c: return 3;
            case 0x057e: return 4;
            case 0x2833: return 5;
            default: return name.contains("xbox") ? 2 : name.contains("nintendo") ? 4 : 1;
        }
    }
    @Override public void onInputDeviceAdded(int id) {
        InputDevice device = InputDevice.getDevice(id);
        if (!activity.active || !isPad(device) || crosses.containsKey(id)) return;
        crosses.put(id, 0);
        nativeGamepad(id, kindOf(device), 1);
    }
    @Override public void onInputDeviceRemoved(int id) {
        if (crosses.remove(id) != null && activity.active) nativeGamepad(id, 0, 0);
    }
    @Override public void onInputDeviceChanged(int id) {}

    // The d-pad's directions held by one of its two sources: what changed of both together.
    private void cross(int pad, int mask, int held) {
        int was = crosses.getOrDefault(pad, 0), now = (was & ~mask) | (held & mask);
        crosses.put(pad, now);
        int before = (was | was >> 4) & 15, after = (now | now >> 4) & 15;
        for (int i = 0; i < 4; i++) if (((before ^ after) >> i & 1) != 0) nativeButton(pad, UP + i, after >> i & 1);
    }
    private static int buttonOf(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_BUTTON_A: return SOUTH;
            case KeyEvent.KEYCODE_BUTTON_B: return EAST;
            case KeyEvent.KEYCODE_BUTTON_X: return 2;
            case KeyEvent.KEYCODE_BUTTON_Y: return 3;
            case KeyEvent.KEYCODE_BUTTON_L1: return 4;
            case KeyEvent.KEYCODE_BUTTON_R1: return 5;
            case KeyEvent.KEYCODE_BUTTON_L2: return L2;
            case KeyEvent.KEYCODE_BUTTON_R2: return R2;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: return 8;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: return 9;
            case KeyEvent.KEYCODE_BUTTON_START: return 14;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return 15;
            default: return -1;
        }
    }
    private static int directionOf(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: return UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return RIGHT;
            default: return -1;
        }
    }
    private static boolean hasAxis(InputDevice device, int axis) {
        return device != null && device.getMotionRange(axis, InputDevice.SOURCE_JOYSTICK) != null;
    }
    // Whether the triggers of this pad are axes: its buttons for them say the same again.
    private static boolean hasTriggers(InputDevice device) {
        return hasAxis(device, MotionEvent.AXIS_LTRIGGER) || hasAxis(device, MotionEvent.AXIS_BRAKE);
    }

    // ---- keys ----

    // True when the event was the pad's or the navigation's: nobody else gets it. A pad's B
    // must not get to Android, which may make it a back press of its own.
    boolean key(KeyEvent event) {
        if (!activity.active) return false;
        int code = event.getKeyCode(), pad = event.getDeviceId();
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        int button = buttonOf(code), direction = directionOf(code);
        if (button >= 0 || (direction >= 0 && isPad(event.getDevice()))) {
            if (event.getRepeatCount() > 0) return true;
            onInputDeviceAdded(pad);
            if (direction >= 0) cross(pad, 1 << (direction - UP), down ? 1 << (direction - UP) : 0);
            else if ((button != L2 && button != R2) || !hasTriggers(event.getDevice())) nativeButton(pad, button, down ? 1 : 0);
            return true;
        }
        if (code == KeyEvent.KEYCODE_ENTER || code == KeyEvent.KEYCODE_NUMPAD_ENTER || code == KeyEvent.KEYCODE_DPAD_CENTER) button = SOUTH;
        else if (code == KeyEvent.KEYCODE_ESCAPE) button = EAST;
        else button = direction;
        if (!down) return takenKeys.remove(code);
        if (button < 0 && !event.isPrintingKey() && code != KeyEvent.KEYCODE_TAB) return false;
        if (event.isCtrlPressed() || event.isAltPressed() || event.isMetaPressed() || keepsKeys()) return false;
        // Return and Escape held are one press.
        if (event.getRepeatCount() > 0 && button >= 0 && button < UP) return takenKeys.contains(code);
        // The key goes before its kind of input: with the focus hidden it only shows it.
        boolean taken = button >= 0 && nativeKey(button) != 0;
        nativeKind(KEYBOARD);
        if (!taken) return false;
        takenKeys.add(code);
        return true;
    }
    // Whether what has the keyboard keeps its keys: a text input, or something in a native view.
    private boolean keepsKeys() {
        View focused = activity.getCurrentFocus();
        if (focused instanceof EditText || (focused != null && focused.onCheckIsTextEditor())) return true;
        for (Object at = focused; at instanceof View; at = ((View)at).getParent()) if (activity.nativeViews.containsValue(at)) return true;
        return false;
    }
    void touched(MotionEvent event) {
        if (!activity.active || event.getActionMasked() != MotionEvent.ACTION_DOWN) return;
        nativeKind(event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE ? POINTER : TOUCH);
    }
    // Sticks, triggers and a mouse's moves; true when it was a pad's.
    boolean moved(MotionEvent event) {
        if (!activity.active) return false;
        if (event.isFromSource(InputDevice.SOURCE_MOUSE) && event.getActionMasked() == MotionEvent.ACTION_HOVER_MOVE) nativeKind(POINTER);
        if (!event.isFromSource(InputDevice.SOURCE_JOYSTICK) || event.getActionMasked() != MotionEvent.ACTION_MOVE) return false;
        int pad = event.getDeviceId();
        onInputDeviceAdded(pad);
        float x = event.getAxisValue(MotionEvent.AXIS_HAT_X), y = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
        cross(pad, 0xf0, (y < -0.5f ? 16 : 0) | (y > 0.5f ? 32 : 0) | (x < -0.5f ? 64 : 0) | (x > 0.5f ? 128 : 0));
        nativeAxes(pad, event.getAxisValue(MotionEvent.AXIS_X), event.getAxisValue(MotionEvent.AXIS_Y),
            event.getAxisValue(MotionEvent.AXIS_Z), event.getAxisValue(MotionEvent.AXIS_RZ),
            Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER), event.getAxisValue(MotionEvent.AXIS_BRAKE)),
            Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER), event.getAxisValue(MotionEvent.AXIS_GAS)));
        return true;
    }
    // In the background the core lets go of what was held; the releases do not come here.
    void paused() { for (Integer pad : crosses.keySet()) crosses.put(pad, 0); takenKeys.clear(); }
    // Whether the core's focus navigation is on: Android's own stays out of it.
    boolean navigating() { return activity.active && nativeKey(-1) != 0; }

    // ---- where an element is ----

    private boolean isScroll(ViewParent view) { return UiScrolls.is(view) && activity.nodes.containsValue(view); }
    // ui_host_frame_of: the state (0 not on screen, 1 on it, 2 out of a scroll's view) and the
    // frame in points in the window.
    static int[] frameOf(int id) {
        UiActivity activity = UiActivity.current();
        View view = activity == null ? null : activity.nodes.get(id);
        if (view == null || !view.isShown()) return new int[5];
        Rect box = inWindow(view);
        int state = 1;
        for (ViewParent up = view.getParent(); up != null; up = up.getParent()) {
            if (activity.pads.isScroll(up) && !Rect.intersects(box, inWindow((View)up))) { state = 2; break; }
        }
        View window = view.getRootView();
        if (state == 1 && !Rect.intersects(box, new Rect(0, 0, window.getWidth(), window.getHeight()))) state = 0;
        float d = activity.density();
        return new int[] {state, Math.round(box.left / d), Math.round(box.top / d), Math.round(box.width() / d), Math.round(box.height() / d)};
    }
    private static Rect inWindow(View view) {
        int[] at = new int[2];
        view.getLocationInWindow(at);
        return new Rect(at[0], at[1], at[0] + Math.round(view.getWidth() * view.getScaleX()), at[1] + Math.round(view.getHeight() * view.getScaleY()));
    }

    // Command 14: the element to show and its margin, until the commit is laid out.
    private int revealId, revealMargin;
    void reveal(int id, int margin) { revealId = id; revealMargin = Math.round(margin * activity.density()); }
    private void revealWanted() {
        View view = activity.nodes.get(revealId);
        revealId = 0;
        if (view == null || !view.isShown()) return;
        Rect box = inWindow(view);
        box.inset(-revealMargin, -revealMargin);
        // Each scroll around it moves as little as it takes; the ones outside see it where the
        // ones inside leave it.
        for (ViewParent up = view.getParent(); up != null; up = up.getParent()) {
            if (!isScroll(up)) continue;
            View scroll = (View)up;
            boolean sideways = UiScrolls.sideways(scroll);
            Rect room = inWindow(scroll);
            int before = sideways ? box.left - room.left : box.top - room.top;
            int after = sideways ? box.right - room.right : box.bottom - room.bottom;
            boolean longer = sideways ? box.width() > room.width() : box.height() > room.height();
            int want = before < 0 || (after > 0 && longer) ? before : Math.max(after, 0);
            if (want == 0) continue;
            // The offset counts from the right in a sideways scroll laid out right to left.
            int sign = UiScrolls.fromRight(scroll) ? -1 : 1, from = UiScrolls.at(scroll);
            int by = (UiScrolls.go(scroll, from + sign * want, true) - from) * sign;
            box.offset(sideways ? -by : 0, sideways ? 0 : -by);
        }
    }

    // ---- the ring ----

    // The element with the ring, its props by code from 94, and what draws it: in its parent's
    // overlay, so the element's own corners do not cut it and it scrolls with it.
    private int ringed;
    private final int[] ring = new int[4];
    private GradientDrawable drawing;
    private ViewGroup drawnIn;
    private boolean arrived;

    void prop(int id, int code, int value) {
        if (code == 94 && value == 0) { if (ringed == id) ringed = 0; return; }
        ring[code - 94] = value;
        if (code == 94 && ringed != id) { ringed = id; arrived = true; }
    }
    // Once a commit is laid out.
    void committed() {
        activity.scrolls.settle();
        if (revealId != 0) revealWanted();
        View view = ringed == 0 ? null : activity.nodes.get(ringed);
        ViewGroup parent = view != null && view.getParent() instanceof ViewGroup ? (ViewGroup)view.getParent() : null;
        if (drawnIn != null && drawnIn != parent) { drawnIn.getOverlay().remove(drawing); drawnIn = null; }
        if (parent == null) return;
        if (drawing == null) drawing = new GradientDrawable();
        float d = activity.density();
        int[] t = activity.props.transformOf(ringed);
        float scale = t == null ? 1 : t[2] / 100f, out = (ring[0] + ring[2]) * d;
        float x = (view.getLeft() + view.getRight()) / 2f + (t == null ? 0 : t[0] * d), y = (view.getTop() + view.getBottom()) / 2f + (t == null ? 0 : t[1] * d);
        float w = view.getWidth() * scale / 2 + out, h = view.getHeight() * scale / 2 + out;
        drawing.setBounds(Math.round(x - w), Math.round(y - h), Math.round(x + w), Math.round(y + h));
        drawing.setStroke(Math.round(ring[0] * d), UiProps.argb(ring[1]));
        // The stroke's corners are its middle's.
        drawing.setCornerRadius(ring[3] == 0 ? 0 : (ring[3] + ring[0] / 2f) * d);
        if (drawnIn == null) { parent.getOverlay().add(drawing); drawnIn = parent; }
        parent.invalidate();
        if (arrived && activity.touchExploring()) view.performAccessibilityAction(
            android.view.accessibility.AccessibilityNodeInfo.AccessibilityAction.ACTION_ACCESSIBILITY_FOCUS.getId(), null);
        arrived = false;
    }
    void clear() {
        if (drawnIn != null) drawnIn.getOverlay().remove(drawing);
        drawnIn = null;
        ringed = revealId = 0;
    }
}
