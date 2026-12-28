// A text input for the web renderer (renderer.mjs): the most text it takes, read only, its
// placeholder's color (props 104 to 106), its selection told to the app (107) and moved by it
// (command 17), and a text set by the app that leaves the cursor where it was. The app counts a
// selection in bytes, the browser in UTF-16 units.

export const FIELD_CSS = '[data-ui-hint]::placeholder { color: var(--ui-hint); opacity: 1; }';

const encoder = new TextEncoder();
const bytesTo = (text, units) => encoder.encode(text.slice(0, units)).length;
function unitsTo(text, bytes) {
  let units = 0;
  for (const c of text) {
    bytes -= encoder.encode(c).length;
    if (bytes < 0) break;
    units += c.length;
  }
  return units;
}

// Props 104 to 107; false when `code` is another.
export function fieldProp(node, code, value, cssColor) {
  if (code === 104) { if (value) node.setAttribute('maxlength', value); else node.removeAttribute('maxlength'); }
  else if (code === 105) node.readOnly = value !== 0;
  else if (code === 106) {
    if (value) { node.dataset.uiHint = ''; node.style.setProperty('--ui-hint', cssColor(value)); }
    else { delete node.dataset.uiHint; node.style.removeProperty('--ui-hint'); }
  } else if (code === 107) node.dataset.selection = String(value !== 0);
  else return false;
  return true;
}

// The app's text. The cursor stays at the end when it was there, else where it was.
export function setValue(node, text) {
  if (node.value === text) return;
  const at = node.selectionStart, end = at == null || at >= node.value.length;
  node.value = text;
  if (!end && globalThis.document?.activeElement === node) node.setSelectionRange(Math.min(at, text.length), Math.min(at, text.length));
}

export function select(node, from, to) {
  if (!node?.setSelectionRange) return;
  node.focus();
  node.setSelectionRange(unitsTo(node.value, from), unitsTo(node.value, to));
}

// Tells the app each move of the selection of a field it listens to, once the edit that caused
// it was told: report(node, start, end), in bytes.
export function watchSelection(report) {
  let last = '';
  let asked = false;
  globalThis.document?.addEventListener?.('selectionchange', () => {
    if (asked) return;
    asked = true;
    setTimeout(() => {
      asked = false;
      const node = document.activeElement;
      if (node?.dataset?.selection !== 'true' || node.selectionStart == null) return;
      const start = bytesTo(node.value, node.selectionStart), end = bytesTo(node.value, node.selectionEnd);
      const now = `${node.dataset.uiId} ${start} ${end}`;
      if (now === last) return;
      last = now;
      report(node, start, end);
    });
  });
}
