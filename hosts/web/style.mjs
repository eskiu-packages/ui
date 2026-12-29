// Text, stacking, clipping and motion props for the web renderer (renderer.mjs): 85 line
// height, 86 italic, 87 z index, 88 clip, 89 a modal's presentation, 90 layout animation,
// 91 a modal's appearing, 92 and 93 an image's hue and saturation, and a switch's or slider's accent (prop 9 on kinds 9 and 15).

const reduced = () => globalThis.matchMedia?.('(prefers-reduced-motion: reduce)')?.matches ?? false;

// Whether an element hides what falls outside it: while any of its reasons does (Style.clip, a
// radius, a text cut at its lines, a native view). A scroll always scrolls.
export function clips(node, reason, on) {
  const reasons = node.uiClips ??= {};
  reasons[reason] = Boolean(on);
  if (node.dataset.kind === '6' || node.dataset.kind === 6) return;
  node.style.overflow = Object.values(reasons).some(Boolean) ? 'hidden' : '';
}

// An image's color, turned and strengthened (props 92 and 93): the matrix of
// hosts/image_color.h, the red, green and blue drawn from the image's.
export function imageMatrix(hue, saturation) {
  const luma = [0.213, 0.715, 0.072], turn = [-0.213, -0.715, 0.928, 0.143, 0.140, -0.283, -0.787, 0.715, 0.072];
  const angle = (hue % 360) * Math.PI / 180, s = Math.max(0, saturation) / 100;
  return turn.map((t, i) => luma[i % 3] + s * Math.cos(angle) * ((i % 4 === 0 ? 1 : 0) - luma[i % 3]) + s * Math.sin(angle) * t);
}
// As an SVG filter of the element's own: CSS's hue-rotate() and saturate() clamp the colors
// between one and the other, which the other hosts do not.
const SVG = 'http://www.w3.org/2000/svg';
let filters = 0;
export function dropImageColor(node) { node.uiFilter?.remove(); node.uiFilter = null; }
function imageColor(node) {
  const {hue = 0, saturation = 100} = node.uiColor;
  if (hue % 360 === 0 && saturation === 100) { node.style.filter = ''; dropImageColor(node); return; }
  if (!document.createElementNS) return;
  if (!node.uiFilter) {
    const svg = document.createElementNS(SVG, 'svg'), filter = document.createElementNS(SVG, 'filter');
    svg.setAttribute('aria-hidden', 'true');
    svg.setAttribute('width', '0'); svg.setAttribute('height', '0');
    svg.style.position = 'absolute';
    filter.setAttribute('color-interpolation-filters', 'sRGB');
    for (const [name, value] of [['x', '0'], ['y', '0'], ['width', '1'], ['height', '1']]) filter.setAttribute(name, value);
    filter.append(document.createElementNS(SVG, 'feColorMatrix'));
    svg.append(filter);
    document.body.append(svg);
    node.uiFilter = svg;
  }
  // A new name each time: a browser may keep what it drew with the old one.
  const filter = node.uiFilter.firstChild, m = imageMatrix(hue, saturation).map(v => v.toFixed(5));
  filter.id = `ui-image-color-${++filters}`;
  filter.firstChild.setAttribute('values',
    `${m.slice(0, 3).join(' ')} 0 0 ${m.slice(3, 6).join(' ')} 0 0 ${m.slice(6).join(' ')} 0 0 0 0 0 1 0`);
  node.style.filter = `url(#${filter.id})`;
}

// Props 85 to 93 on `node`; false for any other code.
export function styleProp(node, code, value) {
  const s = node.style;
  switch (code) {
    case 85: s.lineHeight = value ? `${value}px` : ''; return true;
    case 86: s.fontStyle = value ? 'italic' : ''; return true;
    case 87: s.zIndex = value ? String(value) : ''; return true;
    case 88: clips(node, 'clip', value); return true;
    case 89: node.uiPresentation = value; return true;
    case 90: node.uiLayoutMs = value; return true;
    case 91: node.uiAppear = value; return true;
    case 92: case 93:
      if (Number(node.dataset.kind) === 7) { (node.uiColor ??= {})[code === 92 ? 'hue' : 'saturation'] = value; imageColor(node); }
      return true;
  }
  return false;
}

// A switch's or a slider's text color is its accent: the checked track, the filled part and
// the thumb.
export function accent(node, css) {
  node.style.accentColor = css;
  if (node.type === 'checkbox' && node.getAttribute?.('role') === 'switch') {
    node.style.setProperty?.('--ui-accent', css || '');
  }
}

// Layout animation (prop 90): before a commit, the frames of the elements that animate theirs;
// after it, each one the layout moved or resized starts where it was and moves to its new
// frame over its time, with its easing (prop 40), as a transform (FLIP).
export function layoutMotion(nodes, easings) {
  let before = null;
  return {
    snapshot() {
      before = null;
      if (reduced()) return;
      for (const node of nodes.values()) {
        if (!node.uiLayoutMs || !node.isConnected || typeof node.getBoundingClientRect !== 'function') continue;
        (before ??= new Map()).set(node, node.getBoundingClientRect());
      }
    },
    play() {
      if (!before) return;
      for (const [node, was] of before) {
        if (!node.isConnected || typeof node.animate !== 'function') continue;
        const now = node.getBoundingClientRect();
        const dx = was.left - now.left, dy = was.top - now.top;
        const sx = now.width ? was.width / now.width : 1, sy = now.height ? was.height / now.height : 1;
        if (Math.abs(dx) < 0.5 && Math.abs(dy) < 0.5 && Math.abs(sx - 1) < 0.01 && Math.abs(sy - 1) < 0.01) continue;
        const ease = easings[node.uiMotion?.[40] ?? 0] ?? easings[0];
        node.animate([
          {transformOrigin: 'top left', transform: `translate(${dx}px, ${dy}px) scale(${sx}, ${sy})`},
          {transformOrigin: 'top left', transform: 'none'},
        ], {duration: node.uiLayoutMs, easing: ease, composite: 'add'});
      }
      before = null;
    },
  };
}

// A modal as it opens (props 89 and 91): a sheet's panel slides up from the bottom edge, a
// dialog or a whole-screen modal fades in, the backdrop with it; nothing when it appears at
// once (91 = 2) or the system asks for reduced motion.
export function appear(modal) {
  if (modal.uiAppeared) return;
  modal.uiAppeared = true;
  if (modal.uiAppear === 2 || reduced() || typeof modal.animate !== 'function') return;
  const timing = {duration: 220, easing: 'cubic-bezier(0.2, 0.8, 0.2, 1)'};
  modal.animate([{opacity: 0}, {}], timing);   // to its own opacity
  const panel = modal.firstElementChild;
  if (modal.uiPresentation === 1 && panel?.animate) {
    panel.animate([{transform: 'translateY(100%)'}, {transform: 'none'}], timing);
  } else if (modal.uiPresentation === 2 && panel?.animate) {
    panel.animate([{transform: 'scale(0.96)'}, {transform: 'none'}], timing);
  }
}

// Prop 110 at 1: the node is on its way out (ui_exit). It stays where it is, out of its
// siblings' way and of the user's.
export function placeLeaving(node) {
  if (!node) return;
  const {width, height} = getComputedStyle(node);
  node.uiPlace = {left: `${node.offsetLeft}px`, top: `${node.offsetTop}px`, width, height};
}
export function pinLeaving(node) {
  Object.assign(node.style, {position: 'absolute', ...node.uiPlace, right: '', bottom: '',
    minWidth: '0', minHeight: '0', maxWidth: '', maxHeight: '', margin: '0', flex: 'none', pointerEvents: 'none'});
  node.inert = true;
}
