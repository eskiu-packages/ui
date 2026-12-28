// A RichText's runs for the web renderer (string prop 10, src/core/wire.esk), and props 101 to
// 103: the lines on a text, its letter spacing, and whether the user selects it.

const LINES = (under, through) => [under && 'underline', through && 'line-through'].filter(Boolean).join(' ');
// What the browser may open on its own (a middle click, "copy link"); any other link is the
// app's alone.
const OPENS = /^(https?:|mailto:|tel:|[/#?])/i;

export function textProp(node, code, value) {
  const s = node.style;
  switch (code) {
    case 101: s.textDecorationLine = LINES(value & 1, value & 2); return true;
    case 102: s.letterSpacing = value ? `${value / 1000}px` : ''; return true;
    case 103: s.userSelect = s.webkitUserSelect = value & 1 ? 'text' : ''; return true;
    default: return false;
  }
}

export function parseRuns(runs) {
  return runs.split('\x1e').filter(Boolean).map(run => {
    const [style, font, link, text] = run.split('\x1f');
    const [flags, color, background, size, weight, spacing] = style.split(',').map(Number);
    return {flags, color, background, size, weight, spacing, font, link, text};
  });
}

// Fills the node with its runs; `press(link)` when the user presses a link.
export function showRuns(node, runs, {cssColor, fontFamily, press}) {
  if (!runs) { if (node.children.length) node.textContent = node.textContent; return; }
  node.replaceChildren(...parseRuns(runs).map(run => {
    const element = document.createElement(run.link ? 'a' : 'span'), s = element.style;
    element.textContent = run.text;
    if (run.color || run.link) s.color = cssColor(run.color) || 'LinkText';
    if (run.background) s.backgroundColor = cssColor(run.background);
    if (run.size) s.fontSize = `${run.size}px`;
    if (run.weight) s.fontWeight = String(run.weight);
    if (run.flags & 1) s.fontStyle = 'italic';
    if (run.spacing) s.letterSpacing = `${run.spacing / 1000}px`;
    if (run.font) s.fontFamily = fontFamily(run.font);
    s.textDecorationLine = LINES(run.flags & 2, run.flags & 4) || 'none';
    if (!run.link) return element;
    s.cursor = 'pointer';
    if (OPENS.test(run.link)) element.href = run.link;
    else { element.setAttribute('role', 'link'); element.tabIndex = 0; }
    // Not a press of what the text is in.
    element.addEventListener('click', event => {
      if (event.ctrlKey || event.metaKey || event.shiftKey) { event.stopPropagation(); return; }
      event.preventDefault();
      event.stopPropagation();
      press(run.link);
    });
    element.addEventListener('keydown', event => {
      if (event.key !== 'Enter') return;
      event.preventDefault();
      event.stopPropagation();
      press(run.link);
    });
    return element;
  }));
}
