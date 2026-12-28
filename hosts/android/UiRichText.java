package org.eskiu.ui;

import android.content.Context;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.text.Layout;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.TextPaint;
import android.text.style.BackgroundColorSpan;
import android.text.style.ClickableSpan;
import android.text.style.ForegroundColorSpan;
import android.text.style.MetricAffectingSpan;
import android.text.style.StrikethroughSpan;
import android.text.style.UnderlineSpan;
import android.view.MotionEvent;
import android.view.View;
import android.widget.TextView;
import java.util.HashMap;

// A Text's lines, letter spacing and selection (props 101 to 103), and a RichText's runs (string
// prop 10, src/core/wire.esk) with their links.
final class UiRichText {
    private final UiActivity activity;
    // The runs of a node, and its letter spacing in thousandths of a point.
    private final HashMap<Integer, String> runs = new HashMap<>();
    private final HashMap<Integer, Integer> spacings = new HashMap<>();

    UiRichText(UiActivity activity) { this.activity = activity; }
    void forget(int id) { runs.remove(id); spacings.remove(id); }
    void clear() { runs.clear(); spacings.clear(); }

    // A Text's view: it takes the presses on its links only, so the rest reach what it is in.
    static final class Label extends TextView {
        private ClickableSpan pressed;
        Label(Context context) { super(context); }
        private ClickableSpan linkAt(MotionEvent event) {
            Layout layout = getLayout();
            if (layout == null || !isEnabled() || !(getText() instanceof Spanned)) return null;
            float x = event.getX() - getTotalPaddingLeft() + getScrollX(), y = event.getY() - getTotalPaddingTop() + getScrollY();
            if (y < 0 || y >= layout.getHeight()) return null;
            int line = layout.getLineForVertical((int)y);
            if (x < layout.getLineLeft(line) || x > layout.getLineRight(line)) return null;
            int at = layout.getOffsetForHorizontal(line, x);
            ClickableSpan[] links = ((Spanned)getText()).getSpans(at, at, ClickableSpan.class);
            return links.length > 0 ? links[0] : null;
        }
        @Override public boolean onTouchEvent(MotionEvent event) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) pressed = linkAt(event);
            if (pressed == null) return super.onTouchEvent(event);
            if (action == MotionEvent.ACTION_UP) {
                if (linkAt(event) == pressed) pressed.onClick(this);
                pressed = null;
            } else if (action == MotionEvent.ACTION_CANCEL) pressed = null;
            return true;
        }
    }

    // A run's face, size and letter spacing.
    private static final class RunSpan extends MetricAffectingSpan {
        final Typeface face;
        final float size, spacing;
        RunSpan(Typeface face, float size, float spacing) { this.face = face; this.size = size; this.spacing = spacing; }
        private void apply(TextPaint paint) {
            if (face != null) paint.setTypeface(face);
            if (size > 0) paint.setTextSize(size);
            if (spacing != 0) paint.setLetterSpacing(spacing / paint.getTextSize());
        }
        @Override public void updateMeasureState(TextPaint paint) { apply(paint); }
        @Override public void updateDrawState(TextPaint paint) { apply(paint); }
    }

    boolean prop(int id, View view, int code, int value) {
        if (code < 101 || code > 103) return false;
        if (!(view instanceof TextView)) return true;
        TextView label = (TextView)view;
        if (code == 101) {
            int lines = Paint.UNDERLINE_TEXT_FLAG | Paint.STRIKE_THRU_TEXT_FLAG;
            label.setPaintFlags((label.getPaintFlags() & ~lines) | ((value & 1) != 0 ? Paint.UNDERLINE_TEXT_FLAG : 0)
                | ((value & 2) != 0 ? Paint.STRIKE_THRU_TEXT_FLAG : 0));
        } else if (code == 102) { spacings.put(id, value); space(id, label); }
        else label.setTextIsSelectable((value & 1) != 0);
        return true;
    }
    // Android counts letter spacing in ems: again when the text's size changes.
    private void space(int id, TextView label) {
        Integer points = spacings.get(id);
        if (points != null) label.setLetterSpacing(points / 1000f * activity.density() / label.getTextSize());
    }
    // The node's font or the system's text size changed.
    void refont(int id, TextView label) {
        space(id, label);
        if (runs.containsKey(id)) show(id, label);
    }

    void set(int id, View view, String text) {
        if (!(view instanceof TextView)) return;
        if (text.isEmpty()) {
            if (runs.remove(id) != null) ((TextView)view).setText(((TextView)view).getText().toString());
            return;
        }
        runs.put(id, text);
        show(id, (TextView)view);
    }

    private void show(int id, TextView label) {
        SpannableStringBuilder all = new SpannableStringBuilder();
        for (String run : runs.get(id).split("\u001e")) {
            String[] part = run.split("\u001f", -1);
            if (part.length != 4) continue;
            String[] style = part[0].split(",");
            int flags = Integer.parseInt(style[0]), color = Integer.parseInt(style[1]), background = Integer.parseInt(style[2]);
            int size = Integer.parseInt(style[3]), weight = Integer.parseInt(style[4]), spacing = Integer.parseInt(style[5]);
            int from = all.length();
            all.append(part[3]);
            boolean faced = weight > 0 || (flags & 1) != 0 || !part[1].isEmpty();
            if (faced || size > 0 || spacing != 0) {
                float px = size > 0 ? android.util.TypedValue.applyDimension(android.util.TypedValue.COMPLEX_UNIT_SP, size,
                    activity.getResources().getDisplayMetrics()) : 0;
                put(all, from, new RunSpan(faced ? activity.props.faceOf(id, part[1], weight, (flags & 1) != 0) : null, px,
                    spacing / 1000f * activity.density()));
            }
            if (!part[2].isEmpty()) {
                String link = part[2];
                put(all, from, new ClickableSpan() {
                    @Override public void onClick(View view) {
                        Integer generation = activity.generations.get(id);
                        if (activity.active && generation != null) activity.nativeTextLink(id, generation, link);
                    }
                    // Its look is the run's: the theme's color of a link when the run has none.
                    @Override public void updateDrawState(TextPaint paint) { if (color == 0) paint.setColor(label.getLinkTextColors().getDefaultColor()); }
                });
            }
            if (color != 0) put(all, from, new ForegroundColorSpan(UiProps.argb(color)));
            if (background != 0) put(all, from, new BackgroundColorSpan(UiProps.argb(background)));
            if ((flags & 2) != 0) put(all, from, new UnderlineSpan());
            if ((flags & 4) != 0) put(all, from, new StrikethroughSpan());
        }
        label.setText(all);
    }
    private static void put(SpannableStringBuilder all, int from, Object span) {
        all.setSpan(span, from, all.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }
}
