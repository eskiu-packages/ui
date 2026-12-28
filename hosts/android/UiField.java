package org.eskiu.ui;

import android.text.InputFilter;
import android.text.Spanned;
import android.view.View;
import android.widget.EditText;
import java.nio.charset.StandardCharsets;

// A text input (kind 5): the most text it takes, read only, its placeholder's color (props 104
// to 106), its selection told to the app (107) and moved by it (command 17). The app counts a
// selection in bytes, Android in UTF-16 units.
final class UiField extends EditText {
    private final UiActivity activity;
    private final int node;
    private int limit, hintColor;
    private boolean readOnly, listening, asked, filtered;
    private int toldStart = -1, toldEnd = -1;

    UiField(UiActivity activity, int node) { super(activity); this.activity = activity; this.node = node; }

    static boolean prop(View view, int code, int value) {
        if (code < 104 || code > 107) return false;
        if (view instanceof UiField) ((UiField)view).set(code, value);
        return true;
    }
    private void set(int code, int value) {
        if (code == 104) { limit = value; filter(); }
        else if (code == 105) { readOnly = value != 0; filter(); setShowSoftInputOnFocus(!readOnly); }
        else if (code == 106) { hintColor = value; if (value != 0) hint(); else activity.style.fieldColor(node, this); }
        else listening = value != 0;
    }
    // The app's color for the placeholder, over the one that follows the text's.
    void hint() { if (hintColor != 0) setHintTextColor(UiProps.argb(hintColor)); }

    // What the user types or pastes, never what the app sets.
    private void filter() {
        if (filtered) return;
        filtered = true;
        InputFilter[] had = getFilters(), all = java.util.Arrays.copyOf(had, had.length + 1);
        all[had.length] = this::allow;
        setFilters(all);
    }
    private CharSequence allow(CharSequence source, int start, int end, Spanned old, int from, int to) {
        if (activity.applying) return null;
        if (readOnly) return old.subSequence(from, to);
        return limit > 0 ? new InputFilter.LengthFilter(limit).filter(source, start, end, old, from, to) : null;
    }

    // The app's text: the cursor stays at the end when it was there, else where it was.
    void show(String text) {
        if (getText().toString().equals(text)) return;
        int at = getSelectionStart();
        boolean end = at < 0 || at >= length();
        activity.applying = true;
        setText(text);
        setSelection(end ? length() : Math.min(at, length()));
        activity.applying = false;
    }
    void select(int from, int to) {
        requestFocus();
        String text = getText().toString();
        setSelection(units(text, from), units(text, to));
    }
    private static int units(String text, int bytes) {
        int at = 0;
        while (at < text.length()) {
            int next = text.offsetByCodePoints(at, 1);
            bytes -= bytes(text, at, next);
            if (bytes < 0) break;
            at = next;
        }
        return at;
    }
    private static int bytes(String text, int from, int to) { return text.substring(from, to).getBytes(StandardCharsets.UTF_8).length; }

    // Told once the edit that moved it was. (The view calls this from its constructor too.)
    @Override protected void onSelectionChanged(int start, int end) {
        super.onSelectionChanged(start, end);
        if (!listening || asked) return;
        asked = true;
        post(() -> {
            asked = false;
            Integer generation = activity.generations.get(node);
            if (!activity.active || generation == null || activity.nodes.get(node) != this || getSelectionStart() < 0) return;
            String text = getText().toString();
            int a = bytes(text, 0, Math.min(getSelectionStart(), getSelectionEnd())), b = bytes(text, 0, Math.max(getSelectionStart(), getSelectionEnd()));
            if (a == toldStart && b == toldEnd) return;
            toldStart = a; toldEnd = b;
            activity.nativeSelection(node, generation, a, b);
        });
    }
}
