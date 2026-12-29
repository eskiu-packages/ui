// Gestures for the web renderer (renderer.mjs): drags (prop 41), long presses (49), pinches
// (108) and double taps (109).

const DOUBLE_TAP_MS = 350, DOUBLE_TAP_SLOP = 30;

// What the browser may still do with a touch on `node`: scroll the page along the axes no
// gesture here takes, and zoom it only when there is none.
function touches(node) {
  node.style.touchAction = node.uiPan ? 'pan-y' : node.uiPinch ? 'pan-x pan-y' : node.uiDouble ? 'manipulation' : '';
}

// The top left of `node`'s box in the page as laid out, without its own transform: a handler
// that scales the element with the fingers keeps getting the same points.
function boxOrigin(node) {
  const rect = node.getBoundingClientRect(), style = getComputedStyle(node).transform;
  const moved = style && style !== 'none' ? new DOMMatrix(style) : {m41: 0, m42: 0};
  return {x: rect.left + rect.width / 2 - moved.m41 - node.offsetWidth / 2,
          y: rect.top + rect.height / 2 - moved.m42 - node.offsetHeight / 2};
}

export function createGestures(dispatch, ids) {
  // Pan listeners (ui_on_pan): a drag past a few pixels, then captured. A press that does
  // not move stays a click; the click after a drag is swallowed. Vertical touch drags scroll
  // the page (touch-action: pan-y).
  function pan(node, on) {
    // The listeners stay, and do nothing while it is off.
    const listens = node.uiPan !== undefined;
    node.uiPan = on;
    touches(node);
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
      if (!node.uiPan || e.button > 0 || e.isPrimary === false || node.uiPinching) return;
      start = {x: e.clientX, y: e.clientY}; began = false; samples = [[e.timeStamp, e.clientX, e.clientY]];
    });
    node.addEventListener('pointermove', e => {
      if (!start || node.uiPinching) return;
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
    // A second finger's pinch ends the drag.
    node.uiEndPan = finish(true);
    node.addEventListener('pointerup', finish(false));
    node.addEventListener('pointercancel', finish(true));
    node.addEventListener('click', e => {
      if (node.uiPanned) { node.uiPanned = false; e.stopPropagation(); e.preventDefault(); }
    }, true);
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
  // Pinch listeners (ui_on_pinch): two pointers that move, or Ctrl with the wheel, which is
  // also how browsers report a trackpad's pinch. Safari's trackpad has its own events.
  function pinch(node, on) {
    const listens = node.uiPinch !== undefined;
    node.uiPinch = on;
    touches(node);
    if (!on || listens) return;
    const points = new Map();
    let from = null, now = {scale: 1, turn: 0, x: 0, y: 0}, wheel = 0;
    const send = phase => dispatch(...ids(node), 30, null, phase, Math.round(now.scale * 1000), Math.round(now.turn * 100),
                                   Math.round(now.x), Math.round(now.y));
    const pair = () => {
      const [a, b] = points.values();
      return {x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, reach: Math.max(1, Math.hypot(b.x - a.x, b.y - a.y)),
              angle: Math.atan2(b.y - a.y, b.x - a.x) * 180 / Math.PI};
    };
    const begin = at => {
      node.uiEndPan?.({clientX: at.x, clientY: at.y, timeStamp: performance.now()});
      node.uiLong?.cancel();
      node.uiPinching = true;
      from = {...at, origin: boxOrigin(node)};
      now = {scale: 1, turn: 0, x: at.x - from.origin.x, y: at.y - from.origin.y};
      send(0);
    };
    const end = cancelled => {
      if (!from) return;
      from = null;
      node.uiPinching = false;
      send(cancelled ? 3 : 2);
    };
    node.addEventListener('pointerdown', e => {
      if (!node.uiPinch || e.pointerType === 'mouse' || points.size === 2) return;
      points.set(e.pointerId, {x: e.clientX, y: e.clientY});
      if (points.size < 2) return;
      for (const id of points.keys()) node.setPointerCapture?.(id);
      begin(pair());
      // The clicks of these fingers are not presses.
      node.uiPanned = false;
      node.uiPinched = true;
    });
    node.addEventListener('pointermove', e => {
      const point = points.get(e.pointerId);
      if (!point) return;
      point.x = e.clientX; point.y = e.clientY;
      if (!from || points.size < 2) return;
      const at = pair();
      // The angle goes on past half a turn instead of jumping to the other side.
      const turn = at.angle - from.angle;
      now = {scale: at.reach / from.reach, turn: turn - Math.round((turn - now.turn) / 360) * 360,
             x: at.x - from.origin.x, y: at.y - from.origin.y};
      send(1);
    });
    const lift = cancelled => e => {
      if (!points.delete(e.pointerId)) return;
      if (points.size === 1) end(cancelled);
      if (points.size === 0) setTimeout(() => { node.uiPinched = false; }, 0);
    };
    node.addEventListener('pointerup', lift(false));
    node.addEventListener('pointercancel', lift(true));
    node.addEventListener('click', e => { if (node.uiPinched) { e.stopPropagation(); e.preventDefault(); } }, true);
    node.addEventListener('wheel', e => {
      if (!node.uiPinch || !e.ctrlKey) return;
      e.preventDefault();
      if (!from) begin({x: e.clientX, y: e.clientY});
      // A notch of a mouse wheel is about 100 pixels, a trackpad's steps a few.
      now.scale *= Math.exp(-Math.max(-50, Math.min(50, e.deltaMode ? e.deltaY * 16 : e.deltaY)) / 100);
      send(1);
      clearTimeout(wheel);
      wheel = setTimeout(() => end(false), 200);
    }, {passive: false});
    node.addEventListener('gesturestart', e => {
      if (!node.uiPinch || points.size) return;
      e.preventDefault();
      begin({x: e.clientX, y: e.clientY});
    });
    node.addEventListener('gesturechange', e => {
      if (!from || points.size) return;
      e.preventDefault();
      now.scale = e.scale; now.turn = e.rotation;
      send(1);
    });
    node.addEventListener('gestureend', () => { if (!points.size) end(false); });
  }
  // Double tap listeners (ui_on_double_tap): two clicks close in time and place. Each is still
  // a press.
  function doubleTap(node, on) {
    const listens = node.uiDouble !== undefined;
    node.uiDouble = on;
    touches(node);
    if (!on || listens) return;
    let last = null;
    node.addEventListener('click', e => {
      if (!node.uiDouble || !e.detail) return;   // 0: a key, not a pointer
      if (last && e.timeStamp - last.time < DOUBLE_TAP_MS && Math.hypot(e.clientX - last.x, e.clientY - last.y) < DOUBLE_TAP_SLOP) {
        last = null;
        const origin = boxOrigin(node);
        dispatch(...ids(node), 31, null, Math.round(e.clientX - origin.x), Math.round(e.clientY - origin.y));
      } else last = {time: e.timeStamp, x: e.clientX, y: e.clientY};
    });
  }
  return {pan, longPress, pinch, doubleTap};
}
