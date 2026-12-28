package org.eskiu.ui;

import android.graphics.Canvas;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.HorizontalScrollView;
import android.widget.ScrollView;
import java.util.ArrayList;
import java.util.HashMap;

// Scrolls (kind 6): which way one goes (prop 98), the places it stops at (99), its bar (100),
// where it is and moving it (command 15). An offset is counted from the start: the right edge
// of a sideways one laid out right to left. A scroll view holds one child, the group its
// children go into, and clips its content to the viewport itself: a parent that lets its
// children overflow (UiYogaGroup) turns off the clip the platform's relies on.
final class UiScrolls {
    private final UiActivity activity;
    UiScrolls(UiActivity activity) { this.activity = activity; }

    private static final class State {
        // Whether the app wants its offset, and the lengths last reported.
        boolean listening;
        int viewport = -1, content = -1, snap;
        // The offset in pixels and the viewport it was laid out with.
        int at, laid;
    }
    private final HashMap<Integer, State> states = new HashMap<>();

    private final class Down extends ScrollView {
        private boolean flung;
        Down() { super(activity); }
        @Override protected void dispatchDraw(Canvas canvas) {
            int save = clip(canvas, this);
            super.dispatchDraw(canvas);
            canvas.restoreToCount(save);
        }
        @Override public void fling(int velocity) { flung = true; if (!stop(this, velocity)) super.fling(velocity); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            boolean taken = super.onTouchEvent(e);
            if (lifted(e)) { if (!flung) stop(this, 0); flung = false; }
            return taken;
        }
    }
    private final class Sideways extends HorizontalScrollView {
        private boolean flung;
        Sideways() { super(activity); }
        @Override protected void dispatchDraw(Canvas canvas) {
            int save = clip(canvas, this);
            super.dispatchDraw(canvas);
            canvas.restoreToCount(save);
        }
        @Override public void fling(int velocity) { flung = true; if (!stop(this, velocity)) super.fling(velocity); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            boolean taken = super.onTouchEvent(e);
            if (lifted(e)) { if (!flung) stop(this, 0); flung = false; }
            return taken;
        }
    }
    private static int clip(Canvas canvas, View view) {
        int save = canvas.save();
        canvas.clipRect(view.getScrollX(), view.getScrollY(), view.getScrollX() + view.getWidth(), view.getScrollY() + view.getHeight());
        return save;
    }
    private static boolean lifted(MotionEvent e) {
        return e.getActionMasked() == MotionEvent.ACTION_UP || e.getActionMasked() == MotionEvent.ACTION_CANCEL;
    }

    static boolean is(Object view) { return view instanceof Down || view instanceof Sideways; }
    static boolean sideways(View view) { return view instanceof Sideways; }

    View create(int id, boolean sideways) {
        ViewGroup scroll = sideways ? new Sideways() : new Down();
        scroll.addView(new UiYogaGroup(activity));
        scroll.setOnScrollChangeListener((v, x, y, oldX, oldY) -> moved(id, v));
        states.putIfAbsent(id, new State());
        return scroll;
    }
    void listen(int id, boolean on) {
        State state = states.get(id);
        state.listening = on;
        state.viewport = state.content = -1;
    }
    void forget(int id) { states.remove(id); }
    void clear() { states.clear(); wanted.clear(); }

    // Prop 98 arrives right after the node is made, before its children and its other props:
    // the view that goes sideways takes the place of the one that goes down.
    boolean prop(int id, View view, int code, int value) {
        if (code < 98 || code > 100 || !is(view)) return false;
        if (code == 98) {
            if (sideways(view) == (value != 0)) return true;
            View scroll = create(id, value != 0);
            scroll.setId(view.getId());
            activity.nodes.put(id, scroll);
        } else if (code == 99) states.get(id).snap = value;
        else { view.setHorizontalScrollBarEnabled(value == 0); view.setVerticalScrollBarEnabled(value == 0); }
        return true;
    }

    // ---- where it is, in pixels ----

    static boolean fromRight(View view) {
        return sideways(view) && view.getRootView().getLayoutDirection() == View.LAYOUT_DIRECTION_RTL;
    }
    private static int viewport(View view) { return sideways(view) ? view.getWidth() : view.getHeight(); }
    private static int length(View view) {
        View content = ((ViewGroup)view).getChildAt(0);
        return sideways(view) ? content.getWidth() : content.getHeight();
    }
    private static int most(View view) { return Math.max(0, length(view) - viewport(view)); }
    static int at(View view) {
        int at = sideways(view) ? view.getScrollX() : view.getScrollY();
        return fromRight(view) ? most(view) - at : at;
    }
    // Moves it to `to` pixels from its start, inside its content; where it ends.
    static int go(View view, int to, boolean animated) {
        to = Math.max(0, Math.min(most(view), to));
        int place = fromRight(view) ? most(view) - to : to;
        int x = sideways(view) ? place : view.getScrollX(), y = sideways(view) ? view.getScrollY() : place;
        if (!animated || !animates()) view.scrollTo(x, y);
        else if (view instanceof Sideways) ((Sideways)view).smoothScrollTo(x, y);
        else ((Down)view).smoothScrollTo(x, y);
        return to;
    }
    // Not while the driver has the clock, nor when the system's animations are off.
    private static boolean animates() {
        return android.os.Build.VERSION.SDK_INT < 26 || android.animation.ValueAnimator.areAnimatorsEnabled();
    }

    // The finger left it at `velocity` pixels a second, down or right: to the stop it would
    // reach, or to the next page. False when it stops anywhere.
    private boolean stop(View view, int velocity) {
        State state = states.get(activity.idOf(view));
        if (state == null || state.snap == 0) return false;
        double most = most(view), step = state.snap < 0 ? viewport(view) : state.snap * activity.density();
        if (step <= 0 || most <= 0) return false;
        double from = at(view) / step, speed = fromRight(view) ? -velocity : velocity;
        double target;
        if (state.snap < 0) target = step * (speed > 0 ? Math.floor(from) + 1 : speed < 0 ? Math.ceil(from) - 1 : Math.round(from));
        else {
            double reach = Math.max(0, Math.min(most, at(view) + speed * 0.3));
            target = step * Math.round(reach / step);
            // The end of the content is a stop too.
            if (most - reach < Math.abs(target - reach)) target = most;
        }
        go(view, (int)Math.round(target), true);
        return true;
    }

    // ---- what the app hears ----

    private void moved(int id, View view) {
        // What is inside moved in the window: listened nodes report their new positions.
        if (activity.active) activity.nativeScrolled();
        State state = states.get(id);
        if (state == null || activity.nodes.get(id) != view) return;
        if (state.laid == viewport(view)) state.at = at(view);
        report(id, view, state);
    }
    private void report(int id, View view, State state) {
        if (!activity.active || !state.listening || !activity.generations.containsKey(id)) return;
        float d = activity.density();
        state.viewport = Math.round(viewport(view) / d);
        state.content = Math.round(length(view) / d);
        activity.nativeScroll(id, activity.generations.get(id), Math.round(at(view) / d), state.viewport, state.content);
    }
    // Yoga gave its content this size, in points.
    void content(int id, float width, float height) {
        float d = activity.density();
        View view = activity.nodes.get(id);
        State state = states.get(id);
        UiYogaGroup content = (UiYogaGroup)((ViewGroup)view).getChildAt(0);
        content.contentWidth = Math.max(1, Math.round(width * d));
        content.contentHeight = Math.max(1, Math.round(height * d));
        content.measure(View.MeasureSpec.makeMeasureSpec(content.contentWidth, View.MeasureSpec.EXACTLY),
                        View.MeasureSpec.makeMeasureSpec(content.contentHeight, View.MeasureSpec.EXACTLY));
        content.layout(0, 0, content.contentWidth, content.contentHeight);
        state.laid = viewport(view);
        // From the right, what grows does it before the place shown.
        if (fromRight(view)) go(view, state.at, false);
        if (view instanceof ScrollView) activity.props.layoutRefresh(id, (ScrollView)view);
        // The app hears its lengths once laid out, and again when they change.
        if (state.viewport != Math.round(viewport(view) / d) || state.content != Math.round(length(view) / d)) report(id, view, state);
    }

    // ---- command 15 ----

    private static final class Move { int id, to; boolean animated; }
    private final ArrayList<Move> wanted = new ArrayList<>();
    void want(int id, int to, boolean animated) {
        Move move = new Move();
        move.id = id; move.to = to; move.animated = animated;
        wanted.add(move);
    }
    // The commit is laid out.
    void settle() {
        for (Move move : wanted) {
            View view = activity.nodes.get(move.id);
            if (is(view)) go(view, Math.round(Math.min(move.to, 1000000) * activity.density()), move.animated);
        }
        wanted.clear();
    }
}
