// ui_fetch in the page: the browser's fetch, and XMLHttpRequest for a request whose progress is
// told (fetch does not say what it has sent). Part of renderer.mjs.

// `answer(request, status, body, headers)` takes the body as bytes, or an error's text;
// `progress(request, receiving, done, total)` how far one is; `take(request)` the bytes it sends.
export function createFetches(answer, progress, take) {
  const calls = new Map();   // request -> {abort, watched}

  function start(request, strings) {
    const [url, method, headerText, , timeout, hasBody, saveTo] = strings;
    // The page has no files to save a body to (ui_cached_file is null on the web).
    if (saveTo) { answer(request, 0, 'no files on the web', ''); return; }
    const headers = {};
    for (const line of headerText.split('\n')) {
      const colon = line.indexOf(':');
      if (colon > 0) headers[line.slice(0, colon).trim()] = line.slice(colon + 1).trim();
    }
    const body = hasBody === '1' ? take(request) : undefined;
    const call = {abort: null, watched: false};
    calls.set(request, call);
    const done = (status, bytes, names) => {
      if (calls.get(request) !== call) return;
      calls.delete(request);
      answer(request, status, bytes, names);
    };
    // The command that asks for its progress comes right after this one.
    queueMicrotask(() => {
      if (calls.get(request) !== call) return;
      (call.watched ? watched : plain)(request, call, {url, method, headers, body, timeout: Number(timeout)}, done);
    });
  }

  function plain(request, call, {url, method, headers, body, timeout}, done) {
    const abort = typeof AbortController !== 'undefined' ? new AbortController() : null;
    call.abort = () => abort?.abort();
    const timer = timeout > 0 && abort ? setTimeout(() => abort.abort(new Error('the request timed out')), timeout) : 0;
    fetch(url, {method, headers, body, signal: abort?.signal}).then(async response => {
      const bytes = new Uint8Array(await response.arrayBuffer());
      done(response.status, bytes, [...response.headers].map(([name, value]) => `${name}: ${value}`).join('\n'));
    }).catch(error => done(0, String(error), '')).finally(() => clearTimeout(timer));
  }

  function watched(request, call, {url, method, headers, body, timeout}, done) {
    const http = new XMLHttpRequest();
    call.abort = () => http.abort();
    const told = receiving => event => {
      if (calls.get(request) === call) progress(request, receiving, event.loaded, event.lengthComputable ? event.total : 0);
    };
    http.upload.onprogress = told(false);
    http.onprogress = told(true);
    http.onload = () => done(http.status, new Uint8Array(http.response ?? new ArrayBuffer(0)), http.getAllResponseHeaders().replaceAll('\r\n', '\n').trim());
    http.onerror = () => done(0, 'the request failed', '');
    http.ontimeout = () => done(0, 'the request timed out', '');
    try {
      http.open(method, url);
      http.responseType = 'arraybuffer';
      http.timeout = timeout > 0 ? timeout : 0;
      for (const name in headers) http.setRequestHeader(name, headers[name]);
      http.send(body);
    } catch (error) { done(0, String(error), ''); }
  }

  function about(request, what) {
    const call = calls.get(request);
    if (!call) return;
    if (what !== 'cancel') { call.watched = true; return; }
    calls.delete(request);
    call.abort?.();
  }

  return {start, about};
}
