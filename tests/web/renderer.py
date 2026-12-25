#!/usr/bin/env python3
"""The web renderer alone in a headless Chrome (hosts/web/renderer.mjs, no wasm): props that
are set and then go away, and ones that share a CSS property."""
import functools
import http.server
from pathlib import Path
import sys
import threading

HERE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(HERE / "tools"))
from cdp import Chrome  # noqa: E402

PAGE = b"<!doctype html><body style='margin:0;font:16px sans-serif'>"


class Handler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        if self.path != "/":
            return super().do_GET()
        self.send_response(200)
        self.send_header("content-type", "text/html")
        self.end_headers()
        self.wfile.write(PAGE)


SCRIPT = """(async () => {
const {createHost} = await import('/renderer.mjs');
const out = {};
function fresh() {
  document.body.replaceChildren();
  const root = document.createElement('div');
  root.style = 'display:flex;flex-direction:column;height:600px;width:400px';
  document.body.append(root);
  const events = [], host = createHost(root, (...event) => events.push(event));
  return {events, host, go(list) {
    for (const m of list) host.apply({op: 2, generation: 1, parent: 0, before: 0, kind: 0, text: null, name: null, ...m});
    host.commit();
  }};
}
const make = (id, kind, props) => [{op: 1, id, kind},
  ...props.map(([code, v]) => typeof v === 'string' ? {op: 9, id, kind: code, text: v} : {op: 2, id, kind: code, before: v}),
  {op: 4, id, parent: 100}];
const css = (t, id) => getComputedStyle(t.host.nodes.get(id));
const test = async (name, f) => { try { out[name] = await f(fresh()); } catch (e) { out[name] = String(e.stack); } };
await test('a multiline input keeps its font', t => {
  t.go(make(1, 5, [[10, 24], [11, 700], [68, 1]]));
  return css(t, 1).fontSize + ' ' + css(t, 1).fontWeight === '24px 700';
});
await test('and its listeners', t => {
  t.go(make(1, 5, [[31, 1]]));
  t.go([{id: 1, kind: 68, before: 1}]);
  t.host.nodes.get(1).dispatchEvent(new MouseEvent('mouseenter'));
  return t.events.filter(e => e[2] === 13).length === 1;
});
await test('losing grow keeps the size', t => {
  t.go([...make(1, 1, [[5, 400]]), ...make(2, 1, [[5, 400], [6, 1]])]);
  t.go([{id: 2, kind: 6, before: 0}]);
  return t.host.nodes.get(2).offsetHeight === 400;
});
await test('a radius clips without clip', t => {
  t.go(make(1, 1, [[14, 10], [88, 1]]));
  t.go([{id: 1, kind: 88, before: 0}]);
  const radius = css(t, 1).overflow;
  t.go([{id: 1, kind: 14, before: 0}]);
  return radius === 'hidden' && css(t, 1).overflow === 'visible';
});
await test('a scroll still scrolls after clip', t => {
  t.go(make(1, 6, [[88, 1]]));
  t.go([{id: 1, kind: 88, before: 0}]);
  return css(t, 1).overflow === 'auto';
});
await test('a drag after pan off and on is one drag', t => {
  t.go(make(1, 1, [[4, 100], [5, 100], [41, 1]]));
  t.go([{id: 1, kind: 41, before: 0}]);
  t.go([{id: 1, kind: 41, before: 1}]);
  const node = t.host.nodes.get(1), at = x => ({bubbles: true, clientX: x, clientY: 5, pointerId: 1, button: 0});
  node.setPointerCapture = () => {};
  node.dispatchEvent(new PointerEvent('pointerdown', at(5)));
  node.dispatchEvent(new PointerEvent('pointermove', at(50)));
  node.dispatchEvent(new PointerEvent('pointerup', at(50)));
  return t.events.filter(e => e[2] === 17).map(e => e[4]).join() === '0,1,2';
});
await test('an absolute scroll with a RefreshControl stays absolute', t => {
  t.go(make(1, 6, [[24, 1], [22, 0]]));
  return css(t, 1).position === 'absolute';
});
await test('focused on mount', t => {
  t.go(make(1, 5, [[3, 1]]));
  return document.activeElement === t.host.nodes.get(1);
});
await test('hue and saturation draw the matrix, and go away', async t => {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 1;
  const context = canvas.getContext('2d');
  context.fillStyle = 'rgb(40, 80, 220)';
  context.fillRect(0, 0, 1, 1);
  t.go(make(1, 7, [[92, 120], [93, 60], [3, canvas.toDataURL()]]));
  const image = t.host.nodes.get(1), filter = image.style.filter;
  await image.decode();
  // The same filter on a canvas, whose pixel can be read.
  const drawn = document.createElement('canvas');
  drawn.width = drawn.height = 1;
  const target = drawn.getContext('2d');
  target.filter = filter;
  target.drawImage(image, 0, 0);
  const {imageMatrix} = await import('/style.mjs');
  const m = imageMatrix(120, 60), pixel = target.getImageData(0, 0, 1, 1).data;
  const same = [0, 3, 6].every((r, i) => Math.abs(m[r] * 40 + m[r + 1] * 80 + m[r + 2] * 220 - pixel[i]) <= 2);
  t.go([{id: 1, kind: 92, before: 0}, {id: 1, kind: 93, before: 100}]);
  return filter.startsWith('url(') && same && image.style.filter === '' && !document.querySelector('feColorMatrix')
    ? true : `${filter} ${pixel}`;
});
return out;
})()"""

server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Handler, directory=str(HERE / "hosts/web")))
threading.Thread(target=server.serve_forever, daemon=True).start()
with Chrome() as chrome:
    page = chrome.page()
    page.goto(f"http://127.0.0.1:{server.server_port}/")
    page.wait("document.readyState === 'complete' && location.port !== ''")
    results = page.eval(SCRIPT)
server.shutdown()
for name, passed in results.items():
    print("PASS" if passed is True else "FAIL", name, "" if passed is True else passed)
if len(results) != 9 or any(passed is not True for passed in results.values()):
    raise SystemExit("web renderer tests failed")
