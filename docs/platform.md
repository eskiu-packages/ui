# The platform

The host reports the environment to the core; reading it through these functions
subscribes the block, so it renders again when the value changes.

## Insets and the keyboard

```eskiu
Insets insets = ui_insets();   // top, right, bottom, left, keyboard, in points
```

`Insets` holds the system bars and display cutouts on each side and the height of the
software keyboard over the bottom. By default the host puts the root inside the safe area
and above the keyboard, and the insets are only information. A focused field inside a
`Scroll` is scrolled into view when the keyboard comes up, or when another field takes the
focus under it (the web leaves this to the browser). An app that draws under the
bars sets the edge-to-edge policy in `ui_app_start` and pads itself:

```eskiu
void ui_app_start(int which) {
    ui_edge_policy = 1;
    ui_mount() {
        Insets insets = ui_insets();
        Column(Style{grow: 1, padding: insets.top, background: kit.page}) { ... }
    }
}
```

## The app

```eskiu
string version = ui_app_version();        // [app] version: "1.2.0"
string build = ui_app_build();            // [app] build: "12"
string api = ui_config("API_URL");        // [env] API_URL, or null
```

`ui_app_name()`, `ui_app_id()`, `ui_app_version()` and `ui_app_build()` are what ui.toml
and eskiu.toml say (native.md), compiled in by the ui tool. `ui_config(key)` reads the
`[env]` table, with `[env.release]` over it in `ui release` builds, so a backend's URL can
differ between development and the stores:

```toml
[env]
API_URL = "http://localhost:8080"

[env.release]
API_URL = "https://api.example.com"
```

A key set to `""` gives `""` (not null). These are not secrets: they are in the app's binary. Outside a ui build (the model tests)
the version is "0.1.0", the build "1", the name and id empty and every key null.

## Light and dark

```eskiu
bool dark = ui_color_scheme() == SchemeDark;
```

`ui_color_scheme()` is the system's appearance, `SchemeLight` or `SchemeDark`, and it changes
while the app runs (the activity is not recreated on Android). `<ui/kit>` has a light and a
dark theme: `kit_follow_system()` at the top of the root block sets `kit` to the one the
system asks for, and the root renders again when it changes.

```eskiu
void App() {
    kit_follow_system();
    StatusBar(kit.dark ? BarLight : BarDark, false);
    Column(Style{grow: 1, background: kit.page}) { ... }
}
```

## Accessibility

`ui_screen_reader()` is true while VoiceOver or TalkBack runs, `ui_reduce_motion()` when the
user asked for less motion (on Android, animations turned off), and `ui_font_scale()` is the
text size the user chose, in percent (100 by default). The web reports reduced motion from
its media query.

On the web `ui_screen_reader()` is always false: a page cannot tell whether a screen reader
runs (browsers do not expose it, on purpose). This is a platform limitation, not a setting to
check: an app gives every user the accessible version on the web (labels, roles, the delete
button `SwipeToDelete` shows with a screen reader on) or offers it in its settings, and keeps
`ui_screen_reader()` for what the phones and desktops add on top.

Text follows the system's text size by itself: font sizes are scaled on iOS (Dynamic Type),
Android (sizes in sp), Linux (GNOME's text scaling factor) and Windows (the text size
setting), and the layout runs again when the setting changes. macOS has no such setting; the
browser zooms the web. Give text room to grow: avoid fixed heights around it.

Every element has a role and states for screen readers through `Style`. An element's kind
gives it one already (a `Button` is a button, a `TextInput` a text field); `role` says what a
`Pressable` or a group is instead:

```eskiu
Pressable(Style{label: "Agree", role: RoleCheckbox, checked: agree.get() ? CheckOn : CheckOff},
    void() { agree.set(!agree.get()); }) { ... }
Row(Style{role: RoleTabList}) {
    Pressable(Style{label: "Inbox", role: RoleTab, selected: tab.get() == 0}, void() { tab.set(0); }) { ... }
}
```

The roles are `RoleButton`, `RoleLink`, `RoleHeader`, `RoleImage`, `RoleCheckbox`, `RoleRadio`,
`RoleRadioGroup`, `RoleSwitch`, `RoleTab`, `RoleTabList`, `RoleSlider`, `RoleProgress`,
`RoleMenu`, `RoleMenuItem`, `RoleList`, `RoleListItem`, `RoleAlert` and `RoleSearch`. The states
are `checked` (`CheckOff`, `CheckOn`, `CheckMixed`), `selected`, `expanded`
(`DisclosureCollapsed`, `DisclosureExpanded`), `value` (words: "3 of 5"), `value_min`,
`value_max` and `value_now` (a range), and `hint` (what using it does). The kit's components
set them: a `Checkbox` says whether it is checked, a `TabBar` which tab is selected, a
`Collapsible` whether it is open, a `ProgressBar` its percent. Each host maps them to its own
API (ARIA, UIAccessibility, AccessibilityNodeInfo, NSAccessibility, GTK's accessible states,
MSAA); docs/hosts.md lists what a platform cannot say.

`disabled: true` turns an element and everything inside it off: the platform shows and
announces it as unavailable, its controls take no input, and its handlers (presses, edits,
toggles, gestures, submits) are not called. An open `Modal` takes the keyboard on the web:
what is under it is inert, and focus goes into it and back.

## The platform and the language

`ui_platform()` is `PlatformIos`, `PlatformAndroid`, `PlatformWeb` (a build for the browser)
or `PlatformDesktop` (the native macOS, Linux and Windows hosts), known when the app is
compiled; `ui_platform_name()` spells it. `ui_locale()` is the
user's language as a BCP 47 tag (`"es-MX"`), and `ui_is_rtl()` says whether it is written
right to left. On iOS, Android, macOS, Linux and Windows the layout then mirrors: rows run
from the right, `justify` and `align` start and end mirror, and so do grids; `left`, `right` and the sides' padding and
margin stay where they are, as in CSS (docs/hosts.md has the details).

## Translations

The app's texts go in `locales/`, a JSON file for each language, named by its tag. Groups can
be nested, and a text that counts has a form for each plural of its language:

```json
{
  "home": { "title": "Tasks", "hello": "Hello, {name}" },
  "tasks": { "zero": "Nothing to do", "one": "{count} task", "other": "{count} tasks" }
}
```

```eskiu
Text(tr("home.title"));
Text(tr("home.hello", "name", user));
Text(tr_count("tasks", left));
```

- The language is the one nearest to the user's: `es.json` serves `es-MX`. Without one, the
  default language's file, which is `en.json` unless `ui.toml` says another
  (`[app] language = "es"`). `ui_language()` is the one in use.
- The plural forms are Unicode's: `one` and `other` in English, `one`, `few`, `many` and `other`
  in Polish, only `other` in Japanese. `other` is always there; `zero` is for 0 in any language,
  if given. `ui_plural(tag, n)` tells the form for texts that come from a server.
- `{count}` is the plain number. Give your own to write it another way:
  `tr_count("files", n, "count", "1,500")`.
- The files are compiled in, so there is nothing to load. The build stops at a file that is not
  right, and says which texts a translation lacks (they show in the default language) or has a
  `{name}` of its own. `ui serve` follows their changes.
- `ui_use_language("es")` shows the app in another language than the system's; keep the choice
  with `ui_storage_set` and call it in `ui_app_start`. `ui_language_count()` and
  `ui_language_at(i)` list them. The layout's direction stays the system's.
- iOS, macOS and Android 13 are told the languages, and offer them for the app in the system's
  settings.

A text with values lives until the end of the frame, as `textf`'s: give it to an element, or
copy it.

## The window

`ui_wide()` is true when the window is at least `kUiWideWidth` (768) points wide: a tablet,
or a browser on a computer. Choose the layout by it rather than by the platform, since the
web also runs on phones and a tablet is wide: a sidebar and denser text when wide, tabs at
the bottom when not. Reading it subscribes, so a resize across the line renders the reader
again. The kit follows it in `kit_follow_system` (see components.md).

`ui_window()` gives the window's `width` and `height` in points and its `scale` (pixels per
point, times 100: 300 on a 3x phone). A layout that changes with the size reads it:

```eskiu
bool wide = ui_window().width >= 700;
```

## Memory and heat

`ui_memory_footprint()` is the memory the app's process uses, in bytes: the footprint the
system counts against the app on iOS and macOS, the resident set on Android and Linux, the
private bytes on Windows, the WebAssembly heap on the web. It is cheap enough to read each
frame, for a debug overlay or a cache that trims itself.

`ui_thermal_state()` says how hot the device runs: `UI_THERMAL_NOMINAL`, `UI_THERMAL_FAIR`,
`UI_THERMAL_SERIOUS` (the system slows the device down) or `UI_THERMAL_CRITICAL`. It comes
from iOS and macOS's thermal state and Android's thermal status (Android 10 or later); Linux,
Windows and the web do not say, so it stays nominal there. A game reads it every few seconds
and does less when it rises:

```eskiu
int fps = ui_thermal_state() >= UI_THERMAL_SERIOUS ? 30 : 60;
```

## Foreground

`ui_is_active()` is false while the app is in the background on iOS and Android. A web page
is always active.

`use_app_state(handler)` calls `handler(active)` each time that changes while the scope is
mounted, to pause audio or a game loop when the app leaves the foreground and resume it when it
comes back:

```eskiu
use_app_state(void(bool active) {
    if (active) { music.resume(); } else { music.pause(); }
});
```

## The status bar

```eskiu
StatusBar(BarLight, false);
```

The content style (`BarDefault`, `BarLight` for light content on a dark background,
`BarDark`) and whether the bar shows. The last `StatusBar` rendered wins; it has no view and
does nothing on the web.

## Back

```eskiu
use_back(bool() {
    if (!editing.get()) { return false; }
    editing.set(false);
    return true;
});
```

Android's back button (and gesture) first asks the newest open `Modal` to close, then calls
the back handlers from the newest registered; a handler returns true when it handled the
press. When none did, the platform goes back (the activity finishes). On the web, Escape
closes the newest modal.

## Links

A `Navigator` turns links into routes ([navigation](navigation.md)).

`ui_open_url(url)` opens a URL with the platform: the browser, or the app that handles it.
`ui_open_settings()` opens the app's page in the system settings on iOS and Android, where
the user can grant a permission they denied for good; on the web and the desktop it does
nothing.
`ui_link()` is the link the app was opened with or was last sent, or null: a deep link on
iOS and Android, the page's URL on the web (reported again when its hash changes).
`use_link_handler(handler)` sees each link first, and returns true for one that is not a
screen, like the way back from a payment: neither `ui_link` nor the `Navigator` get it.

## Alerts

```eskiu
Alert("Delete task?", "This cannot be undone.", "Cancel\nDelete", void(int choice) {
    if (choice == 1) { remove_task(id); }
});
```

A native alert (`UIAlertController`, `AlertDialog`, a `<dialog>` on the web). The handler
gets the index of the button pressed, or -1 when the alert was dismissed without one. Alerts
are commands: they reach the host with the next commit.

## System actions

| Call | What it does |
|---|---|
| `ui_keyboard_dismiss()` | Hides the software keyboard; the focused field loses focus. |
| `ui_share(text, url)` | The system's share sheet with the text and an optional URL (`null`: none). The web uses `navigator.share`, or copies the text where there is none. Linux, which has no share sheet, asks whether to copy it or send it by email (the desktop portal's Email); Windows copies it. |
| `ui_clipboard_set(text)` | Puts text in the clipboard. |
| `ui_clipboard_get(fn(string)->void)` | What the clipboard holds (`""` for nothing), as an event. |
| `ui_haptic(Haptic)` | A touch of feedback: `HapticSelection`, `HapticLight`, `HapticMedium`, `HapticHeavy`, `HapticSuccess`, `HapticWarning`, `HapticError`. A short vibration on the web, where the device has one; a Mac's trackpad; nothing on Linux and Windows, which have no haptics API. |
| `ui_announce(text)` | Reads the text aloud with the screen reader, if one runs (a live region on the web). |

Like alerts, these are commands: they reach the host with the next commit.

```eskiu
Button("Copy link") {
    ui_clipboard_set(link);
    ui_haptic(HapticSuccess);
    ui_announce("Link copied");
}
```

## The network

```eskiu
*Signal<int> status = use_signal<int>(0);
Button("Refresh") {
    ui_fetch(FetchRequest{url: "https://api.example.com/today", headers: "Accept: application/json"},
        void(FetchResult r) {
            if (r.status == 0) { println(r.error); return; }
            status.set(r.status);
            JsonValue* doc = json_parse(r.body);   // <json>
            ...
        });
}
```

`ui_fetch(request, on_done)` sends a request through the platform: `NSURLSession` on iOS and macOS,
`HttpURLConnection` on Android, libcurl on Linux, WinHTTP on Windows, the browser's `fetch` on the
web. TLS, proxies and certificates are the system's. A `FetchRequest` has:

| Field | |
|---|---|
| `url`, `headers` | the headers one per line, `"Name: value"` |
| `method` | null: `GET`, or `POST` when there is something to send |
| `body` | a text to send |
| `data`, `length` | bytes to send, copied |
| `form` | a `List<FormPart>` to send as `multipart/form-data` |
| `timeout_ms` | 0 for the platform's |
| `save_to` | a file for the body of a `2xx` answer, written whole or not at all (not on the web) |

The handler runs on the UI thread with a `FetchResult`, borrowed for the call: `status` (0 when the
request failed, with `error` saying why), `headers`, and the body as text in `body` and as `length`
bytes in `data`. Read `data` for a body that is not text.

```eskiu
List<FormPart> form;
form.push(FormPart{name: "title", value: title});
form.push(FormPart{name: "photo", file: path, type: "image/jpeg"});
int upload = ui_fetch(FetchRequest{url: "https://api.example.com/photos", form: &form}, on_sent);
form.free();
ui_on_fetch_progress(upload, void(FetchProgress p) {
    if (p.to_send > 0) { percent.set((int)(p.sent * 100 / p.to_send)); }
});
```

A `FormPart` is a field (`value`) or a file: a path in `file` (not on the web), or bytes in `data`.
The whole form is put together in memory. `ui_on_fetch_progress(request, handler)` tells what was
sent and received, about every hundredth of the way; a total of 0 is one the server did not give.
`ui_fetch_cancel(request)` stops a request, and its handlers never run.

Android apps get the `INTERNET` permission, and builds allow plain HTTP for development
(`usesCleartextTraffic`); iOS allows plain HTTP to the local network. On the web, a request
to another origin needs that server's CORS headers, and one whose progress is asked for also needs
them for its preflight.

### Data for a block

```eskiu
void Forecast(string city) {
    *Fetched day = use_fetch(FetchRequest{url: textf("https://api.example.com/%s", city)});
    if (day.body == null && day.loading) { ActivityIndicator(Style{}, true); return; }
    if (day.body == null) {
        Text(day.error);
        Button("Try again") { day.reload(); }
        return;
    }
    Text(day.body);
}
```

`use_fetch(request)` sends a request when the block mounts, and again when its URL, method, headers or
body change; a null `url` sends nothing. The block renders again with the answer, and its unmount
stops the request. `Fetched` has `loading`, `ok`, `status`, `body`, `data`, `length`, `headers` and
`error` (`"HTTP 404"` for an answer that is not `2xx`). `reload()` asks again: what there is stays
until the next good answer, so a list can be shown while it refreshes.

### WebSockets

`use_socket(request, on_message)` keeps a connection open while the block is mounted, for a chat, a
match or prices that change:

```eskiu
*Socket chat = use_socket(SocketRequest{url: "wss://example.com/chat"}, void(SocketMessage m) {
    if (m.kind == SocketText) { add_message(m.text); }
});
if (!chat.open) { Text(chat.error == null ? "Connecting" : "No connection, trying again"); }
Button("Send", void() { Socket_send(chat, "hello"); });
```

`on_message` gets every `SocketMessage`: `SocketOpened`, `SocketText` (in `text`), `SocketData`
(`length` bytes in `data`) and `SocketClosed`, with its `code` (1000 a normal end, 1006 a connection
lost or never made) and the reason in `text`. A connection that ends is made again after 1 second,
then 2, 4 and up to 30; the block renders again when it opens or closes. Another URL, `protocols` or
`headers` close it and open the new one, and a null URL has none.

Outside a block, `ui_socket(request, on_message)` opens one and returns its number, for
`ui_socket_send`, `ui_socket_send_bytes` and `ui_socket_close`. It does not connect again by itself,
and what is sent before it opens waits for it. A closed socket's handler does not run again.

- A message has up to 64 MB. Pings are answered by the host.
- `headers` do not reach the server from a web page, which browsers do not allow: send a token in
  the first message or in the URL.
- `ws://` follows the same rules as `http://`: iOS refuses it except on the local network. Use
  `wss://`.
- The system closes connections while an app is in the background; `use_socket` makes a new one.

A server in Eskiu answers with the standard library's `<websocket>`, from Eskiu 0.19.

### Cached files

```eskiu
string atlas = use_cached_file("https://cdn.example.com/battle/atlas.webp");
if (atlas != null) { Image(Style{width: 128, height: 128, pixelated: true}, atlas); }
```

`use_cached_file(url)` is the path of `url` in the app's cache: null while it downloads the
first time (the block renders again when it is there) and right away after that, also in
later launches. `ui_cached_file(url, on_done)` does the same with a handler (run before it
returns when the file is there; null when the download failed or the app stopped first), and
two asks for one URL share its download. The files live in the data directory's `ui-cache/`,
named by a hash of the URL and its file name. The web has no files: both give null there,
where the browser's own cache serves the URL.

## Modals

```eskiu
Modal(open.get(), void() { open.set(false); }) {
    Column(Style{grow: 1, padding: 24, background: kit.surface}) { ... }
}
```

While `visible`, the block is drawn on a layer over the whole window. Back on Android and
Escape on the web and a tap on the backdrop call `on_request_close`; the app decides whether
it closes. `Overlay` is the same layer with no dim, for menus and popovers.

## Lifecycle

A host calls `ui_start(which)` when the app starts: it creates the runtime, calls the app's
`ui_app_start(which)` and renders the first frame. `ui_stop()` unmounts the tree, shuts the
runtime down and calls `ui_app_stop()`, where the app frees its model. Events that arrive
after the stop are ignored.

The splash (ui.toml `[splash]`, see native.md) stays over the app until its first frame.
`ui_splash_hold()`, called from `ui_app_start`, keeps it up after that, while fonts load or
saved state is read, until `ui_splash_hide()`:

```c
void ui_app_start(int which) {
    ui_splash_hold();
    load_state(void() { ui_splash_hide(); });
    ui_mount() { App(); }
}
```

## Errors

`ui_on_error(fn(UiError)->void)` is told every error the runtime catches: in a render, a
handler, an effect or a cleanup. Without it they go to stderr, the console on the web, and
the log on iOS and Android. `ui_set_fallback(fn(UiError)->void)` replaces what the root shows
when a render throws outside any `ErrorBoundary`. Both are set in `ui_app_start`, before
`ui_mount`. See [Errors](state.md#errors).

## Native code

`use_native_event(channel, handler)` receives what native code posts on a channel;
`NativeView(style, type, on_event)` draws a view the app registered with a host. Eskiu calls
native modules through `extern` functions. See [native code](native.md).

## Gamepads and the focus

`use_gamepad()` gives the gamepad used last. Its fields are the current ones, so read them in a
`use_frame`; moving a stick does not render anything:

```eskiu
*Gamepad pad = use_gamepad();
use_frame(true, void(Tick t) {
    if (pad.was_pressed(PadSouth)) { jump(); }
    move(pad.left_x, pad.left_y);
    pad.end_frame();
});
```

Buttons are named by their place: `PadSouth` is A on Xbox, the cross on PlayStation and B on
Nintendo. `pad.kind` says which symbols to draw. `use_gamepad_button(void(int button, bool down)
{ ... })` calls back on each change, for what is not a game loop (L1 and R1 to change tabs), and
`use_input_kind()` says what the person used last, to show the right hints. When a pad leaves, or the
app goes to the background, everything it held is released.

`use_focus_navigation(true)` lets the person use the whole app without touching it, with a pad or a
keyboard:

| Input | Does |
|---|---|
| d-pad, left stick, arrows | moves the focus to the closest element that way, and scrolls to show it |
| `PadSouth`, Return | what a touch does; held for half a second, a long press; on a field, starts typing |
| `PadEast`, Escape | back: closes the newest modal, else `use_back` (typing in a field, leaves it first) |
| left and right on a slider | changes it by 5% of its range |

The focus goes into a modal and comes back to what opened it, and each screen remembers its own. The
ring shows only with a pad or a keyboard. While the navigation is on, the app does not see the d-pad,
`PadSouth` and `PadEast`; pass `false` to suspend it, as during play, and it sees them all.

```eskiu
use_focus_navigation(!playing.get());
ui_focus_next(FocusOptions{initial: true});
ButtonWith(Style{test_id: "play"}, "Play") { playing.set(true); }
FocusGroup(Style{gap: 8}, false) { Tabs(); }     // comes back to the tab it left from
```

`ui_focus_next` also skips an element or names its neighbors by `test_id`, `ui_on_focus` tells an
element it has the focus, `ui_focus("play")` moves it, and `ui_focus_ring(FocusRing{...})` sets how
it looks. What differs by platform is in [Hosts](hosts.md#the-focus-navigation).
