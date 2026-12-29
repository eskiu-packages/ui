# Changelog

All notable changes to ui are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Translations: `tr` and `tr_count` over `locales/LANGUAGE.json`, checked and compiled in by the
  tool, with each language's plural forms. `ui_language`, `ui_use_language`, `ui_plural`.
- `use_link_handler`: a link the app is sent, before `ui_link` and the `Navigator` see it.
- `use_socket` and `ui_socket`: WebSockets on every host, with connecting again.
- `ui_enter` and `ui_exit`: elements that come in and go out with a `Motion` (opacity, move, scale,
  turn), on every host.
- `ui_on_pinch` (two fingers that pinch or turn, a trackpad's pinch, Ctrl with the wheel) and
  `ui_on_double_tap`, on every host, with `pinch` and `double_tap` in `ui agent` and the UI tests.
- `ui.toml`: `[android] boot_receivers`, broadcast receivers that run when the device starts.
- Gamepads: `use_gamepad` (sticks, triggers and buttons for a `use_frame`), `use_gamepad_button`,
  and `use_input_kind` (touch, pointer, keyboard or gamepad, the last one used). On iOS, macOS,
  Android, Windows (XInput), Linux and the web.
- `use_focus_navigation`: the whole app by d-pad, left stick or arrow keys, on every host.
  `ui_focus_next`, `ui_on_focus`, `ui_focus`, `FocusGroup` and `ui_focus_ring` shape it. An app that
  does not call it works as before.
- `ScrollWith` and `ScrollOptions`: horizontal scrolls, paging, stops at each item (`snap`) and
  `hide_indicator`, on every host and in right to left languages.
- `ui_on_scroll`: where a scroll or a list is (`ScrollPosition`: offset, viewport and content).
- `ui_scroll_to` and `ui_scroll_to_end`: move a scroll or a list by its `test_id`.
- Lists whose rows have their content's height: `FlatList` and `SectionList` with a height of 0, and
  `FlatListWith` and `ListOptions` with an estimate, `columns` and a `gap`.
- `ui_on_end_reached` to load more, and `ui_scroll_to_item`.
- `RichText`, `Span`, `SpanWith`, `Link` and `ui_on_link`: a text of several styles with links.
- `Style.underline`, `strikethrough`, `letter_spacing` and `selectable` for a Text.
- `ui_fetch`: bytes both ways (`data`, `length`), forms (`FormPart`), `ui_on_fetch_progress` and
  `ui_fetch_cancel`, on every host.
- `Input.max_length`, `read_only` and `placeholder_color`; `ui_on_selection`, `ui_select_text` and
  `ui_select_all` for a TextInput's selection.
- `use_fetch`: a request for a block, with `loading`, `error` and `reload()`.
- `ui.toml` `[app] links`: https links to these hosts open the app on iOS and Android
  ([navigation](docs/navigation.md#https-links)).
- `ui.toml` `[ios.entitlements]`.
- `ui.toml` `[android.window]`: the size the app opens at, and the smallest, where it is a window
  (Meta Quest's panels, a desktop mode).
- `ui run`, `ui serve` and the IDEs' Debug build the app with debug information when the compiler has
  `-g` (Eskiu 0.19): breakpoints and backtraces in `.esk` files.
- `ui agent` and `ui test`: `link` presses a link of a RichText.
- `ui agent` and `ui test`: `pad` (a simulated gamepad), `focus` and `expect ID focused`.

### Changed

- A `test_id` is kept in release builds too: `ui_focus` and `FocusOptions` name elements by it.
- `ui_dispatch_scroll` takes the content's length too, and a host moves scrolls (props 98 to 100 and
  command 15, [protocol](docs/protocol.md)).
- `ui test` and `ui agent` take `--locale` on macOS, Linux and Windows too.
- `ui_fetch` with something to send and no `method` is a `POST`.
- `ui_dispatch_fetch` takes the body's length, and a host asks for the bytes a request sends
  ([protocol](docs/protocol.md)).
- A host defines `ui_host_frame_of` ([hosts](docs/hosts.md#writing-a-host)).
- `ui test`: after `clock real`, an `expect` that does not hold is asked again for up to 2 seconds.
- A driver's `tap` counts as a touch for `use_input_kind`.

### Fixed

- Windows: drags and long presses on an `Image` or a `Text` reach their handlers.
- Windows: the shadow of a view with round corners was cut square at the corners.
- `UI_DEV=1 ui build windows` from macOS: the reload DLL failed to link (`_Unwind_Resume` defined twice).
- The cursor of a TextInput stays where it was when the app changes the text, instead of going to the end (or to
  the start on Windows).
- macOS: a multiline field draws its background. Linux: a multiline field has a placeholder, and a field's
  placeholder no longer takes the text's color.
- A `.uitest` file takes `submit`, `drag`, `long_press` and `hover`, as `ui agent` does.
- `ui` builds a host again when a file the hosts share changes (`hosts/*.h`, `hosts/*.inc`).
- On Linux, announcing a text could crash the app when GTK's accessibility backend is not AT-SPI.
- Two hosts of one project on the same machine (`ui agent macos` and `ui agent linux`) had the same
  driver port, so one answered for the other.
- `layout` and `expect ID hidden` said that rows a scroll cuts off show, on macOS 27 and Android;
  on Linux they were behind a scroll made just before.
- On macOS the views of removed elements were never freed: an app that kept making elements used more and more
  memory. Typing in a multiline field of a screen that was sliding out could use freed memory.
- On macOS an app closed at its first text when the system's language is written right to left.
- On Linux the first `layout` after the start could say that nothing shows.

## [0.9.0] - 2026-12-25

### Added

- `Style.hue` (degrees) and `Style.saturation` (percent, 100 as it is) recolor an `Image`: one
  sprite or icon in several colors, keeping how light each color is. The same matrix over the
  image's sRGB channels on every host (iOS, Android, macOS, Windows, Linux, web).

- On Windows, views over a native view (a scene, a camera, a video) compose with it: a text
  without a background, a picture's clear parts, round corners, shadows and translucent colors
  show the native view, where a rectangle of the window's color covered it. A click on a clear
  part reaches the native view. Elements over others and over a gradient compose the same way.

### Changed

- `ui serve` does not look inside folders named `build`, at any depth of `src`, `native`, `hosts`
  and `assets`: what a native library or a tool writes there no longer starts a build.

### Fixed

- `ui agent HOST --stop` right after an edit left the build that `ui serve` had started: it
  could finish over the next session's build, and the next `ui agent` waited two minutes for an
  app that was not the current one.
- `ui agent ios`: screenshots work on a folding iPhone's simulator, which has two displays.
- iOS: a `Slider` with no width closed the app where nothing limited it, such as in an absolute
  box on the first frame, before the window has its size. It is 160 points wide there, as on macOS.
- `ui agent web` in two projects at once: each has its own browser. The second one took its
  screenshots from the first one's page.
- Web apps on Windows, macOS and Linux: a link opens outside the app only with `http`, `https`,
  `mailto` or `tel`. The page, or another site in an iframe, could open any scheme the system
  has a handler for, on Windows a program through `file:`.
- Web apps on Windows: a window closed before the WebView2 runtime starts no longer crashes the
  program, the page gets the keyboard back when its window does, and a large file asked for
  whole is read as it is sent, not all into memory.
- On Windows a font file of the app loads with a family name over 31 characters, and two files
  of one family (its weights) are two fonts; they fell back to the system's.
- `<ui/webapp>` on macOS: a page of another site in an `<iframe>` could call the program's
  commands.
- `<ui/webapp>`: a window whose page asked `onCloseRequested` closes again after it goes to
  another page or reloads; a title the program sets stays on macOS.
- Asset updates on the web and in the webview hosts: a new version of the app starts from the
  assets it ships, also when it was updated before; the old bundle's files were still served.
- `ui run macos --webview` and `linux --webview`: opening a URL works, and on macOS a file
  input and `confirm` too.
- A modal with an opacity of its own that fades in stays at it (iOS showed it opaque; macOS and
  the web jumped), and one without a background keeps its dim when it loses its blur or its
  gradient (iOS, macOS).
- iOS: a multiline `Input` with a radius and a shadow keeps its scrolled text inside.
- An element whose shape changes in place (a FlatList where a Scroll was, a NativeView of
  another type, a scroll that loses its RefreshControl) is made again: it freed its
  rows twice, or missed the props that had not changed.
- State staged by a render that throws (`ui_on_long_press` and the like) no longer goes to the
  first element of the ErrorBoundary's fallback.
- `ui_shutdown` frees the texts made with `textf` since the last frame.
- `focused: 1` on an input that is mounted with it focuses it on iOS, macOS, Linux and the web;
  it was focused before it was in the window, which does nothing.
- Android: a prop that goes away gives back what the widget had: padding, a Button's own font
  size and weight, a modal's dim, a role's importance. A radius after `clip`, a slider's value
  given before its range and a `line_height` with another font size are right in any order.
- Android: an image that loads late no longer replaces a newer one; a screen sliding out takes
  no taps; a pan listener and pull to refresh work on the same scroll; two permission requests
  at once are both answered.
- iOS: a pan listener that goes away leaves a scroll scrolling; `clip` off leaves it clipping; a
  Button given only a weight keeps its size.
- iOS and macOS: an image removed while it loads no longer stops the app; an older one that
  ends later is not shown; a modal's dim and a border's color return to their default.
- macOS: a value set without a transition ends the animation still running, which hid it.
- Linux: a modal whose background goes away dims the app again.
- Web: a multiline input keeps its font and its listeners; an element that loses `grow` keeps
  its size; `clip`, `radius` and `max_lines` no longer undo each other's clipping; a pan
  listener that goes away and comes back reports each drag once; an absolute scroll keeps its
  position with a RefreshControl.
- Windows: a native view that emits while its screen slides out no longer uses freed memory; the
  refresh spinner turns, in the middle of the scroll.
- Android: an element reused for one without a `gradient` shows its flat `background`; the old
  gradient stayed on top, at its old size.
- Android: an opacity, transform or background set without a transition while the last one was
  still animating stays as set; the running animation went on and overrode it (an element
  reused during a fade out ended invisible). Two background fades no longer run at once.

## [0.8.1]

### Added

- ui.toml `[windows] menu = false`: the Win32 window has no File, Edit and View bar (Alt+Left,
  Ctrl+W and F5 still work), for an app that draws its own.
- `ui.toml` `[assets]`: `include` and `exclude` name what of `assets/` the app carries (files,
  folders or shell patterns over a path), so a project can keep sources and downloadable
  content there without shipping them. Every platform's build and `ui publish`'s bundles
  follow it; the Xcode project copies a filtered folder.
- `ui_memory_footprint()` (the process's memory in bytes) and `ui_thermal_state()` (nominal,
  fair, serious or critical, from iOS, macOS and Android) in `<ui>` (`src/apis/device.esk`),
  for an app that scales its work to the device.
- `ui.toml` `[windows] libs` and `[linux] libs`: system libraries a package's native code
  links on Windows and Linux (`["mfplat"]` links `-lmfplat`), as `[macos] frameworks` does on
  macOS.

### Changed

- `ui new` writes projects that depend on v0.8.1.

### Fixed

- Windows: the window's title, the About box, the dialogs and the share sheet show ui.toml
  `[app] name` instead of the executable's name, and the program carries a version resource
  with that name and `[app] version`, which Task Manager and the file's properties show. The
  data folder in `%APPDATA%` keeps the executable's name, so an installed app's data stays.
- Windows: a `ui_fetch` whose `headers` hold a line break (two headers, or one ending in `\n`)
  no longer hangs its thread and grows its memory without end. Turning each `\n` into CR LF
  searched from the start every time and found the `\n` it had just written; the request was
  never sent, so neither the answer, the failure nor the time limit came.
- Windows: positions in the app's code show from its root (`src/main.esk:25:9`) when the
  project and its build share a drive. The tool imports `src/main.esk` relative to `build/ui`
  there, so the compiler named the file `build/ui/../../src/main.esk`, and `ui test`, `ui
  agent` and error messages did not take it as the app's own.
- A native source is compiled again when a file it includes changes (a header, or another
  source it `#include`s): the compiler's dependency file (`-MMD`) is part of its stamp. A dev
  host could link a stale object and miss a function added in the included file.
- Windows builds link `userenv`, which wgpu-native's Rust standard library calls for the
  user's profile folder.
- `ui_asset_path`'s description said it was null on the desktop; macOS, Linux and Windows
  give the path next to the program.
- `ui agent`'s screenshot on macOS draws a native view's picture (`UiNativeSnapshot`, a
  camera's frame) in the view's place among the layers, so the views the app draws over it
  (an overlay, a badge on the video) show in the screenshot as in the window. It was drawn
  after every layer, over them.

## [0.8.0]

### Added

- `ui build` links a `[native.NAME]` library that ships only a dynamic library
  (`libNAME.dylib`, `.so`, a DLL with its import library), as ONNX Runtime's archives do, and
  puts it where the app finds it: macOS `Contents/Frameworks` (rpath
  `@executable_path/../Frameworks`), iOS `Frameworks` (signed), Linux next to the binary
  (`$ORIGIN`), Android `lib/ABI`, Windows next to the `.exe`. A `libNAME.a` is still preferred
  ([native](docs/native.md#packages)).
- `ui_field_color`: the background of a TextInput with neither a color nor a background of its
  own while `ui_text_color` sets its text; `kit_set` and `kit_follow_system` set it to the
  theme's `surface`.
- `ui agent --locale TAG` and `ui test --locale TAG` (or `UI_LOCALE`): the web page takes that
  language instead of the browser's (`#ui-agent:390x844:ar`), so right to left can be driven
  and tested.
- `ui test`: `expect ID visible` and `expect ID hidden`, as `layout` says.
- A Select heard with its name: a `label` given with `ui_style_next` just before a `Select`
  names its field ("Sort, Newest first") instead of going to its wrapper.
- `applyLocale(app, root, language)` (hosts/web/access.mjs, exported by renderer.mjs too):
  reports the language to the app and sets the page's `lang` and the body's and the root's
  `dir`, for a page that makes its own host.
- `docs/api.md` lists the globals an app sets (`ui_text_color`, `ui_field_color`,
  `ui_accent_color`, `ui_right_click_long_press`, `ui_edge_policy`, `kit`, `kit_text`) and
  `#define` constants (`KIT_TOASTS_WAITING`), and marks the functions a host calls as *Host
  ABI* (`tools/gen_api.py`).
- `tests/checks`: a scene for each behavior below, with UI tests CI runs on the web.

### Changed

- macOS: `ui agent`'s screenshot renders the window's layers (`renderInContext:`), so a
  rotated, scaled or moved view shows as on screen, and draws over a native view the picture
  it gives through `UiNativeSnapshot` (`hosts/macos/ui_native.h`), as ui-camera's CameraView
  does with its latest frame (it was black).
- A route starts with `/`: `router_new("home")`, `push("details")`, `replace` and `reset` keep
  `/home`, `/details`. An app that compared `router.path()` with a route without `/` compares
  it with the `/` now (`route_match` was already indifferent to it).
- A link to the page's own address (`/`) is the router's root, never a route pushed over it.
- Internal globals start with `_` (`_ui_drv`, `_ui_store`, `_kit_toast_queue`...); they were
  not in `docs/api.md`.
- A Slider the app gives no size is a 44-point target, its track centered and as big as before.
- `TabBar`'s and `SegmentedControl`'s tabs are at least 44 points wide (a short tab's text
  centered).
- A Select's field and a ColorPicker's swatch are bordered with the theme's `control` (3:1),
  not `line`, which stays for separators and the edges of cards and panels (decorative).
- `ui agent` and `ui test` show a build's warnings once per build: as text on standard error,
  or as JSON diagnostics (`"severity": "warning"`) with `--json`. The `Built PATH` line no
  longer comes as a note of the last warning.
- docs/platform.md: on the web `ui_screen_reader()` is always false, a platform limitation.
- docs/components.md: `line` is decorative (WCAG 1.4.11 does not ask it to stand out); a control
  of an app's own takes `control` for its border.
- docs/stability.md: the host ABI and the global `ui` are outside the stability promise.

### Fixed

- macOS: `Style{rotate}`, `scale` and `translate_x`/`translate_y` did not show (AppKit put
  the identity back on a layer-backed view's layer at its first display): the host gives each
  transformed view its transform again after AppKit's display, before Core Animation commits.
- `ui test`, `ui agent` and `ui serve` after a `ui build` of the same target drove the app
  `ui build` left there, which has no driver ("the app does not answer: is it a dev build?"):
  each build records its kind in `build/ui/TARGET/build-kind`, and a dev build after another
  kind links and starts the app again (macOS, Linux, Windows, iOS, Android).
- `ui build` crashed (exit 139, no message) on a ui.toml string value that is empty
  (`[env] CONFIG = ""`): the value is `""` now, and an empty key stops with its line.
- `kit_set` from a handler reaches the style an app computed from `kit` in a block that reads
  no signal (the root's `Column(Style{background: kit.page})`, a row in App): the root follows
  the theme and renders the app again.
- A plain TextInput under the kit's dark theme had the theme's light text on the browser's
  white field (1.10:1); it takes the theme's surface now (on Windows' white EDIT too).
- The web showed a broken-image icon again for an image that could not be loaded (one with no
  label, or a prerendered one that failed before the renderer took it): it shows only its
  background.
- `router_new("home")` on the web put `/` on top of the root (a stack of `home > /`).
- `ui test`'s `expect` matched elements of the screens under the top one ("2 elements match
  title" after a push), and a frame of a text inside the button it names; it follows the
  driver's rule now.
- `layout`'s `visible` was true for rows a Scroll cut off inside the window on the web, macOS,
  Linux and Windows (iOS and Android had it right).
- A timer's error pointed at the scope that made it; it points at the `use_timeout` or
  `use_interval` call when that is in the app's code.
- Right to left on the web: the renderer sets the direction (`applyLocale`), on the body as well
  as the app's root (alerts and announcements too), and a prerendered first frame is laid out
  right to left before the module runs.

### Fixed

- `ui new` makes apps that depend on ui v0.8.0; the first 0.8.0 tag still wrote v0.7.0.
  tools/ci.sh now checks that the version `ui new` writes is the package's.

## [0.7.0]

Needs Eskiu 0.16.2 (it compiles with 0.16.1, but 0.16.2 passes `Style` by pointer, which
keeps a web app's module about a sixth smaller).

### Added

- Accessibility in `Style`: `role` (a `Role`: button, link, header, image, checkbox, radio, radio
  group, switch, tab, tab list, slider, progress bar, menu, menu item, list, list item, alert,
  search), `checked` (a `CheckState`), `selected`, `expanded` (a `Disclosure`), `value` and
  `hint` as words, and a range (`value_min`, `value_max`, `value_now`). All six hosts map them
  to their platform's API; docs/hosts.md lists what a platform cannot say.
- `Style.disabled`: the element and everything inside it are shown and announced as
  unavailable, its controls take no input, and its handlers are not called.
- Text input options in `Input`: `secure`, `keyboard` (a `Keyboard`), `return_key` (a
  `ReturnKey`), `multiline`, `capitalize` (a `Capitalize`), `autocorrect` and `autofill` (an
  `Autofill`), and `ui_on_submit` for the text when the user presses return.
- Layout in `Style`: `padding_top`, `padding_right`, `padding_bottom`, `padding_left`,
  `margin` and one per side, `text_align` (a `TextAlign`), `max_lines` (cut with an ellipsis)
  and `shrink` (flex-shrink).
- `ui_on_image`: an `Image`'s load or failure. An image that cannot be loaded shows nothing
  but its background (the web showed the browser's broken icon and its alt text).
- Text follows the system's text size: Dynamic Type on iOS, sp on Android, GNOME's text
  scaling factor on Linux and the text size setting on Windows, laid out again when it changes.
- The kit's words in `kit_text` (`KitText`): English by default, `kit_text_spanish()`,
  `kit_text_for(ui_locale())`, or fields of your own: month and weekday names, the first day
  of the week, how a date is written, and what the components say to a screen reader.
- `ui agent tree` shows the accessibility, input and layout props, the value and the hint.
- docs/stability.md: what is public, versions and deprecations, and what Preview means.
- `ui_text_color`: the color of a Text or a TextInput whose Style sets none (-1, the default,
  is the platform's). `kit_follow_system` sets it to the theme's ink, so plain text stays
  readable in the kit's dark theme; after `kit = kit_dark();` set it yourself.
- `ui agent --json` passes on the compiler's warnings for the build it drives, as JSON lines
  before the answers (`ui serve` keeps them in its status). Eskiu 0.16.2 reports warnings in
  the app's own files, which the build imports (a `textf` whose arguments do not match its
  format, for one).
- `ui agent` and `ui test`: `submit ID` presses return in a TextInput, and an op's word in
  double quotes keeps its spaces (`tap "I agree"`).
- `KitText.weekday_names`: a Calendar's weekday initials carry the day's name for screen
  readers.
- `Style` fields: `line_height`, `italic`, `z_index` (stacking among siblings), `clip` (content
  outside the box, radius included, is hidden) and `layout_ms` (a frame the layout changes
  slides there over that time, with `easing`; skipped under reduced motion).
- `ModalWith(ModalOptions, visible, on_request_close, block)`: a sheet from the bottom edge
  (`PresentSheet`), a centered dialog (`PresentCenter`) or the whole screen (`PresentFull`),
  with a Style for the panel and an animated or immediate appearance. The core lays the panel
  out, so it looks the same on every host.
- `KeepAlive(Key, active, block)`: content kept mounted and hidden while inactive, so a tab
  keeps its state.
- `kit_set(theme)` changes the kit's theme at any time; every kit component follows it.
- `ui_style_next(Style)`: a test_id, key, label, margins, size, grow, shrink or z_index for the
  next element made, so a kit component (which takes no Style) gets them too.
- `ui_accent_color`: the accent of a Switch or a Slider with no color (the kit sets it to its
  primary color); a Switch's or Slider's `color` is its accent on every host.
- `ui_right_click_long_press` (true): whether a right click on the web is a long press.
- `ui_set_words(UiWords)` hands the hosts the words a screen reader says that the platform
  does not translate (a mixed checkbox, expanded and collapsed, Android's names for a menu, an
  alert, a link); `KitText.access` holds them in English or Spanish and `kit_use_text` sets the
  kit's words and these at once.
- `ui agent` and `ui test`: `drag ID DX DY [MS]`, `long_press ID` and `hover ID in|out`,
  carried out by the core so they behave the same on every host; `state` lists every
  Navigator's stack (`navigators`).
- Right-to-left languages lay out right to left on the web (rows, start and end mirror).
- Right-to-left languages lay out right to left on iOS and Android too: Yoga runs right to
  left, so rows, start and end, grids, the screens' slides and iOS's back swipe mirror, and
  the views take the language's direction. `left`, `right` and the sides' padding and margins
  stay physical, as in CSS.
- iOS and Android: `line_height`, `italic`, `z_index`, `clip`, `layout_ms` (frames the layout
  changes move there, with the transition's easing; at once under reduce motion), a
  `ModalWith`'s appearing (a sheet slides up, a dialog or a full screen modal fades in), a
  Switch's or Slider's accent, and the layout props that were only on the web: the sides'
  padding (a `Text`'s too), margins, `text_align`, `max_lines`, `shrink` and `ui_on_image`.
- A runtime error in a build with source positions ends with the app's line (`at
  src/main.esk:12:5`), and an element a package made points at the app's call that led to it
  in the tree (`file`, `line`), with the package's own line as `made_at`.
- The macOS, Linux and Windows hosts take the layout and text props (padding per side,
  margins, `text_align`, `max_lines`, `shrink`, padding on a Text), `line_height`, `italic`,
  `z_index`, `clip`, `layout_ms`, a ModalWith's presentation and appearance, `ui_on_image`,
  and a Switch's or Slider's accent.
- Right to left on macOS, Linux and Windows: with a right-to-left system language the layout
  mirrors (rows, start and end, grids) and the text starts from the right.
- Pull to refresh on the desktops: the scroll pulled past its top (a trackpad's or the wheel's
  elastic scroll on macOS, GTK's overshoot on Linux, the wheel turned up at the top on
  Windows), or View > Refresh, with a spinner at the top of the scroll.
- Linux: a real backdrop blur (what is behind the box drawn again and blurred), and a share
  dialog that copies or sends an email through the desktop portal.
- Windows: shadows, scale and rotation (a transformed picture of the window, which still
  takes clicks), a backdrop blur, announcements through UI Automation's notification event, and
  UI Automation's heading level, switch type and search landmark.
- The desktop hosts' own conformance runs (`python3 tools/conformance.py --host-only HOST`) and
  asset updates on the native desktop hosts (`tests/desktop/updates.py`), in CI on macOS, Linux
  and Windows; CI also compiles the Win32 host's source with MSVC.
- Asset updates in the webview builds (`--webview` on macOS, Linux and Windows): the host keeps
  the bundle's files in the app's data directory (`ui-updates/`), checks each one's SHA-256,
  and serves a file of the bundle in use in place of the bundled one, from the next page load
  or `ui_update_apply`, as the service worker does on the web. `tests/desktop/updates.py HOST
  --webview` runs it in CI on the three desktops.
- Windows: `ui_share` opens the system's share sheet (`IDataTransferManagerInterop`, Windows 10
  and later) with the text and the link; the clipboard is the fallback when the sheet cannot
  open. The WinRT pieces are declared in the host, so MinGW-w64 and MSVC build it.
- The webview hosts print the page's console on standard output in a build that is not a
  release.

### Changed

- Internal names start with `_` (161 of them, documented as internal before: the runtime's
  helpers, the driver's, reload's, updates', ed25519's internals). An app or package that
  called one calls the public API instead; the runtime's types (`Ui`, `Node`, `Source`,
  `Edge`, `Pending`) and the host ABI keep their names, outside the stability promise.
- The kit says what it is: a `Checkbox` is a checkbox with its state, a `RadioGroup` radios in
  a group, `SegmentedControl` and `TabBar` tabs with the selected one, `Collapsible` whether it
  is open, `ProgressBar` its percent, `NavBar`'s title a header, `Calendar` and `DatePicker`
  their days as whole dates and their arrows by name, `ColorPicker` its colors by name.
  Targets are at least 44 points.
- `kit_toast` queues: a toast shown while another is up waits its turn, and each is announced
  to a screen reader (before, only the last of several showed).
- `SwipeToDelete` has a delete button with a screen reader on, and on a long press.
- The themes meet WCAG contrast: `muted` text is AA on the page and on surfaces, and `control`
  (the border of what takes input, now used by `TextField` and `DatePicker`) 3:1.
- `kit_light()` and `kit_dark()` are `must_use`: calling one without assigning it was a
  silent no-op.
- `kit_month_name(month, &out)` writes the name in the kit's words (it returned English).
  Code that used its result passes a `String` now: `kit_month_name(m, &name)`.
- `kit_toast_owner(count)` lost its message parameter: the queue (`kit_toast_queue`) holds the
  messages. Only a custom toast host calls it.
- An open `Modal` takes the keyboard on the web: what is under it is inert, focus moves into it
  and back when it closes.
- Internal plumbing that had public names is behind `_` now: the driver's helpers
  (`ui_driver_error`, `ui_driver_advance`, `ui_driver_settle`, ...), the ed25519 internals
  (`ui_fe_*`, `ui_ed_*`), `ui_rollback`, `ui_render_failed`, `ui_unwind_evaluating`,
  `ui_untrack`, `ui_answer_cache`, `Reader` and `RenderSave`. The names a component, a
  package or a test uses stay public and are listed in docs/stability.md (`ui_own`,
  `ui_release_*`, `ui_slot`, `ui_decode`), as are the host ABI (`ui_driver_request`,
  `ui_driver_finish`, ...).
- A `Button`, and a one-line `TextInput`, given no size is at least 44 points tall (a Button
  also 44 wide).
- `ui agent ... layout`: `visible` is false for an element outside the window (a row scrolled
  away), not only for a hidden one, on the web.
- `ui agent ... state` leaves out the signals a hook keeps for itself (`use_animated`'s,
  `use_repeat`'s).
- `.uitest`: `expect ID text` on a container compares the texts inside it, in order.
- A `Tooltip` also shows for a few seconds after a long press (touch screens have no hover).
- An error in a timer's handler names the scope that made the timer.
- The WebView2 host serves the app's files itself (`WebResourceRequested` on
  `https://app.assets/`, no folder mapping), so a route without an extension gets the page as
  on the other webview hosts. The WebKitGTK host keeps the page's storage in
  `$XDG_DATA_HOME/ID/webkit` and its cache in `$XDG_CACHE_HOME/ID`.
- On the web, a downloaded bundle is ready (`ui_update_ready`) once the page has kept its list,
  not before.

### Fixed

- Linux and Windows: `disabled` above a Modal reaches what is in it.
- Windows: a click on a disabled control inside a pressable no longer presses the pressable.
- `ui build windows` on Windows compiles packages' native code (an object's name kept the
  drive's colon and the backslashes).
- An app that fails as it starts (a `RefreshControl` before no `Scroll`, a duplicate key on
  the first frame) tells `ui agent` and `ui test` why at once on the web; before they waited
  80 seconds with no message.
- `ui agent web` keeps the app's window on every route: a `Navigator` push rewrote the page's
  URL without its `#ui-agent:WxH`, so the agent lost the page (screenshots failed) and the app
  laid out at the browser's size. A modal and the splash, fixed to the window, now cover the
  app's window too, not the browser's.
- A failed runtime check on the web (a duplicate key, a render loop, a hook outside a render)
  reaches `ui agent` and `ui test` with its message and where, instead of only
  "Aborted(native code called abort())": the page prints through the console of the moment,
  which the driver keeps.
- `ui run android` and `ui agent android` replace an installed app signed with another key
  (another machine's debug key) by uninstalling it first, instead of failing.
- A new `ui serve web` session could start with an earlier session's signal values: a page
  opened during the first build ran the app left in `build/ui/web`, and the reload after the
  build handed its signals to the new app. The page waits for the first build now.
- `ui agent ... logs` failed (`ok: false`) when the first line of the app's output started
  with `error: `, such as a `console.error` on the web: a log is never read as the host
  failing.
- Text with no color on the web follows the system's dark appearance, as on iOS and macOS.
- Kit: `Title` and `Heading` are headings to screen readers; `DropdownMenu` and `Select` say
  whether they are open, their panel is a menu, and each row is a menu item (a `Select`'s
  rows also say which one is chosen); `Checkbox`, `RadioGroup`'s rows, `TabBar`,
  `SegmentedControl` and menu rows are at least 44 points tall.
- `tap` (and `type`, `submit`) on a disabled element fails with a message instead of
  answering ok for a press that did nothing.
- Web: a multiline TextInput takes the page's font and room for three lines; announcements
  are read while a Modal is open (the live region is no longer made inert); an Image that
  fails to load keeps its background (its words move to `aria-label`).
- Kit: a toast is announced once (it is no longer also an alert); the same message twice in a
  row is queued once, and at most `KIT_TOASTS_WAITING` (5) wait; `SegmentedControl`'s
  unselected options are in ink (muted on the track was under 4.5:1); on the web,
  `SwipeToDelete` always has its delete button, since a page cannot tell that a screen reader
  runs.
- Web: padding on a `Text` was ignored.
- iOS: a checkbox is a toggle button, its state said by VoiceOver in the user's language;
  Android: a link, a tab and a menu item are widget classes TalkBack names in the user's
  language. Words a platform has no localized form of (a mixed check, a disclosure before iOS
  18, an Android menu, menu item, alert, search or link) are the app's, from `ui_set_words`
  (the kit's Spanish or English through `kit_use_text`), English until it sends some
  (docs/hosts.md).
- Android: text with no color follows dark mode, also when it changes while the app runs, and
  so do the window behind the app and the splash's theme (before, it stayed dark on a dark
  background).
- `ui agent`'s `layout` on iOS and Android says `visible` false for a view outside the window
  or scrolled out of its scroll view, not only for a hidden one.
- iOS: the text size (Dynamic Type) scales a line height as it does the font.
- macOS: a view with both `clip` and a shadow keeps its shadow: the children are clipped in an
  inner view with the same radius, and the view's own layer draws the shadow outside.
- docs/state.md says that a duplicate key stops a release build too, as it does (a comment in the runtime said release builds only warned).

## [0.6.2]

### Fixed

- `ui agent web` gives the app a 390 by 844 point window (or `UI_AGENT_WINDOW`) on any Chrome:
  the page is opened as `#ui-agent:WxH` and takes that size, and screenshots take that region.
  Headless Chrome on Linux kept a window at least 500 wide, so the app laid out at 500 by 701.
- `ui agent --json` reads `--json` (it printed text before), and when the app does not build
  its errors come first as JSON diagnostics, then `{"ok": false, "error": ...}`.
- A failed build of the current sources says "the build of these sources failed" instead of
  "refusing to drive a build older than the sources", with the line break it lacked.

### Added

- `ui test --json` writes a line per step that passed, `{"ok": true, "host", "line", "step"}`, so a
  test that passes still shows its steps.

## [0.6.1]

### Added

- `textf("Count: %d", n)`: printf-style text for the current frame, freed when the frame is
  done, so a label with a number needs no `String` and no `defer` (`Text(textf(...))`). An
  element copies its text, so this is safe wherever an element takes one. The `ui new`
  template uses it. Eskiu 0.16.1's `-Wformat` checks its format string.
- `ui agent perf` on the web: `memory_reserved_bytes`, the size of the wasm memory.
- `ListSignal<T>` (`use_list<T>()` in a scope, `list_signal_new<T>()` in a model): a list whose
  readers render again when it changes (`push`, `insert`, `remove`, `set`, `swap`, `clear`,
  and `changed()` after an edit in place), so a model needs no revision counter.
- `frame_string()`: an empty `String` for the frame, for an API that writes into one
  (`time_format`), freed with the frame as `textf` is.
- `ui_own_fn(callback)`: a component frees a closure it was given, of any type, in place of
  `ui_own` with the `ui_release_*` of that type. The kit uses it.
- `TextInput_bind(Input, *StringState)`, a field whose text is the state, and
  `StringState_empty`.
- `Box(Style)`, a box with no children, and `Spacer(grow)`.
- `NoColor` for an unset color, and the docs show a palette as `0xRRGGBBAA` constants.
- `route_int(pattern, route, name, fallback)`: one `:name` part of a route as a number.
- The examples use all of these.

### Changed

- The package moved to the eskiu-packages organization; the old URL redirects. `ui new`
  makes apps on ui 0.6.1.

### Fixed

- `ui agent perf` on the web reported the size of the wasm memory as `memory_bytes`
  (16 MB on every page, since it only grows); it is now what the program's allocator holds.
- An element found by its accessible name includes what is inside it, as a screen reader
  reads it: `tap Agree` on a kit `Checkbox("Agree", ...)` (a labeled pressable around its
  label's text) is one match, not two, in `ui agent` and in `.uitest` files.

## [0.6.0]

### Changed

- A render that reaches another hook at a slot (a branch that shows another component), or
  calls fewer or more hooks than the last one, no longer stops the program: the hooks from
  that slot on unmount and the new ones mount, and the ones before keep their state
  (`ui_discard_slots_from`; `docs/state.md`, "The hooks rule").
- Android: `UiActivity` is split by topic into `UiCommands`, `UiDriver`, `UiPanTracker`,
  `UiProps`, `UiSelfTest`, `UiTree` and `UiYogaGroup` (`hosts/android/`). The ui tool
  compiles every Java file there; a build of its own that compiled `UiActivity.java` alone
  has to compile them all.
- The larger hosts, the driver, the agent, `ui test` and `<ui/webapp>` are split into
  parts, and the larger modules keep theirs in private `src/_module/` directories. No API
  change.

## [0.5.0]

### Added

- `<ui/webapp>` (`src/webapp.esk`): an Eskiu program as the backend of a web front end, such
  as a React bundle, in the desktop's webview, as Tauri does for Rust. The page runs the
  program's commands with JSON arguments and gets JSON, strings, bytes or errors back, in the
  call or later from any thread (`WebappCall`, `WebappReply`); events go both ways
  (`webapp_emit`, `webapp_listen`); URL schemes of the program serve files and bytes with
  ranges and CORS (`webapp_protocol`, `webapp_protocol_dir`); windows have a title, a size,
  a smallest size, full screen and a close the program or the page can refuse; file,
  folder, save, message and confirm dialogs are the system's. See `docs/webapp.md`.
- The web app hosts: WKWebView on macOS (`hosts/macos/webapp.m`, with the standard menu
  bar), WebView2 on Windows (`hosts/windows/webapp.cpp`, schemes as `https://NAME.localhost/`)
  and WebKitGTK on Linux (`hosts/linux/webapp.c`). A window's page stays on the app's origin;
  a link elsewhere opens in the browser.
- `@eskiu/webapp` (`js/webapp`): the page's module, in the shape of `@tauri-apps/api`
  (`invoke`, `listen`, `once`, `emit`, `convertFileSrc`, the dialogs of
  `@tauri-apps/plugin-dialog`, `getCurrentWindow`), with TypeScript types. The program also
  serves it as `/@eskiu/webapp.js`.
- `ui build` and `ui run` for `macos`, `linux` and `windows` build a project with `[webapp]
  frontend` in `ui.toml` as a web app (`before_build` runs the bundler first);
  `ui run TARGET --dev` loads `[webapp] dev_url`. A Windows web app builds from macOS and
  Linux with llvm-mingw.
- `examples/webapp`: each feature behind a button, and a self-test (`WEBAPP_SELFTEST=1`) in a
  real window, run by `tools/ci_host.sh macos` and `linux`; `tests/webapp.esk` and
  `tests/webapp.mjs` in `tools/ci.sh`.
