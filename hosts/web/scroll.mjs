// Scrolls (kind 6) for the web renderer (renderer.mjs): sideways (prop 98), the places one
// stops at (99), its bar (100), where it is, and moving it (command 15). An offset is counted
// from the scroll's start: the right edge of a sideways one in a right to left language, where
// the browser's scrollLeft goes from 0 down.

const sideways = node => node.uiSideways === true;
export const offsetOf = node => sideways(node) ? Math.abs(node.scrollLeft) : node.scrollTop;
export const viewportOf = node => sideways(node) ? node.clientWidth : node.clientHeight;
export const contentOf = node => sideways(node) ? node.scrollWidth : node.scrollHeight;
const startsRight = node => sideways(node) && getComputedStyle(node).direction === 'rtl';

// Moves `node` to `offset`, inside its content; the offset it ends at.
export function moveTo(node, offset, animated) {
  const to = Math.max(0, Math.min(contentOf(node) - viewportOf(node), offset));
  const at = sideways(node) ? {left: startsRight(node) ? -to : to} : {top: to};
  const smooth = animated && !globalThis.uiVirtualClock && !matchMedia('(prefers-reduced-motion: reduce)').matches;
  node.scrollTo({...at, behavior: smooth ? 'smooth' : 'instant'});
  return to;
}

// Props 98 to 100 on `node`; false for any other code.
export function scrollProp(node, code, value) {
  const s = node.style;
  switch (code) {
    case 98:
      node.uiSideways = value !== 0;
      s.flexDirection = value ? 'row' : 'column';
      s.overflow = value ? 'auto hidden' : 'auto';
      return true;
    case 99:
      node.uiSnap = value;
      s.scrollSnapType = value ? `${sideways(node) ? 'x' : 'y'} mandatory` : '';
      if (!value) { node.uiStops?.remove(); node.uiStops = null; }
      return true;
    case 100: s.scrollbarWidth = value ? 'none' : ''; return true;
    default: return false;
  }
}

// The places a scroll with prop 99 stops at: CSS snaps to elements, not to distances, so an
// empty layer over its content has a mark at each. Laid out again when a length changed.
export function layoutStops(node) {
  if (!node.uiSnap) return;
  const viewport = viewportOf(node), most = contentOf(node) - viewport;
  const step = node.uiSnap < 0 ? viewport : node.uiSnap;
  if (step <= 0) return;
  const key = `${step} ${most}`;
  if (node.uiStops?.isConnected && node.uiStops.dataset.stops === key) return;
  node.uiStops?.remove();
  const layer = document.createElement('div');
  layer.dataset.stops = key;
  layer.setAttribute('aria-hidden', 'true');
  layer.style.cssText = 'position:absolute;inset-inline-start:0;top:0;width:0;height:0;pointer-events:none';
  const count = Math.min(2000, Math.ceil(Math.max(0, most) / step));
  for (let i = 0; i <= count; i++) {
    const mark = document.createElement('div'), at = Math.min(Math.max(0, most), i * step);
    mark.style.cssText = `position:absolute;width:1px;height:1px;${sideways(node) ? 'top:0;inset-inline-start' : 'left:0;top'}:${at}px;scroll-snap-align:start`;
    if (node.uiSnap < 0) mark.style.scrollSnapStop = 'always';
    layer.append(mark);
  }
  if (!node.style.position) node.style.position = 'relative';
  node.append(layer);
  node.uiStops = layer;
}
