package org.eskiu.ui;

import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

// Two fingers that pinch or turn on an element (prop 108) and taps in pairs on it (109). It
// only looks on until the second finger is down: then it takes the touch from the element, from
// what is inside it and from a drag under way.
final class UiFingers {
    private final UiActivity activity;
    private final int id;
    boolean pinches, taps;
    // A pinch under way, until every finger is up; the fingers' distance and angle as it began.
    private boolean active, holding;
    private double reach, angle, scale, turn;
    private final float[] first = new float[2], second = new float[2];
    // The last touch that went down, so that hearing of it twice (as it is intercepted and as it
    // arrives) counts once, and the last tap.
    private long downTime, tapTime;
    private float downX, downY, tapX, tapY;
    private boolean still;
    private final int slop;
    UiFingers(UiActivity activity, int id) {
        this.activity = activity;
        this.id = id;
        slop = ViewConfiguration.get(activity).getScaledTouchSlop();
    }
    // A finger's point in pixels from the top left of the view as laid out, without its own
    // transform: a handler that scales it with the fingers keeps getting the same points.
    private static void point(View v, MotionEvent e, int finger, float[] out) {
        out[0] = e.getX(finger); out[1] = e.getY(finger);
        v.getMatrix().mapPoints(out);
    }
    private void send(int phase) {
        if (!activity.active || !activity.generations.containsKey(id)) return;
        float d = activity.density();
        activity.nativePinch(id, activity.generations.get(id), phase, (int)Math.round(scale * 1000), (int)Math.round(turn * 100),
                             Math.round((first[0] + second[0]) / 2 / d), Math.round((first[1] + second[1]) / 2 / d));
    }
    // Hears a touch on the view; true while a pinch has it.
    boolean hear(View v, MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            if (e.getDownTime() != downTime) {
                downTime = e.getDownTime(); downX = e.getRawX(); downY = e.getRawY(); still = true;
                holding = false;
                end(true);
            }
            return false;
        }
        if (e.getPointerCount() > 1 || Math.hypot(e.getRawX() - downX, e.getRawY() - downY) > slop) still = false;
        if (pinches && !active && !holding && e.getPointerCount() >= 2) begin(v, e);
        else if (active) {
            boolean lifts = action == MotionEvent.ACTION_POINTER_UP && e.getPointerCount() <= 2;
            if (action == MotionEvent.ACTION_MOVE && e.getPointerCount() >= 2) move(v, e);
            else if (lifts || action == MotionEvent.ACTION_UP) end(false);
            else if (action == MotionEvent.ACTION_CANCEL) end(true);
        }
        boolean held = holding;
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            holding = false;
            if (taps && still && action == MotionEvent.ACTION_UP) tapped(v, e);
            still = false;
        }
        return held;
    }
    private void begin(View v, MotionEvent e) {
        UiPanTracker pan = activity.props.pans.get(id);
        if (pan != null) pan.cancel();
        active = holding = true;
        if (v.getParent() != null) v.getParent().requestDisallowInterceptTouchEvent(true);
        // The view does not press or hold on to a touch that is now a pinch.
        MotionEvent cancel = MotionEvent.obtain(e);
        cancel.setAction(MotionEvent.ACTION_CANCEL);
        v.onTouchEvent(cancel);
        cancel.recycle();
        point(v, e, 0, first); point(v, e, 1, second);
        reach = Math.max(1, Math.hypot(second[0] - first[0], second[1] - first[1]));
        angle = Math.toDegrees(Math.atan2(second[1] - first[1], second[0] - first[0]));
        scale = 1; turn = 0;
        send(0);
    }
    private void move(View v, MotionEvent e) {
        point(v, e, 0, first); point(v, e, 1, second);
        scale = Math.hypot(second[0] - first[0], second[1] - first[1]) / reach;
        // The angle goes on past half a turn instead of jumping to the other side.
        double turned = Math.toDegrees(Math.atan2(second[1] - first[1], second[0] - first[0])) - angle;
        turn = turned - Math.rint((turned - turn) / 360) * 360;
        send(1);
    }
    private void end(boolean cancelled) {
        if (!active) return;
        active = false;
        send(cancelled ? 3 : 2);
    }
    private void tapped(View v, MotionEvent e) {
        boolean pair = e.getEventTime() - tapTime < ViewConfiguration.getDoubleTapTimeout() && Math.hypot(e.getRawX() - tapX, e.getRawY() - tapY) < slop * 4;
        tapTime = pair ? 0 : e.getEventTime(); tapX = e.getRawX(); tapY = e.getRawY();
        if (!pair || !activity.active || !activity.generations.containsKey(id)) return;
        float d = activity.density();
        point(v, e, 0, first);
        activity.nativeDoubleTap(id, activity.generations.get(id), Math.round(first[0] / d), Math.round(first[1] / d));
    }
}
