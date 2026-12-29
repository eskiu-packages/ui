package org.eskiu.ui;

import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.view.View;

// The core's commands: alerts, URLs, the keyboard, sharing, the clipboard, haptics,
// announcements, fetches and the splash.
final class UiCommands {
    private final UiActivity activity;
    private final UiFetch fetches;
    private final UiSockets sockets;
    UiCommands(UiActivity activity) { this.activity = activity; fetches = new UiFetch(activity); sockets = new UiSockets(activity); }

    // The alert on screen and how to answer it (also used by the conformance run).
    AlertDialog shownAlert;
    java.util.function.IntConsumer answerAlert;

    // Commands: 1 an alert (title, message, buttons; up to three, as Android shows them),
    // 2 open a URL.
    void command(int request, int command, String[] strings) {
        UiActivity a = activity;
        if (command == 15 && strings.length >= 3) { a.scrolls.want(Integer.parseInt(strings[0]), Integer.parseInt(strings[1]), strings[2].equals("1")); return; }
        if (command == 17 && strings.length >= 3) {
            View field = a.nodes.get(Integer.parseInt(strings[0]));
            if (field instanceof UiField) ((UiField)field).select(Integer.parseInt(strings[1]), Integer.parseInt(strings[2]));
            return;
        }
        if (command == 14 && strings.length >= 2) { a.pads.reveal(Integer.parseInt(strings[0]), Integer.parseInt(strings[1])); return; }
        if (command == 13) { a.access.setWords(strings); return; }
        if (command == 11 && strings.length >= 1) {
            if (strings[0].equals("1")) a.splashHeld = a.splash != null;
            else a.hideSplash();
            return;
        }
        if (command == 1 && strings.length >= 2) {
            final boolean[] answered = {false};
            java.util.function.IntConsumer answer = index -> {
                if (answered[0]) return;
                answered[0] = true;
                shownAlert = null; answerAlert = null;
                a.nativeAlert(request, index);
            };
            AlertDialog.Builder builder = new AlertDialog.Builder(a).setTitle(strings[0]).setMessage(strings[1]);
            int buttons = Math.min(3, strings.length - 2);
            if (buttons >= 1) builder.setPositiveButton(strings[2 + buttons - 1], (d, w) -> answer.accept(buttons - 1));
            if (buttons >= 2) builder.setNegativeButton(strings[2], (d, w) -> answer.accept(0));
            if (buttons == 3) builder.setNeutralButton(strings[3], (d, w) -> answer.accept(1));
            builder.setOnCancelListener(d -> answer.accept(-1));
            shownAlert = builder.show();
            answerAlert = answer;
        } else if (command == 2 && strings.length >= 1) {
            // ui_open_settings: the app's page in the system settings.
            Intent intent = strings[0].equals("app-settings:")
                ? new Intent(android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + a.getPackageName()))
                : new Intent(Intent.ACTION_VIEW, Uri.parse(strings[0]));
            try { a.startActivity(intent); }
            catch (Exception error) { /* no app handles it */ }
        } else if (command == 4) {
            View focused = a.getCurrentFocus();
            android.view.inputmethod.InputMethodManager input =
                (android.view.inputmethod.InputMethodManager)a.getSystemService(UiActivity.INPUT_METHOD_SERVICE);
            if (input != null) input.hideSoftInputFromWindow(a.root.getWindowToken(), 0);
            if (focused != null) focused.clearFocus();
        } else if (command == 5 && strings.length >= 2) {
            String text = strings[1].isEmpty() ? strings[0] : (strings[0].isEmpty() ? strings[1] : strings[0] + "\n" + strings[1]);
            Intent send = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text);
            try { a.startActivity(Intent.createChooser(send, null)); } catch (Exception error) { /* nothing shares */ }
        } else if (command == 6 && strings.length >= 1) {
            android.content.ClipboardManager clipboard = (android.content.ClipboardManager)a.getSystemService(UiActivity.CLIPBOARD_SERVICE);
            if (clipboard != null) clipboard.setPrimaryClip(android.content.ClipData.newPlainText("text", strings[0]));
        } else if (command == 7) {
            android.content.ClipboardManager clipboard = (android.content.ClipboardManager)a.getSystemService(UiActivity.CLIPBOARD_SERVICE);
            CharSequence text = null;
            if (clipboard != null && clipboard.getPrimaryClip() != null && clipboard.getPrimaryClip().getItemCount() > 0) {
                text = clipboard.getPrimaryClip().getItemAt(0).coerceToText(a);
            }
            a.nativeAnswer(request, text == null ? "" : text.toString());
        } else if (command == 8 && strings.length >= 1) {
            // Selection, light, medium, heavy, success, warning, error.
            int[] feedback = {android.view.HapticFeedbackConstants.CLOCK_TICK, android.view.HapticFeedbackConstants.VIRTUAL_KEY,
                android.view.HapticFeedbackConstants.KEYBOARD_TAP, android.view.HapticFeedbackConstants.LONG_PRESS,
                Build.VERSION.SDK_INT >= 30 ? android.view.HapticFeedbackConstants.CONFIRM : android.view.HapticFeedbackConstants.VIRTUAL_KEY,
                Build.VERSION.SDK_INT >= 30 ? android.view.HapticFeedbackConstants.REJECT : android.view.HapticFeedbackConstants.LONG_PRESS,
                Build.VERSION.SDK_INT >= 30 ? android.view.HapticFeedbackConstants.REJECT : android.view.HapticFeedbackConstants.LONG_PRESS};
            int kind = Math.max(0, Math.min(6, Integer.parseInt(strings[0])));
            a.root.performHapticFeedback(feedback[kind]);
        } else if (command == 9 && strings.length >= 1) {
            a.root.announceForAccessibility(strings[0]);
        } else if (command == 10 && strings.length >= 6) {
            fetches.start(request, strings);
        } else if (command == 16 && strings.length >= 1) {
            fetches.about(request, strings[0]);
        } else if (command == 18 && strings.length >= 1) {
            sockets.command(request, strings);
        }
    }
}
