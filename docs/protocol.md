# Protocol

The core and a host speak through two things: a commit, one byte buffer per frame from the
core to the host, and calls from the host to the core for events and the environment. This
page is for writing or changing a host; apps never see it.

## Commits

A commit is a sequence of records, little-endian. Each record starts with an op byte and a
node id (`u32`):

| Op | Name | Then |
|---|---|---|
| 1 | create | generation `u32`, kind `u8` |
| 2 | prop | prop `u8`, value `i32` |
| 3 | text | length `u32`, the bytes, a NUL |
| 4 | insert | parent `u32`, before `u32` (0: at the end) |
| 5 | move | parent `u32`, before `u32` |
| 6 | remove | nothing |
| 7 | listen | nothing: the node now has a handler |
| 8 | unlisten | nothing |
| 9 | string prop | prop `u8` (1 label, 2 placeholder, 3 image source, 4 native view type, 5 font file, 6 grid columns, 7 grid rows: a track list such as `80 1fr auto`, 8 accessibility value, 9 accessibility hint, 10 a RichText's runs), length `u32`, the bytes, a NUL |
| 10 | command | the id is a request id, not a node: command `u8` (1 alert: title, message, then the buttons; 2 open a URL; 3 the web's history: `push` route, `replace` route, `back`, `reset` routes...; 4 hide the keyboard; 5 share: text, URL; 6 copy: text; 7 paste, answered by `ui_dispatch_answer`; 8 haptic: its kind; 9 announce: text; 10 fetch: URL, method, headers, `""`, timeout, whether there is a body (its bytes from `ui_request_body`), the file for the answer's or `""`, answered by `ui_dispatch_fetch`; 11 splash: `1` hold it, `0` hide it; 12 asset updates, the web only ([updates](updates.md)): `fetch` URL, hash, path, answered by `ui_dispatch_answer` with `""` or why not; `ready` version, then `PATH HASH` per file; `apply`; 13 the words of `ui_set_words`; 14 scroll to show an element: its node id, the margin in points, done once the commit is laid out; 15 move a scroll: its node id, the offset in points from its start (past the end: the end), `1` animated or `0`, done then too; 16 about the fetch the id is: `cancel` it, or tell its `progress`; 18 the WebSocket the id is: `open` with the URL, the protocols and the headers, `send` with `1` for bytes or `0` for a text and the id its bytes are taken by, or `close`), count `u8`, then that many strings, each a length `u32`, the bytes and a NUL |
| 11 | named prop | a native view's prop: the name (length `u32`, bytes, NUL), then the value (the same) |

A native view gets its type as string prop 4 when it is created (again if it changes), then
its named props as op 11. The host makes the view the type's factory registered and puts it
inside the node's box ([native code](native.md)).

A node's removal comes before its descendants', so a host can keep a leaving screen's
content while it slides out.

The buffer belongs to the core: the host reads it during `apply` and copies what it keeps.
`hosts/commit.h` is a C decoder for native hosts; `ui_decode` in `src/core/wire.esk` decodes
it into `Mutation` records for tests and tools.

### Kinds

| Kind | Element | Kind | Element |
|---|---|---|---|
| 0 | scope (no view) | 7 | image |
| 1 | column | 8 | pressable (a column that takes presses) |
| 2 | row | 9 | switch |
| 3 | text | 10 | activity indicator |
| 4 | button | 11 | status bar (no view) |
| 5 | text input | 12 | modal (a column on a layer over the window, laid out on its own) |
| 6 | scroll | 13 | native view (registered with the host by type) |
| | | 14 | screen (a column filling its navigator; only the active one shows) |
| | | 15 | slider |

### Int props

| Prop | Meaning | Prop | Meaning |
|---|---|---|---|
| 1 | gap | 12 | border width |
| 2 | padding | 13 | border color |
| 3 | focused (1 focus, 0 blur) | 14 | radius |
| 4 | width | 15 | opacity (percent) |
| 5 | height | 16 | align (`Align`) |
| 6 | grow | 17 | justify (`Justify`) |
| 7 | wrap (1 or 0) | 18 | switch on (1 or 0) |
| 8 | background (RGBA, 0: default) | 19 | spinning (1 or 0) |
| 9 | text color (RGBA, 0: default) | 20 | status bar style (`BarStyle`) |
| 10 | font size | 21 | status bar hidden (1 or 0) |
| 11 | font weight | 22 | refreshing (a scroll with a RefreshControl) |
| | | 23 | active (1 or 0: the screen on top of its navigator) |
| | | 24 | absolute (1 or 0) |
| | | 25 to 28 | left, top, right, bottom (points; -1000000: not set) |
| | | 29 | aspect ratio (width over height, in thousandths; 0: none) |
| | | 30 | layout listener (1: report the node's frame when it changes) |
| | | 31 | hover listener (1: report a pointer entering and leaving) |
| | | 32, 33, 34 | slider value, minimum, maximum (the range comes first) |
| | | 35, 36 | translate x, y (points) |
| | | 37 | scale (percent) |
| | | 38 | rotate (degrees) |
| | | 39, 40 | transition (ms; 0 none), easing (`Easing`); sent before the props they animate |
| | | 41 | pan listener (1: report drags on the node) |
| | | 42 to 45 | minimum width, maximum width, minimum height, maximum height (points; 0: no bound) |
| | | 46 | shadow: the elevation of a raised view (points; 0: none) |
| | | 47 | cover: an image fills its box, cropped (1), or fits in it (0) |
| | | 48 | pixelated: an image scales without smoothing (1) |
| | | 92, 93 | hue (degrees; 0) and saturation (percent; 100) of an image, one matrix over its sRGB channels (`hosts/image_color.h`) |
| | | 94 to 97 | the focus ring on the element: width (0: none), color (RGBA), gap from the element, inner radius (points; 0: square). The width comes last, once the others are in |
| | | 98 | sideways (1): a scroll that goes left to right; sent right after its creation, before its children |
| | | 99, 100 | where a scroll stops (multiples of these points; -1: of its own length; 0: anywhere), no scroll bar (1) |
| | | 101 | the lines on a text (1 under it, 2 through it) |
| | | 102 | letter spacing (thousandths of a point) |
| | | 103 | what the user does with a text (1 selects it, 2 presses links in it); sent right after its creation |
| | | 104, 105 | a text input's limit (UTF-16 units the user can type; 0: none; the core cuts too) and read only (1) |
| | | 106, 107 | its placeholder's color (RGBA, 0: the platform's) and its selection listener (1: report with `ui_dispatch_selection`) |
| | | 49 | long press listener (1: report a long press) |
| | | 108, 109 | pinch listener, double tap listener (1) |
| | | 110 | 1: the node is on its way out (`ui_exit`): it stays where the last layout put it, out of its siblings' way, and takes no input; its removal comes when its motion ends. 2: what it shows now is where the props after it animate from (`ui_enter`) |
| | | 50 | gradient end color (RGBA, 0: none), from the background color |
| | | 51 | gradient angle (degrees, as CSS; 180 top to bottom) |
| | | 52 | backdrop blur radius (points, 0: none) |
| | | 53, 54 | grid column (the start line, from 1; 0: auto), its span (0 or 1: one track) |
| | | 55, 56 | grid row, its span (the same) |

A node with grid columns or rows (string props 6 and 7) lays its children out as a CSS grid.
The web sets CSS grid; the native hosts run `hosts/grid.h` over Yoga, which makes each item an
absolute child sized and placed by the grid's tracks.

A text input's value is its text (op 3). Sizes are points.

## Completion

The host tells the core it applied a commit with `ui_complete(sequence)`, during `apply` or
later. Until then the core does not render another frame, and it keeps everything the
commit retired (old handlers, removed nodes and their strings) alive, so the host can still
deliver an event for a node the commit removed. Events posted while a commit is in flight
are queued, their text copied, and delivered in order after completion.

The bridge (`hosts/bridge.esk`) completes each commit as soon as `ui_host_commit` returns,
since every host applies synchronously.

## Ids and generations

Node ids are small integers, reused once the commit that removed a node completes. Each
reuse takes a new generation, sent with `create`, and every event carries the id and the
generation it was sent for. An event whose generation is not the node's current one is
dropped, so an event for a removed node never reaches the node that took its id.

## Events

The host calls the bridge, on the UI thread:

| Call | Event |
|---|---|
| `ui_dispatch(id, gen)` | a press (button, pressable; on a modal: a request to close) |
| `ui_dispatch_text(id, gen, text)` | an input's text changed (read during the call) |
| `ui_dispatch_image(id, gen, loaded)` | an Image with a load listener (prop 84) loaded (1) or could not be loaded (0) |
| `ui_dispatch_selection(id, gen, start, end)` | the selection of a text input moved, in bytes of its text; sent after the text of an edit that moved it |
| `ui_dispatch_link(id, gen, link)` | the user pressed a link of a RichText (its runs, below) |
| `ui_dispatch_submit(id, gen, text)` | the user pressed return in an input with a submit listener (prop 72); its text, read during the call |
| `ui_dispatch_focus(id, gen, focused)` | an input gained (1) or lost (0) focus |
| `ui_dispatch_toggle(id, gen, on)` | a switch was toggled |
| `ui_dispatch_scroll(id, gen, offset, viewport, content)` | a scroll moved, or its size or its content's changed: points along its axis, from its start (the right edge of a sideways one laid out right to left) |
| `ui_dispatch_refresh(id, gen)` | the user pulled a scroll's refresh control |
| `ui_dispatch_alert(request, choice)` | an alert was answered (-1 dismissed) |
| `ui_dispatch_native(channel, payload)` | a native module posted an event (`use_native_event`) |
| `ui_dispatch_view(id, gen, name, payload)` | a native view sent an event (`NativeView`'s `on_event`) |
| `ui_dispatch_layout(id, gen, x, y, width, height, window_x, window_y)` | a listened node's frame changed (points, relative to its parent, then from the window's top left; also sent when a scroll moves it) |
| `ui_dispatch_fetch(request, status, body, length, headers)` | a fetch finished (status 0: `body` is the error); `body` has `length` bytes and a zero after them |
| `ui_dispatch_fetch_progress(request, receiving, done, total)` | a fetch sent (0) or received (1) `done` bytes of `total` (0: not known) |
| `ui_dispatch_socket(request, what, code, data, length)` | a WebSocket opened (0; `data` its subprotocol), got a text (1) or bytes (2), or closed (3; `code`, and `data` the reason or the error); `data` has `length` bytes and a zero after them |
| `ui_request_body_size(request)`, `ui_request_body(request)` | the bytes a fetch sends, for command 10, or a WebSocket's message, for command 18: taken once, the host frees them |
| `ui_dispatch_answer(request, text)` | the text a request asked for (a paste) |
| `ui_dispatch_pan(id, gen, phase, dx, dy, vx, vy)` | a drag on a node with a pan handler |
| `ui_dispatch_pinch(id, gen, phase, scale, rotation, x, y)` | two fingers on a node with a pinch handler (prop 108): the scale in thousandths, the rotation in hundredths of a degree, clockwise, and the point between them from the node's top left |
| `ui_dispatch_double_tap(id, gen, x, y)` | two taps in a row on a node with a double tap handler (prop 109) |
| `ui_dispatch_value(id, gen, value)` | the user moved a slider |
| `ui_dispatch_hover(id, gen, inside)` | a pointer entered (1) or left (0) a node with a hover handler |
| `ui_dispatch_long_press(id, gen)` | a node with a long press handler was held |
| `ui_dispatch_timer(token)` | a timer the core armed fired |
| `ui_dispatch_frame(time)` | the display showed a frame at `time` seconds, while the display clock is on |
| `ui_dispatch_route(route, index)` | the browser went back or forward to `route`, at `index` in the app's history entries |
| `ui_report_back()` | Android's back: returns 1 when the app handled it |
| `ui_report_insets(top, right, bottom, left, keyboard)`, `ui_report_window(w, h, scale)`, `ui_report_active(active)`, `ui_report_link(url)` | the environment |
| `ui_report_data_dir(path)` | the app's data directory, before `ui_start` |
| `ui_report_appearance(dark)`, `ui_report_accessibility(reader, reduce_motion, font_scale)`, `ui_report_locale(tag, rtl)` | the system's settings |
| `ui_dispatch_gamepad(pad, kind, connected)` | a gamepad connected (its PadKind) or left; `pad` is an id of the host's |
| `ui_dispatch_gamepad_button(pad, button, down)` | a PadButton went down (1) or came up (0) |
| `ui_dispatch_gamepad_axes(pad, lx, ly, rx, ry, lt, rt)` | the sticks from -1 to 1, right and down positive, and the triggers from 0 to 1, as the pad gives them: the dead zones, the triggers as buttons and the active pad are the core's |
| `ui_dispatch_input_kind(kind)` | what the person used: 0 touch, 1 a mouse that really moved or clicked, 2 a key (not one typed in a field) |
| `ui_dispatch_key(button)` | a key that stands for a PadButton (the arrows, Return as PadSouth, Escape as PadEast); 1 when the focus navigation took it, and the host then does nothing else with it. -1 asks whether the navigation is on |
| `ui_tick()` | render the frame the host scheduled |

### A RichText's runs

String prop 10, sent after the text, which holds the same words. Each run is its look, its font
file, its link and its words, separated by the byte 1F and ended by 1E. The look is
`flags,color,background,size,weight,spacing`: flags 1 italic, 2 underline, 4 strikethrough; colors
RGBA as in the other props; spacing in thousandths of a point. What is 0 or empty is the text's. An
empty prop is a plain text again. `hosts/spans.h` reads them for the native hosts,
`hosts/web/richtext.mjs` for the web.

After a call that leaves work, the bridge calls the host's `ui_host_schedule()`, and the host
calls `ui_tick()` on its next frame (`requestAnimationFrame`, a `CADisplayLink`, the
`Choreographer`). `ui_host_cancel()` drops a scheduled frame at stop.

The core also asks the host for timers (`use_interval`, `use_timeout`):
`ui_host_timer_start(token, ms, repeat)` arms one and `ui_host_timer_stop(token)` disarms it;
each tick comes back as `ui_dispatch_timer(token)`. For `use_frame` it asks for the display
clock: `ui_host_frames(1)` starts it and `ui_host_frames(0)` stops it, and each frame comes
back as `ui_dispatch_frame(time)`.

The focus navigation asks where an element is only when it has to move:
`ui_host_frame_of(id, &x, &y, &width, &height)` gives its frame in points from the window's top
left, and returns 0 when it is not on screen, 1 when it shows and 2 when a scroll around it hides
all of it.

In a dev build the hosts also carry the driver's requests (`ui agent`): see
[agents](agents.md#the-protocol).

A refused edit or toggle is answered: the core renders the input's scope again and, if the
app kept the old value, sends it back, so what the view shows stays what the app rendered.
