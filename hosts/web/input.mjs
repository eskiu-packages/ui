// The web's side of the focus navigation and of gamepads (docs/hosts.md): where an element is,
// the ring (props 94 to 97), a scroll moved to show an element (command 14), the keys and the
// kind of input the core hears of, and the pads of the Gamepad API.

const scrollOf = node => { for (let at = node.parentElement; at; at = at.parentElement) if (at.dataset?.kind === '6') return at; return null; };
const meets = (a, b) => a.right > b.left && a.left < b.right && a.bottom > b.top && a.top < b.bottom;

// ui_host_frame_of: [state, x, y, width, height] in the app's window. State 0 is not on
// screen, 1 is on it, 2 is out of the view of a scroll.
export function frameOf(node) {
  if (!node?.isConnected || !node.getClientRects().length) return [0, 0, 0, 0, 0];
  const box = node.getBoundingClientRect();
  let state = 1;
  for (let scroll = scrollOf(node); scroll; scroll = scrollOf(scroll)) {
    if (!meets(box, scroll.getBoundingClientRect())) { state = 2; break; }
  }
  const page = document.documentElement;
  if (state === 1 && !meets(box, {left: 0, top: 0, right: page.clientWidth, bottom: page.clientHeight})) state = 0;
  return [state, box.left, box.top, box.width, box.height].map(Math.round);
}

// Command 14: every scroll around `node` moves as little as it takes to show it whole, with
// `margin` points around it.
export function reveal(node, margin) {
  if (!node?.isConnected) return;
  const smooth = !globalThis.uiVirtualClock && !matchMedia('(prefers-reduced-motion: reduce)').matches;
  let moved = 0, movedX = 0;
  for (let scroll = scrollOf(node); scroll; scroll = scrollOf(scroll)) {
    const box = node.getBoundingClientRect(), view = scroll.getBoundingClientRect();
    if (scroll.uiSideways) {
      const left = box.left - movedX - margin - view.left, right = box.right - movedX + margin - view.right;
      const want = left < 0 || right - left > 0 && box.width + 2 * margin > view.width ? left : right > 0 ? right : 0;
      const most = scroll.scrollWidth - scroll.clientWidth, rtl = getComputedStyle(scroll).direction === 'rtl';
      const to = Math.max(rtl ? -most : 0, Math.min(rtl ? 0 : most, scroll.scrollLeft + want));
      movedX += to - scroll.scrollLeft;
      if (to !== scroll.scrollLeft) scroll.scrollTo({left: to, behavior: smooth ? 'smooth' : 'instant'});
      continue;
    }
    const top = box.top - moved - margin - view.top, bottom = box.bottom - moved + margin - view.bottom;
    const want = top < 0 || bottom - top > 0 && box.height + 2 * margin > view.height ? top : bottom > 0 ? bottom : 0;
    const to = Math.max(0, Math.min(scroll.scrollHeight - scroll.clientHeight, scroll.scrollTop + want));
    moved += to - scroll.scrollTop;
    if (to !== scroll.scrollTop) scroll.scrollTo({top: to, behavior: smooth ? 'smooth' : 'instant'});
  }
}

export const RING_CSS = '[data-ui-ring] { outline: var(--ui-ring) !important; outline-offset: var(--ui-ring-gap) !important; }' +
  '[data-ui-quiet]:not([data-ui-ring]) { outline: none !important; }';

// The ring, an outline: it follows the element's own corners, as outlines do, so prop 97 is
// not used here. The element also takes the page's focus, which a screen reader announces and
// the browser's own keys act on; a text input would start typing, so what is around it does.
export function createRing(announce) {
  let ringed = null, fresh = false;
  return {
    prop(node, code, value, color) {
      if (code < 94 || code > 97) return false;
      const ring = node.uiRing ??= {};
      ring[code] = value;
      if (code === 94 && !value) {
        delete node.dataset.uiRing;
        if (ringed === node) ringed = null;
        return true;
      }
      if (code === 94 && ringed !== node) { ringed = node; fresh = true; node.dataset.uiRing = ''; }
      node.style.setProperty('--ui-ring', `${ring[94] ?? 0}px solid ${color(ring[95] ?? 0)}`);
      node.style.setProperty('--ui-ring-gap', `${ring[96] ?? 0}px`);
      return true;
    },
    // After a commit, before a modal's focus trap looks at where the focus is.
    settle(typing) {
      if (!fresh || !ringed?.isConnected) return;
      fresh = false;
      if (typing) return;
      let to = ringed;
      if (ringed.dataset.kind === '5') {
        to = ringed.parentElement;
        if (!to.hasAttribute('tabindex')) to.tabIndex = -1;
        announce(ringed.getAttribute('aria-label') || ringed.placeholder || '');
      }
      to.dataset.uiQuiet = '';
      to.focus({preventScroll: true});
    },
  };
}

const TOUCH = 0, POINTER = 1, KEYBOARD = 2;
// The keys the navigation uses, as the PadButton each stands for.
const KEYS = {ArrowUp: 10, ArrowDown: 11, ArrowLeft: 12, ArrowRight: 13, Enter: 0, Escape: 1};
const typesIn = element => element?.isContentEditable || element?.tagName === 'TEXTAREA' || element?.tagName === 'SELECT' ||
  element?.tagName === 'INPUT' && !['checkbox', 'range', 'button'].includes(element.type);

function watchKeys(app) {
  // After Tab the page's focus is somewhere the core does not know: Enter is the browser's.
  let tabbed = false;
  document.addEventListener('keydown', event => {
    if (event.isComposing || event.ctrlKey || event.metaKey || event.altKey || typesIn(event.target)) return;
    if (document.querySelector('dialog[open]')) return;   // an alert has the keyboard
    const button = KEYS[event.key];
    if (event.key === 'Tab') tabbed = true;
    else if (button >= 10) tabbed = false;
    // The key goes before its kind of input: with the focus hidden it only shows it.
    const sent = button >= 10 || button !== undefined && !event.repeat && !(button === 0 && tabbed);
    if (sent && app._ui_dispatch_key(button)) { event.preventDefault(); event.stopImmediatePropagation(); }
    app._ui_dispatch_input_kind(KEYBOARD);
  }, true);
  document.addEventListener('pointerdown', event => {
    tabbed = false;
    app._ui_dispatch_input_kind(event.pointerType === 'touch' ? TOUCH : POINTER);
  }, true);
  // A scroll under a still mouse moves nothing, but the browser says the mouse moved.
  document.addEventListener('pointermove', event => {
    if (event.pointerType !== 'touch' && (event.movementX || event.movementY)) app._ui_dispatch_input_kind(POINTER);
  }, true);
}

// The standard mapping's buttons as PadButton values.
const BUTTONS = [0, 1, 2, 3, 4, 5, 6, 7, 15, 14, 8, 9, 10, 11, 12, 13];
const L2 = 6, R2 = 7;
function padKind(id) {
  if (/xbox|xinput|045e/i.test(id)) return 2;
  if (/playstation|dualshock|dualsense|054c/i.test(id)) return 3;
  if (/nintendo|switch|joy-con|057e/i.test(id)) return 4;
  return /quest|oculus/i.test(id) ? 5 : 1;
}

function watchPads(app) {
  const pads = new Map();
  let running = false;
  const send = (index, was, down, axes) => {
    down.forEach((on, button) => {
      if (on !== Boolean(was.down[button]) && button !== L2 && button !== R2) app._ui_dispatch_gamepad_button(index, BUTTONS[button], on ? 1 : 0);
    });
    if (axes.some((value, i) => value !== was.axes[i])) app._ui_dispatch_gamepad_axes(index, ...axes);
    pads.set(index, {down, axes});
  };
  const poll = () => {
    const found = [...navigator.getGamepads()].filter(pad => pad?.connected && pad.mapping === 'standard');
    for (const index of [...pads.keys()]) {
      if (!found.some(pad => pad.index === index)) { pads.delete(index); app._ui_dispatch_gamepad(index, 0, 0); }
    }
    for (const pad of found) {
      if (!pads.has(pad.index)) {
        pads.set(pad.index, {down: [], axes: [0, 0, 0, 0, 0, 0]});
        app._ui_dispatch_gamepad(pad.index, padKind(pad.id), 1);
      }
      send(pad.index, pads.get(pad.index), BUTTONS.map((_, i) => Boolean(pad.buttons[i]?.pressed)),
        [pad.axes[0] ?? 0, pad.axes[1] ?? 0, pad.axes[2] ?? 0, pad.axes[3] ?? 0, pad.buttons[L2]?.value ?? 0, pad.buttons[R2]?.value ?? 0]);
    }
    running = pads.size > 0;
    if (running) requestAnimationFrame(poll);
  };
  const start = () => { if (!running) { running = true; requestAnimationFrame(poll); } };
  addEventListener('gamepadconnected', start);
  // A hidden page gets no frames: what was held is let go.
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) for (const [index, was] of pads) send(index, was, BUTTONS.map(() => false), [0, 0, 0, 0, 0, 0]);
  });
  if ([...navigator.getGamepads()].some(Boolean)) start();
}

// Hears the page's keys, pointers and gamepads for the app.
export function startInput(app) {
  watchKeys(app);
  if (navigator.getGamepads) watchPads(app);
}
