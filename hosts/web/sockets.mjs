// ui_socket in the page: the browser's WebSocket. Part of renderer.mjs.

// `tell(request, what, code, data)` gives what happened: 0 it opened (`data` its subprotocol),
// 1 a text, 2 bytes, 3 it closed (`code`, and the reason or the error); `take(id)` the bytes of
// a message to send.
export function createSockets(tell, take) {
  const sockets = new Map();   // request -> WebSocket

  function command(request, [what, a, b]) {
    if (what === 'open') return open(request, a, b);
    const socket = sockets.get(request);
    if (what === 'send') {
      const bytes = take(Number(b));
      if (socket?.readyState === 1) socket.send(a === '1' ? bytes : new TextDecoder().decode(bytes));
    } else if (what === 'close' && socket) {
      sockets.delete(request);
      socket.close(1000);
    }
  }

  function open(request, url, protocols) {
    const names = protocols.split(',').map(name => name.trim()).filter(Boolean);
    const lost = error => { if (sockets.delete(request)) tell(request, 3, 1006, error); };
    let socket;
    sockets.set(request, null);
    try { socket = new WebSocket(url, names); }
    // The address or a protocol is not valid. Told after this commit.
    catch (error) { queueMicrotask(() => lost(String(error))); return; }
    socket.binaryType = 'arraybuffer';
    sockets.set(request, socket);
    const mine = () => sockets.get(request) === socket;
    socket.onopen = () => { if (mine()) tell(request, 0, 0, socket.protocol); };
    socket.onmessage = ({data}) => {
      if (!mine()) return;
      if (typeof data === 'string') tell(request, 1, 0, data);
      else tell(request, 2, 0, new Uint8Array(data));
    };
    // The browser does not say why a connection failed: only its close, with 1006.
    socket.onclose = ({code, reason}) => {
      if (!mine()) return;
      sockets.delete(request);
      tell(request, 3, code, reason || (code === 1006 ? 'the connection failed' : ''));
    };
  }

  return {command};
}
