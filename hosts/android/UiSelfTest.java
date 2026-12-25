package org.eskiu.ui;

import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.view.Choreographer;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;

// The test harness's runs: the self test (an intent with selftest) and the conformance scene
// (an intent with conformance), each writing its result to a JSON file in the app's files.
final class UiSelfTest {
    private final UiActivity activity;
    UiSelfTest(UiActivity activity) { this.activity = activity; }

    // The counter: 100 presses of Increment batched into one commit on the next frame.
    void start() {
        Button button = findButton("Increment");
        UiActivity.require(button != null, "increment button");
        for (int i = 0; i < 100; i++) button.performClick();
        // The queued frame commits before this callback on the next frame.
        Choreographer.getInstance().postFrameCallback(time -> finishSelfTest());
    }

    private Button findButton(String title) {
        for (View view : activity.nodes.values()) if (view instanceof Button && ((Button)view).getText().toString().equals(title)) return (Button)view;
        return null;
    }

    private void finishSelfTest() {
        boolean found = false;
        for (View view : activity.nodes.values()) {
            if (view instanceof TextView && ((TextView)view).getText().toString().equals("Count: 100")) {
                found = view.getWidth() > 0 && view.getHeight() > 0;
            }
        }
        UiActivity.require(found && activity.commits == 2 && activity.frames == 1, "counter, layout or frame batching failed");
        UiActivity.require(activity.root.getPaddingTop() > 0, "root below the status bar");
        runReuseTest();
    }

    // A view reused for another element keeps nothing of the first: a gradient that went away
    // (its pixels: GradientDrawable's colors can be right under an old shader), and an opacity
    // and a background fade that were still running. The move that shares the view's animator
    // with the opacity goes on.
    private void runReuseTest() {
        final int id = -100;
        final UiProps props = activity.props;
        final android.widget.FrameLayout content = activity.findViewById(android.R.id.content);
        final View box = new View(activity);
        content.addView(box, new android.widget.FrameLayout.LayoutParams(40, 40));
        props.prop(id, box, 14, 0);
        props.prop(id, box, 8, 0xff0000ff);
        props.prop(id, box, 50, 0x0000ffff);
        UiActivity.require(pixel(box, 40, 36) != 0xffff0000, "gradient drawn");
        props.prop(id, box, 8, 0x00ff00ff);
        props.prop(id, box, 50, 0);
        UiActivity.require(pixel(box, 80, 2) == 0xff00ff00 && pixel(box, 80, 77) == 0xff00ff00, "flat background after a gradient");
        content.post(() -> {
            props.prop(id, box, 39, 400);
            props.prop(id, box, 15, 0);
            props.prop(id, box, 35, 10);
            props.prop(id, box, 8, 0xff0000ff);
            content.postDelayed(() -> {
                props.prop(id, box, 39, 0);
                props.prop(id, box, 15, 100);
                props.prop(id, box, 8, 0x0000ffff);
                UiActivity.require(box.getAlpha() == 1, "opacity at once");
                content.postDelayed(() -> {
                    UiActivity.require(box.getAlpha() == 1, "opacity after the old fade's end");
                    UiActivity.require(pixel(box, 40, 20) == 0xff0000ff, "background after the old fade's end");
                    UiActivity.require(Math.abs(box.getTranslationX() - 10 * activity.density()) < 0.5f, "the move went on");
                    content.removeView(box);
                    props.forget(id);
                    runDefaultsTest();
                }, 600);
            }, 100);
        });
    }

    private View make(int id, int kind) {
        activity.tree.apply(1, id, 1, 0, 0, kind, null);
        return activity.nodes.get(id);
    }
    private void set(int id, int code, int value) { activity.tree.apply(2, id, 1, 0, value, code, null); }
    private void drop(int id) { activity.tree.apply(6, id, 1, 0, 0, 0, null); }

    // A prop that goes away gives back what the widget had, whatever the order the props come
    // in; an older image does not replace a newer one; a screen sliding out takes no taps.
    private void runDefaultsTest() {
        final float d = activity.density();
        TextView label = (TextView)make(9001, 3);
        set(9001, 2, 20);
        UiActivity.require(label.getPaddingLeft() == Math.round(20 * d), "padding");
        set(9001, 2, 0);
        UiActivity.require(label.getPaddingLeft() == 0, "padding goes away");
        Button button = (Button)make(9002, 4);
        float size = button.getTextSize();
        set(9002, 11, 700);
        UiActivity.require(button.getTextSize() == size, "a button's weight keeps its size");
        set(9002, 10, 30); set(9002, 10, 0);
        UiActivity.require(button.getTextSize() == size, "a button's own size again");
        View box = make(9003, 0);
        set(9003, 88, 1); set(9003, 14, 12);
        box.layout(0, 0, 100, 100);
        android.graphics.Outline outline = new android.graphics.Outline();
        box.getBackground().setBounds(0, 0, 100, 100);
        box.getOutlineProvider().getOutline(box, outline);
        UiActivity.require(Math.abs(outline.getRadius() - 12 * d) < 0.5f, "a radius after a clip");
        View modal = make(9004, 12);
        set(9004, 8, 0xff0000ff); set(9004, 8, 0);
        UiActivity.require(((GradientDrawable)modal.getBackground()).getColor().getDefaultColor() == UiProps.kDim, "a modal's dim again");
        android.widget.SeekBar slider = (android.widget.SeekBar)make(9005, 15);
        set(9005, 33, 0); set(9005, 34, 0); set(9005, 32, 50); set(9005, 34, 100);
        UiActivity.require(slider.getProgress() == 50, "a slider's value over its old maximum");
        TextView line = (TextView)make(9006, 3);
        set(9006, 85, 40);
        int height = line.getLineHeight();
        set(9006, 10, 30);
        UiActivity.require(Math.abs(line.getLineHeight() - height) <= 1, "line height with another font size");
        final ImageView image = (ImageView)make(9007, 7);
        activity.props.loadImage(9007, image, picture("big.png", 3000));
        activity.props.loadImage(9007, image, picture("small.png", 3));
        // Two screens, a button in the top one, which goes as a pop takes it.
        make(9010, 1); make(9011, 14); make(9012, 14);
        final View back = make(9013, 4);
        activity.tree.apply(4, 9010, 1, 0, 0, 0, null);
        activity.tree.apply(4, 9011, 1, 9010, 0, 0, null);
        activity.tree.apply(4, 9012, 1, 9010, 0, 0, null);
        activity.tree.apply(4, 9013, 1, 9012, 0, 0, null);
        set(9011, 23, 1); set(9012, 23, 1);
        activity.root.postDelayed(() -> {
            drop(9012); drop(9013);
            activity.root.postDelayed(() -> { UiActivity.require(back.isAttachedToWindow(), "the screen slides"); back.performClick(); }, 100);
        }, 500);
        activity.root.postDelayed(() -> {
            UiActivity.require(image.getDrawable() != null && image.getDrawable().getIntrinsicWidth() == 3, "the newer image stays");
            for (int id : new int[] {9001, 9002, 9003, 9004, 9005, 9006, 9007, 9011, 9010}) drop(id);
            runTodoTest();
        }, 2500);
    }
    private String picture(String name, int side) {
        android.graphics.Bitmap bitmap = android.graphics.Bitmap.createBitmap(side, side, android.graphics.Bitmap.Config.ARGB_8888);
        bitmap.setDensity(activity.getResources().getDisplayMetrics().densityDpi);
        File file = new File(activity.getFilesDir(), name);
        try (FileOutputStream out = new FileOutputStream(file)) { bitmap.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, out); }
        catch (Exception error) { throw new RuntimeException(error); }
        return file.getPath();
    }

    // The color the view draws in the middle of row y at that height (40 pixels wide).
    private static int pixel(View view, int height, int y) {
        view.layout(0, 0, 40, height);
        android.graphics.Bitmap bitmap = android.graphics.Bitmap.createBitmap(40, height, android.graphics.Bitmap.Config.ARGB_8888);
        view.draw(new android.graphics.Canvas(bitmap));
        return bitmap.getPixel(20, y);
    }

    // Type a task into the TODO's field, press Add, and look for the new row.
    private void runTodoTest() {
        activity.nativeStart(1);
        activity.root.postDelayed(() -> {
            EditText field = null;
            for (View view : activity.nodes.values()) if (view instanceof EditText) field = (EditText)view;
            UiActivity.require(field != null, "todo field");
            UiActivity.require("New task".contentEquals(field.getContentDescription()) && "New task".contentEquals(field.getHint()),
                "field label and hint");
            field.setText("Write the docs");
            final EditText typed = field;
            activity.root.postDelayed(() -> {
                Button add = findButton("Add");
                UiActivity.require(add != null, "add button");
                add.performClick();
                activity.root.postDelayed(() -> {
                    boolean added = false;
                    for (View view : activity.nodes.values()) {
                        if (view instanceof TextView && !(view instanceof EditText) && !(view instanceof Button)
                            && ((TextView)view).getText().toString().equals("Write the docs")) added = true;
                    }
                    UiActivity.require(added && typed.getText().length() == 0, "typed task added and draft cleared");
                    ImageView logo = null;
                    for (View view : activity.nodes.values()) if (view instanceof ImageView) logo = (ImageView)view;
                    UiActivity.require(logo != null && logo.getDrawable() != null && "Eskiu".contentEquals(logo.getContentDescription())
                        && logo.getWidth() == Math.round(48 * activity.density()), "logo image, alt text and size");
                    writeResult();
                }, 300);
            }, 300);
        }, 300);
    }

    private static String roleOf(View view) {
        if (view instanceof Switch) return "switch";
        if (view instanceof android.widget.SeekBar) return "slider";
        if (view instanceof Button) return "button";
        if (view instanceof ProgressBar) return "progressbar";
        if (view instanceof ViewGroup && view.isClickable() && !(view instanceof ScrollView)) return "button";
        if (view instanceof EditText) return "textfield";
        if (view instanceof ImageView) return "image";
        if (view instanceof ScrollView) return "scroll";
        if (view instanceof TextView) return "text";
        return "group";
    }

    // The conformance scene: frames relative to the scene in points, roles, then the
    // handler log after two taps and typing "abc" (tools/conformance.py compares them).
    void runConformance() {
        View suite = null;
        for (View view : activity.nodes.values()) if ("Suite".contentEquals(view.getContentDescription() == null ? "" : view.getContentDescription())) suite = view;
        int[] base = new int[2];
        suite.getLocationInWindow(base);
        StringBuilder frames = new StringBuilder(), roles = new StringBuilder();
        Button tap = null;
        EditText field = null;
        for (View view : activity.nodes.values()) {
            String label = view.getContentDescription() != null ? view.getContentDescription().toString()
                : view instanceof Button ? ((Button)view).getText().toString() : "";
            if (label.isEmpty()) continue;
            int[] at = new int[2];
            view.getLocationInWindow(at);
            float d = activity.density();
            if (frames.length() > 0) { frames.append(','); roles.append(','); }
            frames.append('"').append(label).append("\":[").append(round1((at[0] - base[0]) / d)).append(',')
                .append(round1((at[1] - base[1]) / d)).append(',').append(round1(view.getWidth() / d)).append(',')
                .append(round1(view.getHeight() / d)).append(']');
            roles.append('"').append(label).append("\":\"").append(roleOf(view)).append('"');
            if (label.equals("Tap")) tap = (Button)view;
            if (label.equals("Field")) field = (EditText)view;
        }
        // What was drawn: colors as rrggbbaa, sizes in points.
        View painted = null, press = null;
        TextView title = null;
        Switch toggle = null;
        android.widget.SeekBar volume = null;
        View moved = null;
        for (View view : activity.nodes.values()) {
            if ("Volume".contentEquals(view.getContentDescription() == null ? "" : view.getContentDescription())) volume = (android.widget.SeekBar)view;
            if ("Moved".contentEquals(view.getContentDescription() == null ? "" : view.getContentDescription())) moved = view;
            String label = view.getContentDescription() == null ? "" : view.getContentDescription().toString();
            if (label.equals("Painted")) painted = view;
            if (label.equals("Title")) title = (TextView)view;
            if (label.equals("Press")) press = view;
            if (label.equals("Toggle")) toggle = (Switch)view;
        }
        float d = activity.density();
        GradientDrawable paint = activity.props.paints.get(activity.idOf(painted));
        int[] border = activity.props.borders.get(activity.idOf(painted));
        String styles = "{\"Painted\":{\"background\":\"" + hex(paint.getColor().getDefaultColor()) +
            "\",\"radius\":" + round1(paint.getCornerRadius() / d) + ",\"border\":" + border[0] +
            ",\"borderColor\":\"" + hex(UiProps.argb(border[1])) + "\",\"opacity\":" + round1(painted.getAlpha()) +
            "},\"Title\":{\"color\":\"" + hex(title.getCurrentTextColor()) + "\",\"fontSize\":" +
            round1(title.getTextSize() / d) + ",\"fontWeight\":" + (Build.VERSION.SDK_INT >= 28 ? title.getTypeface().getWeight() : 0) +
            "},\"Moved\":{\"translateX\":" + round1(moved.getTranslationX() / d) + ",\"translateY\":" + round1(moved.getTranslationY() / d) +
            ",\"scale\":" + round1(moved.getScaleX()) + ",\"rotate\":" + round1(moved.getRotation()) + "}}";
        tap.performClick();
        tap.performClick();
        field.setText("abc");
        press.performClick();
        toggle.setChecked(true);
        // A key press is a user's move (setProgress is not): 30 + 40.
        volume.setKeyProgressIncrement(40);
        volume.onKeyDown(android.view.KeyEvent.KEYCODE_DPAD_RIGHT,
            new android.view.KeyEvent(android.view.KeyEvent.ACTION_DOWN, android.view.KeyEvent.KEYCODE_DPAD_RIGHT));
        findButton("Copy").performClick();
        final String result = "{\"status\":\"DONE\",\"session\":\"" + activity.getIntent().getStringExtra("session") +
            "\",\"frames\":{" + frames + "},\"roles\":{" + roles + "},\"styles\":" + styles;
        final View suiteView = suite;
        final String[] modal = {"null"};
        final boolean[] refreshSeen = {false, false};
        final UiCommands commands = activity.commands;
        steps(300,
            // The alert: answer its second button.
            () -> findButton("Ask").performClick(),
            () -> { if (commands.shownAlert != null) { commands.shownAlert.dismiss(); commands.answerAlert.accept(1); } findButton("Open sheet").performClick(); },
            // The modal: measure it, close it from inside.
            () -> { modal[0] = modalReport(); findButton("Close").performClick(); },
            // Back with the modal open closes it (Android only).
            () -> findButton("Open sheet").performClick(),
            activity::onBackPressed,
            // Pull the feed at its top with real touches; "Loaded" hides the indicator.
            () -> {
                View feed = labeled("Feed");
                long now = android.os.SystemClock.uptimeMillis();
                float x = feed.getWidth() / 2f, y = 20 * activity.density();
                feed.dispatchTouchEvent(android.view.MotionEvent.obtain(now, now, android.view.MotionEvent.ACTION_DOWN, x, y, 0));
                for (int i = 1; i <= 5; i++) {
                    feed.dispatchTouchEvent(android.view.MotionEvent.obtain(now, now + i * 16,
                        android.view.MotionEvent.ACTION_MOVE, x, y + i * 30 * activity.density(), 0));
                }
                feed.dispatchTouchEvent(android.view.MotionEvent.obtain(now, now + 100, android.view.MotionEvent.ACTION_UP,
                    x, y + 150 * activity.density(), 0));
            },
            () -> { refreshSeen[0] = refreshShown(); findButton("Loaded").performClick(); },
            () -> refreshSeen[1] = refreshShown(),
            // Scroll the feed: rows near 2000 points mount, rows from the top go.
            () -> {
                for (View view : activity.nodes.values()) {
                    if ("Feed".contentEquals(view.getContentDescription() == null ? "" : view.getContentDescription())) {
                        view.scrollTo(0, Math.round(2000 * activity.density()));
                    }
                }
            },
            () -> {},
            () -> {
                float dd = activity.density();
                int[] origin = new int[2];
                suiteView.getLocationInWindow(origin);
                StringBuilder scrolled = new StringBuilder();
                for (View view : activity.nodes.values()) {
                    String label = view.getContentDescription() == null ? "" : view.getContentDescription().toString();
                    if (!(label.startsWith("Row ") || label.equals("Feed"))) continue;
                    int[] at = new int[2];
                    view.getLocationInWindow(at);
                    if (scrolled.length() > 0) scrolled.append(',');
                    scrolled.append('"').append(label).append("\":[").append(round1((at[0] - origin[0]) / dd)).append(',')
                        .append(round1((at[1] - origin[1]) / dd)).append(',').append(round1(view.getWidth() / dd)).append(',')
                        .append(round1(view.getHeight() / dd)).append(']');
                }
                String json = result + ",\"scrolled\":{" + scrolled + "},\"modal\":" + modal[0] +
                    ",\"refresh\":[" + refreshSeen[0] + "," + refreshSeen[1] + "]" +
                    ",\"log\":\"" + activity.nativeConformanceLog() + "\"}";
                try (FileOutputStream out = new FileOutputStream(new File(activity.getFilesDir(), "conformance.json"))) {
                    out.write(json.getBytes(StandardCharsets.UTF_8));
                } catch (Exception error) { throw new RuntimeException(error); }
            });
    }

    private View labeled(String label) {
        for (View view : activity.nodes.values()) {
            if (label.contentEquals(view.getContentDescription() == null ? "" : view.getContentDescription())) return view;
        }
        return null;
    }
    private boolean refreshShown() {
        for (java.util.Map.Entry<Integer, ProgressBar> entry : activity.props.refreshers.entrySet()) {
            if (entry.getValue().getVisibility() == View.VISIBLE) return true;
        }
        return false;
    }

    // Run each step `delay` ms after the previous one.
    private void steps(int delay, Runnable... list) { step(0, delay, list); }
    private void step(int index, int delay, Runnable[] list) {
        if (index >= list.length) return;
        activity.root.postDelayed(() -> { list[index].run(); step(index + 1, delay, list); }, delay);
    }

    // The open modal's layer and its sheet, in points in the window, and the window size.
    private String modalReport() {
        View layer = null, sheet = null;
        for (java.util.Map.Entry<Integer, View> entry : activity.nodes.entrySet()) {
            if (activity.tree.modalIds.contains(entry.getKey())) layer = entry.getValue();
            if ("Sheet".contentEquals(entry.getValue().getContentDescription() == null ? "" : entry.getValue().getContentDescription())) sheet = entry.getValue();
        }
        if (layer == null || sheet == null) return "null";
        float d = activity.density();
        int[] a = new int[2], b = new int[2];
        layer.getLocationInWindow(a);
        sheet.getLocationInWindow(b);
        View window = activity.getWindow().getDecorView();
        return "{\"cover\":[" + round1(a[0] / d) + "," + round1(a[1] / d) + "," + round1(layer.getWidth() / d) + "," +
            round1(layer.getHeight() / d) + "],\"window\":[" + round1(window.getWidth() / d) + "," +
            round1(window.getHeight() / d) + "],\"sheet\":[" + round1(b[0] / d) + "," + round1(b[1] / d) + "," +
            round1(sheet.getWidth() / d) + "," + round1(sheet.getHeight() / d) + "]}";
    }
    private static float round1(float value) { return Math.round(value * 10) / 10f; }
    private static String hex(int argb) {
        return String.format("%02x%02x%02x%02x", (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff, (argb >>> 24));
    }

    private void writeResult() {
        String result = "{\"status\":\"PASS\",\"session\":\"" + activity.getIntent().getStringExtra("session") + "\",\"events\":100,\"commits\":" + activity.commits +
            ",\"frames\":" + activity.frames + ",\"frameWorkMs\":" + activity.lastFrameMs + ",\"todo\":\"PASS\",\"renderer\":\"android.view + JNI + Yoga\"}";
        try (FileOutputStream out = new FileOutputStream(new File(activity.getFilesDir(), "selftest.json"))) {
            out.write(result.getBytes(StandardCharsets.UTF_8));
        } catch (Exception error) { throw new RuntimeException(error); }
    }
}
