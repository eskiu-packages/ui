package org.eskiu.ui;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.util.TypedValue;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.util.HashMap;

// Int props on the views (layout ones are applied to Yoga in host.cpp), and what they need per
// node: paint, fonts, transforms and transitions, screens, pull to refresh, images.
final class UiProps {
    private final UiActivity activity;
    UiProps(UiActivity activity) { this.activity = activity; }

    // Pull to refresh per scroll: its indicator, over the top of the content.
    final HashMap<Integer, ProgressBar> refreshers = new HashMap<>();
    final HashMap<Integer, UiPanTracker> pans = new HashMap<>();
    final HashMap<Integer, UiFingers> fingers = new HashMap<>();
    // A slider's minimum, maximum and value: SeekBar counts from 0, so its progress is the value
    // minus the minimum, and it cuts a value over a maximum that has not grown yet.
    final HashMap<Integer, int[]> sliderRanges = new HashMap<>();
    // Each node's transforms (translate x, y in points, scale in percent, rotate in degrees)
    // and transition (ms, Easing).
    private final HashMap<Integer, int[]> transforms = new HashMap<>();
    private final HashMap<Integer, int[]> motions = new HashMap<>();
    // The nodes whose opacity or transform has been animated: a value set without a transition
    // has to replace what may still be running. And the background fades that are running.
    private final java.util.HashSet<Integer> animated = new java.util.HashSet<>();
    private final HashMap<Integer, android.animation.ValueAnimator> fades = new HashMap<>();
    // Per view: the drawable that paints background, border and radius, and the font.
    final HashMap<Integer, GradientDrawable> paints = new HashMap<>();
    final HashMap<Integer, int[]> borders = new HashMap<>();
    private final HashMap<Integer, int[]> fonts = new HashMap<>();
    // Italic texts (Style.italic).
    private final java.util.HashSet<Integer> italics = new java.util.HashSet<>();
    // The nodes with a Style.blur, and the translucent fill that stands in for it.
    private final java.util.HashSet<Integer> blurs = new java.util.HashSet<>();
    // Background gradients (Style.gradient) by node: the end color (RGBA, 0: none) and the angle.
    private final HashMap<Integer, int[]> gradients = new HashMap<>();
    // The last background color (RGBA) by node, a gradient's start when one comes later.
    private final HashMap<Integer, Integer> backgrounds = new HashMap<>();
    // Style.font per node, and each font file loaded once (null: it did not load).
    private final HashMap<Integer, String> fontFiles = new HashMap<>();
    private final HashMap<String, Typeface> typefaces = new HashMap<>();
    // Screens (kind 14) that have been on top: a first activation over another slides in, and
    // a removed top screen slides out.
    final java.util.HashSet<Integer> shownScreens = new java.util.HashSet<>();
    final HashMap<Integer, Boolean> activeScreens = new HashMap<>();
    // Screens sliding out: what was inside them stays until they go.
    final java.util.HashSet<View> leaving = new java.util.HashSet<>();
    static final int kSlide = 300;
    // Images scaled without smoothing (Style.pixelated): their drawables do not filter.
    private final java.util.Set<View> pixelated = java.util.Collections.newSetFromMap(new java.util.WeakHashMap<>());

    // A removed node's state.
    void forget(int id) {
        activeScreens.remove(id);
        paints.remove(id); borders.remove(id); fonts.remove(id); italics.remove(id); fontFiles.remove(id); blurs.remove(id); gradients.remove(id); backgrounds.remove(id);
        refreshers.remove(id);
        shownScreens.remove(id); sliderRanges.remove(id); transforms.remove(id); motions.remove(id); pans.remove(id); fingers.remove(id);
        animated.remove(id); stopFade(id); touches.remove(id); loads.remove(id);
    }
    // Every node's state, when a new build of the app's code starts.
    void clear() {
        paints.clear(); borders.clear(); fonts.clear(); italics.clear(); fontFiles.clear(); blurs.clear(); gradients.clear(); backgrounds.clear();
        pans.clear(); fingers.clear(); sliderRanges.clear(); transforms.clear();
        motions.clear(); refreshers.clear(); activeScreens.clear(); leaving.clear();
        animated.clear(); touches.clear(); loads.clear();
        for (android.animation.ValueAnimator fade : fades.values()) fade.cancel();
        fades.clear();
    }

    boolean insideLeaving(View view) {
        for (android.view.ViewParent p = view.getParent(); p instanceof View; p = p.getParent()) if (leaving.contains(p)) return true;
        return false;
    }
    // A view has one touch listener: a scroll's pull to refresh or a modal's backdrop hears
    // the touch first, then the pan.
    private final HashMap<Integer, View.OnTouchListener> touches = new HashMap<>();
    void listenTouch(int id, View view, View.OnTouchListener listener) { touches.put(id, listener); applyTouch(id, view); }
    private void applyTouch(int id, View view) {
        View.OnTouchListener own = touches.get(id);
        UiPanTracker pan = pans.get(id);
        UiFingers pair = fingers.get(id);
        if (pan == null && pair == null) { view.setOnTouchListener(own); return; }
        view.setOnTouchListener((v, e) -> {
            boolean taken = own != null && own.onTouch(v, e);
            if (pair != null && pair.hear(v, e)) return true;
            // A view that takes no clicks would not hear the rest of the touch.
            return pan != null ? pan.touch(v, e) : taken || !v.isClickable();
        });
    }
    // Props 108 (pinches) and 109 (double taps).
    private void listenFingers(int id, View view, int code, boolean on) {
        UiFingers pair = fingers.computeIfAbsent(id, key -> new UiFingers(activity, id));
        if (code == 108) pair.pinches = on; else pair.taps = on;
        if (!pair.pinches && !pair.taps) fingers.remove(id);
        applyTouch(id, view);
    }
    private void listenPan(int id, View view, boolean on) {
        if (on) pans.put(id, new UiPanTracker(activity, id)); else pans.remove(id);
        applyTouch(id, view);
    }
    // The node's easing (prop 40), for its transition and its layout animation.
    int easingOf(int id) { int[] motion = motions.get(id); return motion == null ? 0 : motion[1]; }
    android.animation.TimeInterpolator interpolator(int easing) {
        if (easing == 1) return new android.view.animation.DecelerateInterpolator();
        if (easing == 2) return new android.view.animation.AccelerateInterpolator();
        if (easing == 3) return new android.view.animation.LinearInterpolator();
        if (easing == 4) return new android.view.animation.OvershootInterpolator(1.2f);
        return new android.view.animation.AccelerateDecelerateInterpolator();
    }
    // The node's transition, when it has one and its view is on screen.
    private int[] motionOf(int id, View view) {
        int[] motion = motions.get(id);
        return motion != null && motion[0] > 0 && view.isAttachedToWindow() ? motion : null;
    }
    // The view's animator with the node's transition. Null when the value goes to the view at
    // once. A node animated before without a transition now gets a 0 ms one: it takes only the
    // properties it sets from a running animation (cancel() would stop the others midway, and
    // a screen's slide) and puts their values at once.
    private android.view.ViewPropertyAnimator animatorOf(int id, View view) {
        int[] motion = motionOf(id, view);
        if (motion == null && !animated.contains(id)) return null;
        animated.add(id);
        return view.animate().setDuration(motion == null ? 0 : motion[0]).setInterpolator(interpolator(motion == null ? 0 : motion[1]));
    }
    private void applyTransform(int id, View view) {
        int[] t = transforms.get(id);
        float d = activity.density();
        android.view.ViewPropertyAnimator animator = animatorOf(id, view);
        if (animator == null) {
            view.setTranslationX(t[0] * d); view.setTranslationY(t[1] * d);
            view.setScaleX(t[2] / 100f); view.setScaleY(t[2] / 100f); view.setRotation(t[3]);
            return;
        }
        animator.translationX(t[0] * d).translationY(t[1] * d).scaleX(t[2] / 100f).scaleY(t[2] / 100f).rotation(t[3]).start();
    }
    // The node's transform (see transforms), or null.
    int[] transformOf(int id) { return transforms.get(id); }
    private void stopFade(int id) {
        android.animation.ValueAnimator fade = fades.remove(id);
        if (fade != null) fade.cancel();
    }
    private boolean hasGradient(int id) { int[] g = gradients.get(id); return g != null && g[0] != 0; }
    // What a modal with no background of its own puts over the app.
    static final int kDim = 0x66000000;
    // The node's background color as Android's ARGB, or without one the material of its blur
    // or a modal's dim.
    private int flatOf(int id) {
        int color = backgrounds.getOrDefault(id, 0);
        return color != 0 ? argb(color) : blurs.contains(id) ? material() : activity.tree.modalIds.contains(id) ? kDim : 0;
    }
    // An RGBA color from the core as Android's ARGB.
    static int argb(int rgba) {
        return ((rgba & 0xff) << 24) | ((rgba >>> 24) << 16) | (((rgba >>> 16) & 0xff) << 8) | ((rgba >>> 8) & 0xff);
    }
    private int material() {
        boolean dark = (activity.getResources().getConfiguration().uiMode & android.content.res.Configuration.UI_MODE_NIGHT_MASK)
            == android.content.res.Configuration.UI_MODE_NIGHT_YES;
        return dark ? 0xd91c1c1e : 0xd9f2f2f7;
    }
    private GradientDrawable paintOf(int id, View view) {
        GradientDrawable paint = paints.get(id);
        return paint != null ? paint : newPaint(id, view);
    }
    private GradientDrawable newPaint(int id, View view) {
        GradientDrawable paint = new GradientDrawable();
        paint.setColor(activity.tree.modalIds.contains(id) ? kDim : 0);
        paints.put(id, paint);
        // setBackground resets the padding to the drawable's: keep the view's.
        int l = view.getPaddingLeft(), t = view.getPaddingTop(), r = view.getPaddingRight(), b = view.getPaddingBottom();
        view.setBackground(paint);
        view.setPadding(l, t, r, b);
        // Style.clip with no background had the view's box as its outline.
        view.setOutlineProvider(android.view.ViewOutlineProvider.BACKGROUND);
        view.setClipToOutline(true);
        return paint;
    }
    private void applyBorder(int id, View view) {
        int[] border = borders.get(id);
        if (border != null) paintOf(id, view).setStroke(Math.round(border[0] * activity.density()), border[1] == 0 ? 0xff000000 : argb(border[1]));
    }
    private Typeface typeface(String file) {
        if (typefaces.containsKey(file)) return typefaces.get(file);
        Typeface face = null;
        try {
            face = file.startsWith("/") ? Typeface.createFromFile(file) : Typeface.createFromAsset(activity.getAssets(), file);
        } catch (RuntimeException e) {
            android.util.Log.w("ui", "font " + file + " did not load");
        }
        typefaces.put(file, face);
        return face;
    }
    // The string prop for a font file ("" for none).
    void fontFile(int id, View view, String file) {
        if (file.isEmpty()) fontFiles.remove(id); else fontFiles.put(id, file);
        applyFont(id, view);
    }
    // The node's font again (a password input type changes the face).
    void refreshFont(int id, View view) { applyFont(id, view); }
    // The system's text size changed: sizes in SP are resolved when set, so each text view's
    // again (by `ratio` where the app set none).
    void rescaleFonts(java.util.Map<Integer, View> nodes, float ratio) {
        for (java.util.Map.Entry<Integer, View> entry : nodes.entrySet()) {
            if (!(entry.getValue() instanceof TextView)) continue;
            TextView text = (TextView)entry.getValue();
            if (fonts.containsKey(entry.getKey())) applyFont(entry.getKey(), text);
            else { text.setTextSize(TypedValue.COMPLEX_UNIT_PX, text.getTextSize() * ratio); activity.style.rescale(entry.getKey(), text); activity.richText.refont(entry.getKey(), text); }
        }
    }
    // Style.italic: the face slanted.
    void italic(int id, View view, boolean on) {
        if (on) italics.add(id); else italics.remove(id);
        applyFont(id, view);
    }
    // Font sizes are in SP: the system's text size applies. A button's own size and face are its
    // theme's.
    private void applyFont(int id, View view) {
        if (!(view instanceof TextView)) return;
        int[] font = fonts.getOrDefault(id, new int[] {0, 0});
        TextView text = (TextView)view;
        Button plain = text instanceof Button ? new Button(activity) : null;
        if (font[0] <= 0 && plain != null) text.setTextSize(TypedValue.COMPLEX_UNIT_PX, plain.getTextSize());
        else text.setTextSize(TypedValue.COMPLEX_UNIT_SP, font[0] > 0 ? font[0] : 18);
        String file = fontFiles.get(id);
        Typeface custom = file != null ? typeface(file) : null;
        boolean italic = italics.contains(id);
        if (custom == null && plain != null && font[1] <= 0 && !italic) text.setTypeface(plain.getTypeface());
        else text.setTypeface(face(custom, font[1] > 0 ? font[1] : text instanceof Button ? 500 : 400, italic));
        // The line height was set as what the old font lacked to reach it.
        activity.style.rescale(id, text);
        activity.richText.refont(id, text);
    }
    private static Typeface face(Typeface custom, int weight, boolean italic) {
        if (custom != null) return italic ? Typeface.create(custom, Typeface.ITALIC) : custom;
        if (Build.VERSION.SDK_INT >= 28) return Typeface.create(Typeface.DEFAULT, weight, italic);
        return Typeface.defaultFromStyle((weight >= 600 ? Typeface.BOLD : 0) | (italic ? Typeface.ITALIC : 0));
    }
    // The face of a run of a RichText (UiRichText): the node's where the run says nothing.
    Typeface faceOf(int id, String file, int weight, boolean italic) {
        if (file.isEmpty()) file = fontFiles.get(id);
        int own = fonts.getOrDefault(id, new int[] {0, 0})[1];
        return face(file != null ? typeface(file) : null, weight > 0 ? weight : own > 0 ? own : 400, italic || italics.contains(id));
    }

    // An int prop: the code in kind, the value in before.
    void prop(int id, View view, int code, int value) {
        float d = activity.density();
        if (code >= 32 && code <= 34 && view instanceof android.widget.SeekBar) {
            android.widget.SeekBar slider = (android.widget.SeekBar)view;
            int[] range = sliderRanges.get(id);
            range[code == 33 ? 0 : code == 34 ? 1 : 2] = value;
            slider.setMax(Math.max(0, range[1] - range[0]));
            slider.setProgress(range[2] - range[0]);
            return;
        }
        if (code == 41) { listenPan(id, view, value != 0); return; }
        if (code == 110) {
            if (value == 1) {
                if (view instanceof UiYogaGroup) ((UiYogaGroup)view).leaves = true;
                view.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
            }
            return;
        }
        if (code == 108 || code == 109) { listenFingers(id, view, code, value != 0); return; }
        if (code == 49) {
            // A long press; consumed, so it is not also a click.
            view.setOnLongClickListener(value == 0 ? null : v -> {
                if (activity.active && activity.generations.containsKey(id)) activity.nativeLongPress(id, activity.generations.get(id));
                return true;
            });
            if (value == 0) view.setLongClickable(false);
            return;
        }
        if (code == 31) {
            // A pointer (a mouse, a stylus) entering and leaving the view.
            view.setOnHoverListener(value == 0 ? null : (v, e) -> {
                int action = e.getActionMasked();
                if (activity.active && activity.generations.containsKey(id) && (action == android.view.MotionEvent.ACTION_HOVER_ENTER ||
                    action == android.view.MotionEvent.ACTION_HOVER_EXIT)) {
                    activity.nativeHover(id, activity.generations.get(id), action == android.view.MotionEvent.ACTION_HOVER_ENTER ? 1 : 0);
                }
                return false;
            });
            return;
        }
        if (code == 23) {
            // A screen under the top is hidden, after a push's slide it stays under.
            activeScreens.put(id, value != 0);
            if (value != 0) {
                view.setVisibility(View.VISIBLE);
                if (shownScreens.add(id)) {
                    // Placed under its parent after this commit: the slide starts on the next frame.
                    view.post(() -> {
                        ViewGroup parent = (ViewGroup)view.getParent();
                        boolean over = false;
                        for (int i = 0; parent != null && i < parent.getChildCount(); i++) {
                            View other = parent.getChildAt(i);
                            if (other != view && other.getVisibility() == View.VISIBLE && shownScreens.contains(activity.idOf(other))) over = true;
                        }
                        if (!over) return;
                        view.setTranslationX(activity.root.getWidth());
                        view.animate().translationX(0).setDuration(kSlide).start();
                    });
                }
            } else if (shownScreens.contains(id)) {
                view.postDelayed(() -> { if (!activeScreens.getOrDefault(id, false)) view.setVisibility(View.GONE); }, kSlide);
            } else view.setVisibility(View.GONE);
            return;
        }
        if (code == 3) { if (value != 0) view.requestFocus(); else view.clearFocus(); }
        else if (code == 50 || code == 51 || (code == 8 && hasGradient(id))) {
            boolean had = hasGradient(id);
            int[] g = gradients.computeIfAbsent(id, k -> new int[] {0, 180});
            if (code == 8) backgrounds.put(id, value); else if (code == 50) g[0] = value; else g[1] = value;
            if (hasGradient(id)) {
                stopFade(id);
                GradientDrawable paint = paintOf(id, view);
                // GradientDrawable turns in steps of 45 degrees: the nearest.
                GradientDrawable.Orientation[] ways = {GradientDrawable.Orientation.BOTTOM_TOP, GradientDrawable.Orientation.BL_TR,
                    GradientDrawable.Orientation.LEFT_RIGHT, GradientDrawable.Orientation.TL_BR, GradientDrawable.Orientation.TOP_BOTTOM,
                    GradientDrawable.Orientation.TR_BL, GradientDrawable.Orientation.RIGHT_LEFT, GradientDrawable.Orientation.BR_TL};
                paint.setOrientation(ways[Math.floorMod(Math.round(g[1] / 45f), 8)]);
                int from = backgrounds.getOrDefault(id, 0);
                paint.setColors(new int[] {from == 0 ? 0 : argb(from), argb(g[0])});
            } else if (had) {
                // GradientDrawable keeps its brush's shader when the colors go, and it covers
                // the flat color: a new drawable, with the corners and border of the old one.
                float radius = paintOf(id, view).getCornerRadius();
                GradientDrawable paint = newPaint(id, view);
                paint.setCornerRadius(radius);
                applyBorder(id, view);
                paint.setColor(flatOf(id));
            }
        }
        else if (code == 52) {
            // Style.blur: Android cannot blur what is behind a view; a translucent material
            // stands in for it where the element has no background of its own.
            if (value > 0) blurs.add(id); else blurs.remove(id);
            if (!hasGradient(id) && backgrounds.getOrDefault(id, 0) == 0) { stopFade(id); paintOf(id, view).setColor(flatOf(id)); }
        }
        else if (code == 8) {
            backgrounds.put(id, value);
            GradientDrawable paint = paintOf(id, view);
            int to = flatOf(id);
            stopFade(id);
            int[] motion = motionOf(id, view);
            android.content.res.ColorStateList from = paint.getColor();
            if (motion == null || from == null) paint.setColor(to);
            else {
                android.animation.ValueAnimator fade = android.animation.ValueAnimator.ofArgb(from.getDefaultColor(), to);
                fade.setDuration(motion[0]);
                fade.setInterpolator(interpolator(motion[1]));
                fade.addUpdateListener(a -> paint.setColor((int)a.getAnimatedValue()));
                fades.put(id, fade);
                fade.start();
            }
        }
        else if (code == 10 || code == 11) {
            int[] font = fonts.computeIfAbsent(id, k -> new int[] {0, 0});
            font[code - 10] = value;
            applyFont(id, view);
        } else if (code == 12 || code == 13) {
            int[] border = borders.computeIfAbsent(id, k -> new int[] {0, 0});
            border[code - 12] = value;
            applyBorder(id, view);
        } else if (code == 14) paintOf(id, view).setCornerRadius(value * d);
        // Elevation casts the platform's shadow from the outline of the view's background.
        else if (code == 46) view.setElevation(value * d);
        else if (code == 47 && view instanceof ImageView)
            ((ImageView)view).setScaleType(value != 0 ? ImageView.ScaleType.CENTER_CROP : ImageView.ScaleType.FIT_CENTER);
        else if ((code == 92 || code == 93) && view instanceof ImageView) activity.style.imageColor(id, (ImageView)view, code, value);
        else if (code == 48 && view instanceof ImageView) {
            if (value != 0) pixelated.add(view); else pixelated.remove(view);
            filterImage((ImageView)view);
        }
        else if (code == 15) {
            android.view.ViewPropertyAnimator animator = animatorOf(id, view);
            if (animator == null) view.setAlpha(value / 100f);
            else animator.alpha(value / 100f).start();
        }
        else if (code >= 35 && code <= 38) {
            transforms.computeIfAbsent(id, k -> new int[] {0, 0, 100, 0})[code - 35] = value;
            applyTransform(id, view);
        }
        else if (code == 39 || code == 40) motions.computeIfAbsent(id, k -> new int[] {0, 0})[code - 39] = value;
        else if (code == 20 || code == 21) applyStatusBar(code, value);
        else if (code == 22 && view instanceof ScrollView) refresh(id, (ScrollView)view, value != 0);
        else if (code == 18 && view instanceof Switch) {
            activity.applying = true; ((Switch)view).setChecked(value != 0); activity.applying = false;
        } else if (code == 19) view.setVisibility(value != 0 ? View.VISIBLE : View.INVISIBLE);
    }

    // Android's framework has no pull to refresh view (SwipeRefreshLayout is androidx): a
    // downward drag past 64 dp at the top of the scroll asks once per gesture; the indicator
    // overlaps the top of the content, as SwipeRefreshLayout's does.
    private void refresh(int id, ScrollView scroll, boolean on) {
        ProgressBar indicator = refreshers.get(id);
        if (indicator == null) {
            indicator = new ProgressBar(activity);
            indicator.setIndeterminate(true);
            indicator.setElevation(8 * activity.density());
            indicator.setVisibility(View.INVISIBLE);
            ((ViewGroup)scroll.getChildAt(0)).addView(indicator);
            refreshers.put(id, indicator);
            final float[] start = {0};
            final boolean[] armed = {false};
            listenTouch(id, scroll, (v, event) -> {
                int action = event.getActionMasked();
                if (action == android.view.MotionEvent.ACTION_DOWN) {
                    start[0] = event.getY();
                    armed[0] = scroll.getScrollY() == 0 && refreshers.get(id).getVisibility() != View.VISIBLE;
                } else if (action == android.view.MotionEvent.ACTION_MOVE && armed[0] && scroll.getScrollY() == 0
                           && event.getY() - start[0] > 64 * activity.density()) {
                    armed[0] = false;
                    if (activity.active && activity.generations.containsKey(id)) activity.nativeRefresh(id, activity.generations.get(id));
                }
                return false;
            });
        }
        indicator.setVisibility(on ? View.VISIBLE : View.INVISIBLE);
        layoutRefresh(id, scroll);
    }
    void layoutRefresh(int id, ScrollView scroll) {
        ProgressBar indicator = refreshers.get(id);
        if (indicator == null) return;
        int size = Math.round(40 * activity.density());
        int left = (scroll.getWidth() - size) / 2, top = Math.round(8 * activity.density());
        indicator.measure(View.MeasureSpec.makeMeasureSpec(size, View.MeasureSpec.EXACTLY),
                          View.MeasureSpec.makeMeasureSpec(size, View.MeasureSpec.EXACTLY));
        indicator.layout(left, top, left + size, top + size);
    }

    private void applyStatusBar(int code, int value) {
        if (Build.VERSION.SDK_INT < 30) return;
        WindowInsetsController bars = activity.getWindow().getInsetsController();
        if (bars == null) return;
        if (code == 20) {
            // BarLight: light content (light icons); BarDark: dark icons; BarDefault: leave it.
            if (value == 1) bars.setSystemBarsAppearance(0, WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS);
            else if (value == 2) bars.setSystemBarsAppearance(WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS,
                                                              WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS);
        } else if (value != 0) bars.hide(WindowInsets.Type.statusBars());
        else bars.show(WindowInsets.Type.statusBars());
    }

    // A file in the APK's assets, a file by its absolute path (or a file:// URL), or an http(s)
    // URL fetched off the UI thread.
    private void filterImage(ImageView view) {
        android.graphics.drawable.Drawable drawable = view.getDrawable();
        if (drawable != null) { drawable.setFilterBitmap(!pixelated.contains(view)); view.invalidate(); }
    }
    // The latest load of each image: an older one that ends later is not shown.
    private final HashMap<Integer, Object> loads = new HashMap<>();
    private void showImage(int id, ImageView view, Object load, Bitmap bitmap) {
        if (activity.nodes.get(id) != view || loads.get(id) != load) return;
        view.setImageBitmap(bitmap);
        filterImage(view);
        activity.style.imageLoaded(id, bitmap != null);
    }
    void loadImage(int id, ImageView view, String source) {
        view.setImageDrawable(null);
        final Object load = new Object();
        loads.put(id, load);
        if (source.isEmpty()) return;
        if (source.startsWith("/") || source.startsWith("file://")) {
            String path = source.startsWith("file://") ? source.substring(7) : source;
            new Thread(() -> {
                Bitmap bitmap = BitmapFactory.decodeFile(path);
                activity.runOnUiThread(() -> showImage(id, view, load, bitmap));
            }).start();
            return;
        }
        if (source.startsWith("http://") || source.startsWith("https://")) {
            new Thread(() -> {
                try (java.io.InputStream in = new java.net.URL(source).openStream()) {
                    Bitmap bitmap = BitmapFactory.decodeStream(in);
                    activity.runOnUiThread(() -> showImage(id, view, load, bitmap));
                } catch (Exception error) {
                    // A failed load leaves the view empty.
                    activity.runOnUiThread(() -> showImage(id, view, load, null));
                }
            }).start();
            return;
        }
        Bitmap bitmap = null;
        try (java.io.InputStream in = activity.getAssets().open(source)) {
            bitmap = BitmapFactory.decodeStream(in);
        } catch (Exception error) { /* a missing asset leaves the view empty */ }
        // Shown now, for this commit's layout; reported after the commit, as the web does.
        view.setImageBitmap(bitmap);
        filterImage(view);
        boolean loaded = bitmap != null;
        view.post(() -> { if (activity.nodes.get(id) == view && loads.get(id) == load) activity.style.imageLoaded(id, loaded); });
    }
}
