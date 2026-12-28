// Events back into the wasm app: 1 press, 2 change (text), 3 focus (1 or 0), 4 toggle
// (1 or 0), 5 scroll (the offset in value, the viewport's length in extra, the content's in width), 6 alert, 7 refresh,
// 9 a native view's event (the payload in text, its name in extra), 10 the browser went to a
// route (the route in text, its history index in value), 11 a node's frame (x in value, y in
// extra, then width and height), 13 hover (1 entered, 0 left), 14 a slider's value,
// 15 an answer (the request in id, its text), 16 a fetch's answer (status in value, the body
// in text, the headers in extra), 17 a pan (the phase in value, then dx, dy, vx, vy), 20 a
// long press, 21 submit (a text input's text when return is pressed), 22 an image loaded (1) or
// failed (0).
import {aria, setRole, menuItemRole, disabledAbove, applyDisabled, setMultiline, focusTrap, INPUT_MODES, ENTER_HINTS, CAPITALIZE, AUTOFILL,
  TEXT_ALIGN, applyPadding, maxLines, watchImage} from './access.mjs';
import {styleProp, accent, clips, dropImageColor, layoutMotion, appear} from './style.mjs';
export {applyLocale} from './access.mjs';
import {createRing, frameOf, reveal, RING_CSS} from './input.mjs';
export {startInput} from './input.mjs';
import {scrollProp, layoutStops, moveTo, offsetOf, viewportOf, contentOf} from './scroll.mjs';
import {textProp, showRuns} from './richtext.mjs';
import {createUpdates} from './updates.mjs';
import {createFetches} from './fetch.mjs';
import {FIELD_CSS, fieldProp, setValue, select, watchSelection} from './field.mjs';

// Style.font: a font file loaded once as its own family, with the system font behind it while
// it loads (or when it does not).
const fontFamilies = new Map();
function fontFamily(file) {
  let family = fontFamilies.get(file);
  if (!family) {
    family = `ui-font-${fontFamilies.size + 1}`;
    fontFamilies.set(file, family);
    if (typeof FontFace === 'function' && globalThis.document?.fonts) {
      const face = new FontFace(family, `url(${JSON.stringify(file)})`);
      document.fonts.add(face);
      face.load().catch(() => console.warn(`ui: font ${file} did not load`));
    }
  }
  return `${family}, system-ui, sans-serif`;
}

// The font files given so far, each with the family it was loaded as (for a prerendered page's
// @font-face rules).
export function fontFaces() {
  return [...fontFamilies].map(([file, family]) => ({file, family}));
}

// Strings into the wasm heap for a call, freed after it. ccall's 'string' copies them onto the
// wasm stack, 64 KiB, which a fetch's body or a long paste overflows.
export function withStrings(app, strings, call) {
  const pointers = strings.map(text => {
    if (text == null) return 0;
    const size = app.lengthBytesUTF8(text) + 1;
    const pointer = app._malloc(size);
    app.stringToUTF8(text, pointer, size);
    return pointer;
  });
  try { return call(...pointers); } finally { for (const pointer of pointers) if (pointer) app._free(pointer); }
}

export function uiDispatch(app, id, generation, kind = 1, text = null, value = 0, extra = 0, width = 0, height = 0, more = 0, rest = 0) {
  if (kind === 1) app._ui_dispatch(id, generation);
  else if (kind === 2) withStrings(app, [text], t => app._ui_dispatch_text(id, generation, t));
  else if (kind === 21) withStrings(app, [text], t => app._ui_dispatch_submit(id, generation, t));
  else if (kind === 26) withStrings(app, [text], t => app._ui_dispatch_link(id, generation, t));
  else if (kind === 29) app._ui_dispatch_selection(id, generation, value, extra);
  else if (kind === 22) app._ui_dispatch_image(id, generation, value);
  else if (kind === 3) app._ui_dispatch_focus(id, generation, value);
  else if (kind === 4) app._ui_dispatch_toggle(id, generation, value);
  else if (kind === 5) app._ui_dispatch_scroll(id, generation, value, extra, width);
  else if (kind === 6) app._ui_dispatch_alert(id, value);
  else if (kind === 13) app._ui_dispatch_hover(id, generation, value);
  else if (kind === 20) app._ui_dispatch_long_press(id, generation);
  else if (kind === 14) app._ui_dispatch_value(id, generation, value);
  else if (kind === 17) app._ui_dispatch_pan(id, generation, value, extra, width, height, more);
  else if (kind === 16) {
    const body = typeof text === 'string' ? new TextEncoder().encode(text) : text;
    const pointer = app._malloc(body.length + 1);
    app.HEAPU8.set(body, pointer);
    app.HEAPU8[pointer + body.length] = 0;
    try { withStrings(app, [extra], headers => app._ui_dispatch_fetch(id, value, pointer, body.length, headers)); }
    finally { app._free(pointer); }
  } else if (kind === 27) app._ui_dispatch_fetch_progress(id, value, extra, width);
  // The bytes a fetch sends, taken from the core.
  else if (kind === 28) {
    const size = app._ui_request_body_size(id), pointer = app._ui_request_body(id);
    const bytes = app.HEAPU8.slice(pointer, pointer + size);
    app._free(pointer);
    return bytes;
  }
  else if (kind === 15) withStrings(app, [text], t => app._ui_dispatch_answer(id, t));
  else if (kind === 11) app._ui_dispatch_layout(id, generation, value, extra, width, height, more, rest);
  else if (kind === 10) withStrings(app, [text], t => app._ui_dispatch_route(t, value));
  else if (kind === 9) withStrings(app, [extra, text], (name, payload) => app._ui_dispatch_view(id, generation, name, payload));
  else app._ui_dispatch_refresh(id, generation);
}

// Kinds (src/ui.esk): 0 scope, 1 column, 2 row, 3 text, 4 button, 5 text input, 6 scroll,
// 7 image, 8 pressable, 9 switch, 10 activity indicator, 11 status bar, 12 modal, 13 native
// view, 14 screen.
const TAGS = {3: 'span', 4: 'button', 5: 'input', 7: 'img', 9: 'input', 15: 'input'};
// The Easing members as CSS timing functions; spring overshoots a little, as the native hosts'.
const EASINGS = ['ease-in-out', 'ease-out', 'ease-in', 'linear', 'cubic-bezier(0.34, 1.56, 0.64, 1)'];
// An edge offset that is not set (kUnset in src/core/state.esk).
const UNSET = -1000000;
const CONTAINERS = new Set([0, 1, 2, 6, 8, 12, 14]);
const ALIGN = {1: 'flex-start', 2: 'center', 3: 'flex-end', 4: 'stretch'};
const JUSTIFY = {1: 'flex-start', 2: 'center', 3: 'flex-end', 4: 'space-between', 5: 'space-around'};
// The ring turns inside the node, so the node keeps its box for layout.
// Every node is a containing block for its absolute children, as in Yoga; the classes after
// this rule (a modal's fixed layer) take precedence.
const SPINNER_CSS = '[data-ui-id] { position: relative; } textarea[data-ui-id] { font: inherit; }' +
  '@keyframes ui-spin { to { transform: rotate(360deg); } }' +
  '.ui-spinner { position: relative; width: 20px; height: 20px; }' +
  '.ui-spinner::after { content: ""; position: absolute; inset: 0; box-sizing: border-box; border-radius: 50%;' +
  ' border: 2px solid #c5cedd; border-top-color: #4a6fa5; animation: ui-spin .8s linear infinite; }' +
  '.ui-spinner[data-animating="false"]::after { visibility: hidden; animation: none; }' +
  '.ui-refresh { position: absolute; top: 8px; left: calc(50% - 10px); z-index: 1; display: none; }' +
  '.ui-refresh[data-animating="true"] { display: block; }' +
  '.ui-modal { position: fixed; inset: 0; z-index: 1000; background: rgba(0, 0, 0, .4); }' +
  '.ui-alert { border: 0; border-radius: 12px; padding: 1rem 1.25rem; min-width: 16rem; font: inherit; }' +
  '.ui-alert p { margin: .5rem 0 1rem; } .ui-alert div { display: flex; gap: .5rem; justify-content: flex-end; }' +
  // An image that failed (watchImage) is drawn as a transparent pixel: only its background shows.
  'img[data-ui-failed] { content: url("data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7"); }' + FIELD_CSS;

// An RGBA color (0: the platform's default) as CSS.
function cssColor(value) {
  const v = value >>> 0;
  if (v === 0) return '';
  return `rgba(${v >>> 24}, ${(v >>> 16) & 255}, ${(v >>> 8) & 255}, ${(v & 255) / 255})`;
}

// A commit's fingerprint: FNV-1a over its mutations, as hex. The prerendered page
// (hosts/web/prerender.mjs) carries its first commit's, and the host adopts the page's nodes
// only when its own first commit has the same.
export function fingerprint(mutations) {
  let hash = 0x811c9dc5;
  for (const m of mutations) {
    const line = `${m.op},${m.id},${m.generation},${m.kind},${m.parent},${m.before},${m.name ?? ''},${m.text ?? ''}\n`;
    for (let i = 0; i < line.length; i++) hash = Math.imul(hash ^ line.charCodeAt(i), 0x01000193) >>> 0;
  }
  return hash.toString(16).padStart(8, '0');
}

// A deliberately small synchronous renderer shared by the demos and browser tests.
// dispatch(id, generation, kind, text, value, extra), with the kinds of uiDispatch.
// `views` maps a NativeView type to its factory: create(emit) returns {element, set(name,
// value), dispose()} (set and dispose optional); emit(name, payload) sends the view's events.
// A root holding a prerendered first frame (data-ui-prerender, its fingerprint) is adopted by
// the first commit when that commit's fingerprint is the same: each node takes the element
// with its id instead of a new one. Otherwise the prerendered content is dropped first.
// `host.prerender` says which ('adopted', 'replaced', or null with none), and so does the
// root's data-ui-prerender afterwards.
export function createHost(root, dispatch, views = {}) {
  const nodes = new Map();
  // The prerendered elements by node id while the first commit adopts them.
  let adopting = null;
  // The elements this commit's scrolls move to (command 14).
  const reveals = [];
  // The scrolls this commit moves (command 15).
  const moves = [];
  // The selections it asks for (command 17).
  const picks = [];
  // The input the app focused in this commit (prop 3).
  let wantsFocus = 0;
  // A native view's instance by node id.
  const natives = new Map();
  // The nodes whose frame the app listens to (ui_on_layout), with the frame last reported.
  const layouts = new Map();
  // Pan listeners (ui_on_pan): a drag past a few pixels, then captured. A press that does
  // not move stays a click; the click after a drag is swallowed. Vertical touch drags scroll
  // the page (touch-action: pan-y).
  function pan(node, on) {
    node.style.touchAction = on ? 'pan-y' : '';
    // The listeners stay, and do nothing while it is off.
    const listens = node.uiPan !== undefined;
    node.uiPan = on;
    if (!on || listens) return;
    let start = null, began = false, samples = [];
    const send = (phase, e) => {
      const dx = Math.round(e.clientX - start.x), dy = Math.round(e.clientY - start.y);
      let vx = 0, vy = 0;
      if (samples.length > 1) {
        const [t0, x0, y0] = samples[0], [t1, x1, y1] = samples[samples.length - 1];
        const dt = Math.max(1, t1 - t0) / 1000;
        vx = Math.round((x1 - x0) / dt); vy = Math.round((y1 - y0) / dt);
      }
      dispatch(...ids(node), 17, null, phase, dx, dy, vx, vy);
    };
    node.addEventListener('pointerdown', e => {
      if (!node.uiPan || e.button > 0) return;
      start = {x: e.clientX, y: e.clientY}; began = false; samples = [[e.timeStamp, e.clientX, e.clientY]];
    });
    node.addEventListener('pointermove', e => {
      if (!start) return;
      samples.push([e.timeStamp, e.clientX, e.clientY]);
      if (samples.length > 5) samples.shift();
      if (!began && Math.hypot(e.clientX - start.x, e.clientY - start.y) < 6) return;
      // Captured only once it is a drag, so a press keeps its click target.
      if (!began) { began = true; node.setPointerCapture?.(e.pointerId); send(0, e); }
      send(1, e);
    });
    const finish = cancelled => e => {
      if (!start) return;
      if (began) { send(cancelled ? 3 : 2, e); node.uiPanned = true; }
      start = null;
    };
    node.addEventListener('pointerup', finish(false));
    node.addEventListener('pointercancel', finish(true));
    node.addEventListener('click', e => {
      if (node.uiPanned) { node.uiPanned = false; e.stopPropagation(); e.preventDefault(); }
    }, true);
  }
  // A linear gradient (Style.gradient) from the background color to the end color.
  function paintGradient(node, s) {
    if (!node.uiTo) { s.backgroundImage = ''; return; }
    const from = node.uiFrom ? cssColor(node.uiFrom) : 'transparent';
    s.backgroundImage = `linear-gradient(${node.uiAngle ?? 180}deg, ${from}, ${cssColor(node.uiTo)})`;
  }
  // Long press listeners (ui_on_long_press): a pointer held 500 ms, or a right click; the
  // click that ends a long press is not a press.
  function longPress(node, on) {
    if (on && !node.uiLong) {
      let timer = 0;
      const cancel = () => { clearTimeout(timer); timer = 0; };
      const fire = () => { timer = 0; node.uiLongPressed = true; dispatch(...ids(node), 20); };
      node.uiLong = {
        down: e => { if (e.button === 0 || e.button === undefined) { cancel(); timer = setTimeout(fire, 500); } },
        cancel,
        // A right click is a long press unless the app turned it off (prop 49 = 2).
        menu: e => { if (!node.uiRightClick) return; e.preventDefault(); cancel(); dispatch(...ids(node), 20); },
        click: e => { if (node.uiLongPressed) { node.uiLongPressed = false; e.stopPropagation(); e.preventDefault(); } },
      };
      node.addEventListener('pointerdown', node.uiLong.down);
      for (const name of ['pointerup', 'pointerleave', 'pointercancel']) node.addEventListener(name, node.uiLong.cancel);
      node.addEventListener('contextmenu', node.uiLong.menu);
      node.addEventListener('click', node.uiLong.click, true);
    } else if (!on && node.uiLong) {
      node.uiLong.cancel();
      node.removeEventListener?.('pointerdown', node.uiLong.down);
      for (const name of ['pointerup', 'pointerleave', 'pointercancel']) node.removeEventListener?.(name, node.uiLong.cancel);
      node.removeEventListener?.('contextmenu', node.uiLong.menu);
      node.removeEventListener?.('click', node.uiLong.click, true);
      node.uiLong = null;
    }
  }
  // Hover listeners (ui_on_hover): a pointer entering and leaving the node.
  function hover(node, on) {
    if (on && !node.uiHover) {
      node.uiHover = [() => dispatch(...ids(node), 13, null, 1), () => dispatch(...ids(node), 13, null, 0)];
      node.addEventListener('mouseenter', node.uiHover[0]);
      node.addEventListener('mouseleave', node.uiHover[1]);
    } else if (!on && node.uiHover) {
      node.removeEventListener?.('mouseenter', node.uiHover[0]);
      node.removeEventListener?.('mouseleave', node.uiHover[1]);
      node.uiHover = null;
    }
  }
  function reportLayouts() {
    for (const [id, last] of layouts) {
      const node = nodes.get(id);
      if (!node || node.offsetWidth === undefined) continue;
      const box = node.getBoundingClientRect?.() ?? {left: 0, top: 0};
      const frame = [node.offsetLeft, node.offsetTop, node.offsetWidth, node.offsetHeight, Math.round(box.left), Math.round(box.top)];
      if (last && frame.every((v, i) => v === last[i])) continue;
      layouts.set(id, frame);
      dispatch(...ids(node), 11, null, ...frame);
    }
  }
  if (typeof addEventListener === 'function') {
    addEventListener('resize', () => { reportLayouts(); checkScrolls(); });
    // Scrolling moves what is inside in the window: positions are checked again.
    addEventListener('scroll', () => { if (layouts.size) reportLayouts(); }, true);
  }
  function mountNative(node, type) {
    natives.get(Number(node.dataset.uiId))?.dispose?.();
    node.replaceChildren();
    const factory = views[type];
    if (!factory) { console.warn(`ui: no native view registered as ${type}`); return; }
    const emit = (name, payload = '') => dispatch(...ids(node), 9, String(payload), 0, String(name));
    const instance = factory.create(emit);
    instance.element.style.width = '100%';
    instance.element.style.height = '100%';
    instance.element.style.boxSizing = 'border-box';
    node.appendChild(instance.element);
    natives.set(Number(node.dataset.uiId), instance);
  }
  let rootId;
  const pending = [];
  if (document.head && !document.getElementById('ui-spinner-css')) {
    const style = document.createElement('style');
    style.id = 'ui-spinner-css';
    style.textContent = SPINNER_CSS + RING_CSS;
    document.head.appendChild(style);
  }
  // The innermost element matching `selector` that listens, from the event's target up: a
  // row or a text inside a pressable is the pressable's.
  const listening = (event, selector) => {
    for (let node = event.target.closest?.(selector); node && root.contains(node); node = node.parentElement?.closest(selector)) {
      if (node.dataset.listening === 'true') return node;
    }
    return null;
  };
  const kindOf = node => Number(node.dataset.kind);
  // Open modals, newest last: Escape asks the newest to close.
  const modals = [];
  const trap = focusTrap();
  const motion = layoutMotion(nodes, EASINGS);
  const ring = createRing(announce);
  if (typeof document.addEventListener === 'function') {
    document.addEventListener('keydown', event => {
      const modal = modals.at(-1);
      if (event.key === 'Escape' && modal && modal.dataset.listening === 'true') dispatch(...ids(modal), 1);
    });
  }
  const ids = node => [Number(node.dataset.uiId), Number(node.dataset.generation)];
  // A press goes to the innermost button or pressable; a switch reports through change.
  root.addEventListener('click', event => {
    const node = listening(event, 'button[data-ui-id], div[data-ui-id]');
    if (node && (kindOf(node) === 4 || kindOf(node) === 8)) dispatch(...ids(node), 1);
    // A click on a modal's backdrop (outside its content) asks it to close.
    const target = event.target;
    if (target?.dataset?.kind === '12' && target.dataset.listening === 'true') dispatch(...ids(target), 1);
  });
  root.addEventListener('keydown', event => {
    // Return in a one-line field with a submit listener (prop 72): ui_on_submit.
    const field = listening(event, 'input[data-ui-id]');
    if (field && kindOf(field) === 5 && field.dataset.submit === 'true' && event.key === 'Enter' && !event.isComposing) {
      event.preventDefault();
      dispatch(...ids(field), 21, field.value);
      return;
    }
    const node = listening(event, 'div[data-ui-id]');
    if (node && kindOf(node) === 8 && (event.key === 'Enter' || event.key === ' ')) {
      event.preventDefault();
      dispatch(...ids(node), 1);
    }
  });
  root.addEventListener('input', event => {
    const input = listening(event, 'input[data-ui-id], textarea[data-ui-id]');
    if (input && kindOf(input) === 5) dispatch(...ids(input), 2, input.value);
    if (input && kindOf(input) === 15) dispatch(...ids(input), 14, null, Number(input.value));
  });
  watchSelection((node, start, end) => { if (root.contains(node)) dispatch(...ids(node), 29, null, start, end); });
  root.addEventListener('change', event => {
    const input = listening(event, 'input[data-ui-id]');
    if (input && kindOf(input) === 9) dispatch(...ids(input), 4, null, input.checked ? 1 : 0);
  });
  // Scroll does not bubble: listen in the capture phase. A virtual list also hears its
  // viewport once it is laid out.
  const reportScroll = node => dispatch(...ids(node), 5, null, Math.round(offsetOf(node)), Math.round(viewportOf(node)), Math.round(contentOf(node)));
  // Tells it again when its length or its content's changed since.
  const checkScroll = node => {
    layoutStops(node);
    const lengths = `${viewportOf(node)} ${contentOf(node)}`;
    if (node.dataset.listening !== 'true' || node.uiLengths === lengths) return;
    node.uiLengths = lengths;
    reportScroll(node);
  };
  const scrolls = new Set();
  const checkScrolls = () => { for (const node of scrolls) if (node.isConnected) checkScroll(node); };
  root.addEventListener('scroll', event => {
    const node = event.target;
    if (node.dataset && kindOf(node) === 6 && node.dataset.listening === 'true') reportScroll(node);
  }, true);
  root.addEventListener('focusin', event => {
    const input = listening(event, 'input[data-ui-id], textarea[data-ui-id]');
    if (input && kindOf(input) === 5) dispatch(...ids(input), 3, null, 1);
  });
  root.addEventListener('focusout', event => {
    const input = listening(event, 'input[data-ui-id], textarea[data-ui-id]');
    if (input && kindOf(input) === 5) dispatch(...ids(input), 3, null, 0);
  });
  function parentNode(id) {
    if (nodes.has(id)) return nodes.get(id);
    if (rootId === undefined) { rootId = id; return root; }
    if (id === rootId) return root;
    throw new Error(`unknown parent ${id}`);
  }
  function create(m) {
    let node = adopting?.get(m.id);
    if (node && node.tagName === (TAGS[m.kind] ?? 'div').toUpperCase() && node.dataset.kind === String(m.kind)) {
      // What the renderer added inside an element, not a node of its own (a refresh
      // indicator), is made again by the props that follow.
      for (const child of [...node.children]) if (!child.dataset.uiId) child.remove();
    } else node = document.createElement(TAGS[m.kind] ?? 'div');
    node.dataset.uiId = m.id;
    node.dataset.generation = m.generation;
    node.dataset.kind = m.kind;
    // Yoga's defaults, as react-native-web sets them: sizes include padding, items do not
    // shrink, and their minimum size is zero.
    node.style.boxSizing = 'border-box';
    node.style.flexShrink = '0';
    node.style.minWidth = '0';
    node.style.minHeight = '0';
    node.style.margin = '0';
    if (CONTAINERS.has(m.kind)) {
      node.style.display = 'flex';
      node.style.flexDirection = m.kind === 2 ? 'row' : 'column';
      node.style.gap = '8px';
      if (m.kind === 6) { node.style.overflow = 'auto'; node.style.flexShrink = '1'; scrolls.add(node); }
      // The core keeps a virtual list's place itself; the native hosts have no anchoring either.
      if (m.kind === 6) node.style.overflowAnchor = 'none';
    }
    if (m.kind === 5) node.type = 'text';
    // A word longer than its line breaks inside it rather than running out of the box.
    if (m.kind === 3) node.style.overflowWrap = 'anywhere';
    // An image that cannot be loaded shows nothing (not the browser's broken icon and its alt
    // text), and tells the app when it listens (prop 84).
    if (m.kind === 7) watchImage(node, (id, generation, loaded) => dispatch(id, generation, 22, null, loaded ? 1 : 0));
    if (m.kind === 15) { node.type = 'range'; node.step = '1'; }
    if (m.kind === 8) { node.setAttribute('role', 'button'); node.tabIndex = 0; node.style.cursor = 'pointer'; }
    if (m.kind === 9) { node.type = 'checkbox'; node.setAttribute('role', 'switch'); }
    if (m.kind === 10) { node.className = 'ui-spinner'; node.setAttribute('role', 'progressbar'); }
    if (m.kind === 11) node.style.display = 'none';
    if (m.kind === 13) clips(node, 'native', 1);
    if (m.kind === 12) { node.className = 'ui-modal'; node.setAttribute('role', 'dialog'); node.setAttribute('aria-modal', 'true'); modals.push(node); }
    // The role the kind gives, for when Style.role goes back to RoleNone.
    node.uiRole = node.getAttribute?.('role') ?? null;
    nodes.set(m.id, node);
  }
  // String props 6 and 7: a container with grid columns or rows is a CSS grid. Track sizes
  // in points are CSS pixels.
  function gridTracks(node, which, text) {
    const tracks = (text || '').trim().split(/\s+/).filter(Boolean).map(t => /^\d+(\.\d+)?$/.test(t) ? `${t}px` : t).join(' ');
    if (which === 6) node.style.gridTemplateColumns = tracks; else node.style.gridTemplateRows = tracks;
    if (CONTAINERS.has(kindOf(node))) node.style.display = node.style.gridTemplateColumns || node.style.gridTemplateRows ? 'grid' : 'flex';
  }
  // Int props: the code in kind, the value in before. Leaf views keep their platform
  // control padding and gap.
  function prop(node, code, value) {
    const container = CONTAINERS.has(kindOf(node));
    const px = v => v ? `${v}px` : '';
    const s = node.style;
    if (styleProp(node, code, value) || textProp(node, code, value) || scrollProp(node, code, value) || fieldProp(node, code, value, cssColor) || ring.prop(node, code, value, cssColor)) return;
    switch (code) {
      case 1: if (container) s.gap = `${value}px`; break;
      case 2: case 73: case 74: case 75: case 76:
        // The padding, and a side's own (kUnset: the padding's).
        if (container || kindOf(node) === 3 || kindOf(node) === 4 || kindOf(node) === 5) applyPadding(node, code, value);
        break;
      case 77: s.marginTop = px(value); break;
      case 78: s.marginRight = px(value); break;
      case 79: s.marginBottom = px(value); break;
      case 80: s.marginLeft = px(value); break;
      case 81: s.textAlign = TEXT_ALIGN[value] ?? ''; break;
      case 82: maxLines(node, value); break;
      case 83: node.uiShrink = value; applyShrink(node); break;
      case 84: node.uiListens = value !== 0; break;
      case 3:
        // At the end of the commit: a new input is not in the page yet.
        if (value) wantsFocus = Number(node.dataset.uiId); else { if (wantsFocus === Number(node.dataset.uiId)) wantsFocus = 0; node.blur(); }
        break;
      case 4: s.width = px(value); ratioAlign(s); break;
      case 5: s.height = px(value); ratioAlign(s); break;
      case 6:
        // A growing child also shrinks to its parent, so a scroll under it stays in the window.
        s.flexGrow = value ? String(value) : '';
        node.uiGrow = value;
        applyShrink(node);
        break;
      case 7: s.flexWrap = value ? 'wrap' : ''; break;
      case 8:
        s.backgroundColor = !value && node.uiBlur ? 'color-mix(in srgb, Canvas 65%, transparent)' : cssColor(value);
        node.uiFrom = value; paintGradient(node, s); break;
      case 50: node.uiTo = value; paintGradient(node, s); break;
      case 53: case 54: case 55: case 56: {
        // A grid item's lines (from 1, 0: auto) and spans.
        const at = node.uiGrid || (node.uiGrid = [0, 0, 0, 0]);
        at[code - 53] = value;
        const line = (start, span) => start || span > 1 ? `${start || 'auto'} / span ${Math.max(1, span)}` : '';
        s.gridColumn = line(at[0], at[1]);
        s.gridRow = line(at[2], at[3]);
        break;
      }
      case 52: {
        // Frosted glass: the backdrop blurred, under the page's own color where the element has
        // no background.
        const filter = value ? `blur(${value}px) saturate(180%)` : '';
        s.backdropFilter = filter; s.webkitBackdropFilter = filter;
        node.uiBlur = value;
        if (!node.uiFrom) s.backgroundColor = value ? 'color-mix(in srgb, Canvas 65%, transparent)' : '';
        break;
      }
      case 51: node.uiAngle = value; paintGradient(node, s); break;
      case 57: setRole(node, value); break;
      case 58: aria(node, 'aria-checked', value ? ['false', 'true', 'mixed'][value - 1] : null); menuItemRole(node); break;
      case 59: {
        const role = node.getAttribute?.('role');
        aria(node, 'aria-selected', value ? 'true' : role === 'tab' || role === 'option' ? 'false' : null);
        break;
      }
      case 60: aria(node, 'aria-expanded', value ? String(value === 2) : null); break;
      case 61: node.uiDisabled = value !== 0; applyDisabled(node, root); break;
      case 62: case 63: case 64: {
        // A range, when the maximum is above the minimum.
        const range = node.uiRange ??= {62: 0, 63: 0, 64: 0};
        range[code] = value;
        const on = range[64] > range[63];
        aria(node, 'aria-valuenow', on ? String(range[62]) : null);
        aria(node, 'aria-valuemin', on ? String(range[63]) : null);
        aria(node, 'aria-valuemax', on ? String(range[64]) : null);
        break;
      }
      case 65: node.uiSecure = value !== 0; if (node.tagName === 'INPUT') node.type = value ? 'password' : 'text'; break;
      case 66: aria(node, 'inputmode', INPUT_MODES[value] ?? null); break;
      case 67: aria(node, 'enterkeyhint', ENTER_HINTS[value] ?? null); break;
      case 68: {
        const next = setMultiline(node, value !== 0, nodes);
        if (next === node) break;
        // The listeners of the element it replaces, on the new one.
        const {uiPan, uiLong, uiHover} = node;
        for (const key of ['uiPan', 'uiLong', 'uiHover']) delete next[key];
        if (uiPan) pan(next, true);
        if (uiLong) longPress(next, true);
        if (uiHover) hover(next, true);
        break;
      }
      case 69: aria(node, 'autocapitalize', CAPITALIZE[value] ?? null); break;
      case 70: aria(node, 'autocorrect', value ? null : 'off'); node.spellcheck = value !== 0; break;
      case 71: aria(node, 'autocomplete', AUTOFILL[value] ?? null); break;
      case 72: node.dataset.submit = String(value !== 0); break;
      case 9: s.color = cssColor(value); if (kindOf(node) === 9 || kindOf(node) === 15) accent(node, cssColor(value)); break;
      case 10: s.fontSize = px(value); break;
      case 11: s.fontWeight = value ? String(value) : ''; break;
      case 12: s.borderWidth = px(value); s.borderStyle = value ? 'solid' : ''; break;
      case 13: s.borderColor = cssColor(value); break;
      case 14: s.borderRadius = px(value); clips(node, 'radius', value); break;
      case 15: s.opacity = value === 100 ? '' : String(value / 100); break;
      case 16: s.alignItems = ALIGN[value] ?? ''; break;
      case 17: s.justifyContent = JUSTIFY[value] ?? ''; break;
      case 18: node.checked = value !== 0; node.setAttribute('aria-checked', String(value !== 0)); break;
      case 19: node.dataset.animating = String(value !== 0); node.setAttribute('aria-busy', String(value !== 0)); break;
      case 20: case 21: break;  // the status bar: nothing to draw in a page
      case 22: refresh(node, value !== 0); break;
      case 23: s.display = value ? 'flex' : 'none'; break;  // a screen under the top is hidden
      case 31: hover(node, value !== 0); break;
      case 49: longPress(node, value !== 0); node.uiRightClick = value === 1; break;
      case 41: pan(node, value !== 0); break;
      case 42: s.minWidth = value ? `${value}px` : '0'; break;
      case 43: s.maxWidth = value ? `${value}px` : ''; break;
      case 44: s.minHeight = value ? `${value}px` : '0'; break;
      case 45: s.maxHeight = value ? `${value}px` : ''; break;
      case 47: s.objectFit = value ? 'cover' : ''; break;
      case 48: s.imageRendering = value ? 'pixelated' : ''; break;
      case 46: s.boxShadow = value ? `0 ${value / 2}px ${value * 2}px rgba(17, 24, 39, 0.14), 0 1px 2px rgba(17, 24, 39, 0.06)` : ''; break;
      case 35: case 36: case 37: case 38: {
        // Transforms: translate in points, scale in percent, rotate in degrees.
        const t = node.uiTransform ??= {35: 0, 36: 0, 37: 100, 38: 0};
        t[code] = value;
        const identity = !t[35] && !t[36] && t[37] === 100 && !t[38];
        s.transform = identity ? '' : `translate(${t[35]}px, ${t[36]}px) scale(${t[37] / 100}) rotate(${t[38]}deg)`;
        break;
      }
      case 39: case 40: {
        // A transition for opacity, the transforms and the colors.
        const m = node.uiMotion ??= {39: 0, 40: 0};
        m[code] = value;
        const ease = EASINGS[m[40]] ?? EASINGS[0];
        s.transition = m[39] ? ['opacity', 'transform', 'background-color', 'color', 'border-color']
          .map(p => `${p} ${m[39]}ms ${ease}`).join(', ') : '';
        break;
      }
      case 32: if (node.value !== String(value)) node.value = String(value); break;
      case 33: node.min = String(value); break;
      case 34: node.max = String(value); break;
      case 30: if (value) layouts.set(Number(node.dataset.uiId), null); else layouts.delete(Number(node.dataset.uiId)); break;
      case 24: s.position = value ? 'absolute' : ''; break;
      case 25: s.left = value === UNSET ? '' : `${value}px`; break;
      case 26: s.top = value === UNSET ? '' : `${value}px`; break;
      case 27: s.right = value === UNSET ? '' : `${value}px`; break;
      case 28: s.bottom = value === UNSET ? '' : `${value}px`; break;
      // Yoga sizes a stretched child from its ratio; CSS would stretch it, so it starts.
      case 29: s.aspectRatio = value ? String(value / 1000) : ''; ratioAlign(s); break;
      default: throw new Error(`unknown prop ${code}`);
    }
  }
  // Style.shrink, or what a growing child and a scroll have; other items do not shrink.
  function applyShrink(node) {
    node.style.flexShrink = String(node.uiShrink || (node.uiGrow > 0 || kindOf(node) === 6 ? 1 : 0));
  }
  // An aspect ratio gives one side from the other. With one side set, the parent must not
  // stretch the other (Yoga lets the ratio win); with neither, the stretched side is the one
  // given and CSS works the other out.
  function ratioAlign(s) { s.alignSelf = s.aspectRatio && (s.height || s.width) ? 'flex-start' : ''; }
  // Pull to refresh: a wheel or drag upward at the top of the scroll, past a threshold, once
  // per gesture; the indicator sits over the top of the content.
  function refresh(node, on) {
    if (!node.uiRefresh) {
      const spinner = document.createElement('div');
      spinner.className = 'ui-spinner ui-refresh';
      node.insertBefore(spinner, node.firstChild);
      node.uiRefresh = spinner;
      let pulled = 0, touchY = null;
      const pull = amount => {
        if (node.scrollTop > 0 || node.uiRefresh.dataset.animating === 'true') { pulled = 0; return; }
        pulled += amount;
        if (pulled > 80) { pulled = 0; dispatch(...ids(node), 7); }
      };
      node.addEventListener('wheel', event => { if (event.deltaY < 0) pull(-event.deltaY); else pulled = 0; });
      node.addEventListener('touchstart', event => { touchY = event.touches[0].clientY; pulled = 0; });
      node.addEventListener('touchmove', event => {
        if (touchY !== null) { pull(event.touches[0].clientY - touchY); touchY = event.touches[0].clientY; }
      });
      node.addEventListener('touchend', () => { touchY = null; pulled = 0; });
    }
    node.uiRefresh.dataset.animating = String(on);
  }

  // Commands: 1 an alert (title, message, buttons), 2 open a URL.
  function command(c) {
    if (c.command === 1) {
      const [title, message, ...buttons] = c.strings;
      const dialog = document.createElement('dialog');
      dialog.className = 'ui-alert';
      const heading = document.createElement('strong');
      heading.textContent = title;
      const text = document.createElement('p');
      text.textContent = message;
      const row = document.createElement('div');
      let answered = false;
      const answer = index => {
        if (answered) return;
        answered = true;
        dialog.close(); dialog.remove();
        dispatch(c.request, 0, 6, null, index);
      };
      buttons.forEach((name, index) => {
        const button = document.createElement('button');
        button.textContent = name;
        button.addEventListener('click', () => answer(index));
        row.appendChild(button);
      });
      dialog.addEventListener('cancel', () => answer(-1));
      dialog.append(heading, text, row);
      document.body.appendChild(dialog);
      dialog.showModal();
    } else if (c.command === 2) { if (c.strings[0] !== 'app-settings:') window.open(c.strings[0], '_blank', 'noopener'); }
    else if (c.command === 4) document.activeElement?.blur?.();
    else if (c.command === 5) {
      const [text, url] = c.strings;
      if (navigator.share) navigator.share({text: text || undefined, url: url || undefined}).catch(() => {});
      else copy([text, url].filter(Boolean).join(' '));
    } else if (c.command === 6) copy(c.strings[0]);
    else if (c.command === 7) {
      const answer = text => dispatch(c.request, 0, 15, text ?? '');
      if (navigator.clipboard?.readText) navigator.clipboard.readText().then(answer, () => answer(copied));
      else answer(copied);
    } else if (c.command === 8) navigator.vibrate?.([10, 15, 25, 40, 20, 30, 40][Number(c.strings[0])] ?? 10);
    else if (c.command === 9) announce(c.strings[0]);
    else if (c.command === 11) { if (c.strings[0] === '1') splashHeld = splashElement() !== null; else hideSplash(); }
    else if (c.command === 10) fetches.start(c.request, c.strings);
    else if (c.command === 16) fetches.about(c.request, c.strings[0]);
    else if (c.command === 3) navigate(c.strings);
    else if (c.command === 12) update(c);
    // Once the commit is applied: the element may be new.
    else if (c.command === 14) reveals.push(c.strings);
    else if (c.command === 15) moves.push(c.strings);
    else if (c.command === 17) picks.push(c.strings);
  }
  const update = createUpdates(dispatch, () => base());
  const fetches = createFetches((request, status, body, headers) => dispatch(request, 0, 16, body, status, headers),
    (request, receiving, done, total) => dispatch(request, 0, 27, null, receiving ? 1 : 0, done, total),
    request => dispatch(request, 0, 28));
  // The page's URL follows the app's first Navigator: routes are paths under the page's
  // <base> ("/tasks/42" is BASE + "tasks/42"), and each history entry keeps its index in the
  // router's stack, which the browser's back and forward report.
  const hasHistory = typeof history !== 'undefined' && typeof location !== 'undefined';
  const base = () => new URL(document.baseURI).pathname;
  // `ui agent`'s page keeps its #ui-agent:WxH hash on every route: the agent finds the page by
  // it, and the page takes its window's size from it (app.html).
  const agentHash = () => (location.hash.startsWith('#ui-agent') ? location.hash : '');
  const toURL = route => base() + route.replace(/^\/+/, '') + agentHash();
  let historyIndex = 0;
  function route() {
    if (!hasHistory) return '/';
    const prefix = base();
    let path = location.pathname.startsWith(prefix) ? '/' + location.pathname.slice(prefix.length) : location.pathname;
    // The page file itself (a host or a server that opens .../index.html) is its directory's route.
    if (path.endsWith('/index.html')) path = path.slice(0, -'index.html'.length);
    return path + location.search;
  }
  function navigate([mode, ...routes]) {
    if (!hasHistory) return;
    if (mode === 'push') history.pushState({ui: ++historyIndex}, '', toURL(routes[0]));
    else if (mode === 'replace') history.replaceState({ui: historyIndex}, '', toURL(routes[0]));
    else if (mode === 'back') history.back();
    else if (mode === 'reset') {
      historyIndex = 0;
      history.replaceState({ui: 0}, '', toURL(routes[0]));
      for (const next of routes.slice(1)) history.pushState({ui: ++historyIndex}, '', toURL(next));
    }
  }
  if (hasHistory && typeof addEventListener === 'function') {
    addEventListener('popstate', event => {
      historyIndex = event.state?.ui ?? 0;
      dispatch(0, 0, 10, route(), historyIndex);
    });
  }
  // The clipboard, kept here too where the page may not read it (no permission, no API).
  let copied = '';
  function copy(text) {
    copied = text;
    navigator.clipboard?.writeText?.(text).catch(() => {});
  }
  // Announcements for a screen reader: a polite live region.
  let live;
  function announce(text) {
    if (!live) {
      live = document.createElement('div');
      live.setAttribute('aria-live', 'polite');
      Object.assign(live.style, {position: 'absolute', width: '1px', height: '1px', overflow: 'hidden', clip: 'rect(0 0 0 0)'});
      document.body?.appendChild(live);
    }
    live.textContent = '';
    setTimeout(() => { live.textContent = text; }, 50);
  }
  // The first commit: adopt the prerendered nodes when it is the commit they were made from,
  // else drop them.
  function adopt() {
    const expected = root.dataset?.uiPrerender;
    if (!expected || expected === 'adopted' || expected === 'replaced') return;
    if (fingerprint(pending) === expected) {
      adopting = new Map();
      for (const element of root.querySelectorAll('[data-ui-id]')) adopting.set(Number(element.dataset.uiId), element);
      self.prerender = 'adopted';
    } else {
      root.replaceChildren();
      self.prerender = 'replaced';
    }
    root.dataset.uiPrerender = self.prerender;
    delete root.dataset.uiRoute;
  }
  const self = {
    nodes,
    command,
    frameOf: id => frameOf(nodes.get(id)),
    route,
    prerender: null,
    apply(mutation) { pending.push(mutation); },
    commit() {
      if (rootId === undefined && nodes.size === 0) adopt();
      motion.snapshot();
      for (const m of pending) {
        if (m.op === 1) {
          if (nodes.has(m.id)) throw new Error(`duplicate node ${m.id}`);
          create(m);
          continue;
        }
        const node = nodes.get(m.id);
        // The synthetic root has no host view.
        if (!node && m.op === 6 && m.id === rootId) { rootId = undefined; continue; }
        if (!node) throw new Error(`unknown node ${m.id}`);
        if (m.op === 2) prop(node, m.kind, m.before);
        else if (m.op === 3 && kindOf(node) === 5) setValue(node, m.text);
        else if (m.op === 3) { if (node.textContent !== m.text) node.textContent = m.text; }
        else if (m.op === 9 && m.kind === 4) mountNative(node, m.text);
        else if (m.op === 11) natives.get(m.id)?.set?.(m.name, m.text);
        else if (m.op === 9 && m.kind === 5) node.style.fontFamily = m.text ? fontFamily(m.text) : '';
        else if (m.op === 9 && (m.kind === 6 || m.kind === 7)) gridTracks(node, m.kind, m.text);
        else if (m.op === 9 && m.kind === 10) showRuns(node, m.text, {cssColor, fontFamily, press: link => dispatch(...ids(node), 26, link)});
        else if (m.op === 9 && m.kind === 8) aria(node, 'aria-valuetext', m.text || null);
        else if (m.op === 9 && m.kind === 9) aria(node, 'aria-description', m.text || null);
        else if (m.op === 9) {
          // String props: 1 label (an image's alt text), 2 placeholder, 3 image source.
          // An image that failed keeps its words in aria-label until a source loads (watchImage).
          const failed = kindOf(node) === 7 && node.dataset.uiFailed === '1';
          if (m.kind === 1 && failed) node.uiAlt = m.text || '';
          const name = m.kind === 1 ? (kindOf(node) === 7 && !failed ? 'alt' : 'aria-label') : m.kind === 2 ? 'placeholder' : 'src';
          if (!m.text) node.removeAttribute(name);
          else if (node.getAttribute?.(name) !== m.text) node.setAttribute(name, m.text);
        } else if (m.op === 4 || m.op === 5) {
          const parent = parentNode(m.parent), before = m.before ? nodes.get(m.before) : null;
          // An adopted node is in its place already: moving it would reset its state.
          if (node.parentNode !== parent || node.nextSibling !== before) parent.insertBefore(node, before);
          if (parent !== root && disabledAbove(parent, root)) applyDisabled(node, root);
        } else if (m.op === 6) {
          natives.get(m.id)?.dispose?.(); natives.delete(m.id); layouts.delete(m.id); scrolls.delete(node);
          dropImageColor(node);
          node.remove(); nodes.delete(m.id);
          if (modals.includes(node)) modals.splice(modals.indexOf(node), 1);
        }
        else if (m.op === 7 || m.op === 8) {
          node.dataset.listening = String(m.op === 7);
          if (m.op === 8) node.uiLengths = null;
        }
        else throw new Error(`unknown operation ${m.op}`);
      }
      pending.length = 0;
      adopting = null;
      motion.play();
      for (const modal of modals) if (modal.isConnected) appear(modal);
      ring.settle(wantsFocus !== 0);
      if ((modals.length || trap.active) && typeof document.body !== 'undefined') trap.update(modals);
      if (wantsFocus) { nodes.get(wantsFocus)?.focus(); wantsFocus = 0; }
      for (const [id, margin] of reveals.splice(0)) reveal(nodes.get(Number(id)), Number(margin));
      for (const [id, from, to] of picks.splice(0)) select(nodes.get(Number(id)), Number(from), Number(to));
      for (const [id, to, animated] of moves.splice(0)) {
        const node = nodes.get(Number(id));
        if (node) moveTo(node, Number(to), animated === '1');
      }
      if (layouts.size) reportLayouts();
      if (scrolls.size && typeof requestAnimationFrame === 'function') requestAnimationFrame(checkScrolls);
      if (!splashHeld) hideSplash();
    }
  };
  return self;
}

// The page's splash (ui.toml [splash], #ui-splash) until the app's first commit, or until
// ui_splash_hide() when the app held it.
let splashHeld = false;
function splashElement() { return globalThis.document?.getElementById?.('ui-splash') ?? null; }
function hideSplash() {
  splashHeld = false;
  const splash = splashElement();
  if (!splash || splash.dataset.leaving) return;
  splash.dataset.leaving = '1';
  splash.style.transition = 'opacity 0.2s';
  splash.style.opacity = '0';
  setTimeout(() => splash.remove(), 200);
}
