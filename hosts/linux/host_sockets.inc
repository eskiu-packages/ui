// host_sockets.inc: ui_socket. libcurl makes the connection, with its proxies and TLS, and the
// WebSocket (RFC 6455) goes over it here: not every system's libcurl was built with its own. A
// connection has a thread; what happens on it is told on the main one. Part of host.cpp, which
// #includes it (one translation unit).

struct SocketState {
    int request;
    int wake[2] = {-1, -1};   // a byte in the pipe: there is something to send
    std::mutex lock;
    std::string queue;   // frames to send
    bool closing = false;   // the app closed it
    ~SocketState() { for (int end : wake) if (end >= 0) close(end); }
};
static std::map<int, std::shared_ptr<SocketState>> sockets;

static void socketTell(const std::shared_ptr<SocketState> &state, int what, int code, const std::string &data) {
    onMain([=]() {
        auto found = sockets.find(state->request);
        if (found == sockets.end() || found->second != state) return;
        if (what == 3) sockets.erase(found);
        ui_dispatch_socket(state->request, what, code, data.c_str(), (int)data.size());
    });
}

static std::string socketFrame(int kind, const std::string &data) {
    std::string all(1, (char)(128 | kind));
    size_t n = data.size();
    int wide = n < 126 ? 0 : n < 65536 ? 2 : 8;
    all += (char)(128 | (wide == 0 ? n : wide == 2 ? 126 : 127));
    for (int i = wide - 1; i >= 0; i--) all += (char)((uint64_t)n >> 8 * i);
    uint32_t random = g_random_int();
    char key[4];
    memcpy(key, &random, 4);
    all.append(key, 4);
    size_t at = all.size();
    all += data;
    for (size_t i = 0; i < n; i++) all[at + i] ^= key[i & 3];
    return all;
}

static void socketQueue(SocketState *state, const std::string &frame) {
    { std::lock_guard<std::mutex> hold(state->lock); state->queue += frame; }
    char byte = 0;
    if (write(state->wake[1], &byte, 1) < 0) { /* the pipe is full: it wakes */ }
}

struct SocketRun {
    std::shared_ptr<SocketState> state;
    Curl *api;
    int (*send)(void *, const void *, size_t, size_t *);
    int (*recv)(void *, void *, size_t, size_t *);
    void *handle = nullptr;
    int fd = -1;
    std::string in, out, parts;
    int kind = 0, code = 1006;
    std::string why;

    bool fail(int with, const char *text) { code = with; why = text; return false; }

    // Sends and receives what it can, waiting up to `ms` (-1: until there is something).
    bool pump(int ms) {
        { std::lock_guard<std::mutex> hold(state->lock); out += state->queue; state->queue.clear(); }
        for (size_t sent; !out.empty(); out.erase(0, sent)) {
            sent = 0;
            int error = send(handle, out.data(), out.size(), &sent);
            if (error == 81) break;
            if (error) return fail(1006, api->strerror(error));
        }
        char buffer[16384];
        size_t before = in.size();
        for (;;) {
            size_t got = 0;
            int error = recv(handle, buffer, sizeof buffer, &got);
            if (error == 81) break;
            // What came before the end is read first.
            if ((error || !got) && in.size() > before) return true;
            if (error) return fail(1006, api->strerror(error));
            if (!got) return fail(1006, "the connection was lost");
            in.append(buffer, got);
            if (in.size() - before > (1 << 20)) return true;
        }
        if (in.size() > before) return true;
        GPollFD wait[2] = {{fd, (gushort)(G_IO_IN | (out.empty() ? 0 : G_IO_OUT)), 0}, {state->wake[0], G_IO_IN, 0}};
        g_poll(wait, 2, ms);
        if (wait[1].revents) while (read(state->wake[0], buffer, sizeof buffer) == (ssize_t)sizeof buffer) {}
        return true;
    }

    bool connect(const std::string &address, const std::string &protocols, const std::string &headers) {
        GUri *url = g_uri_parse(address.c_str(), G_URI_FLAGS_ENCODED, nullptr);
        const char *scheme = url ? g_uri_get_scheme(url) : "", *host = url ? g_uri_get_host(url) : nullptr;
        bool secure = strcmp(scheme, "wss") == 0;
        if (!host || !*host || (!secure && strcmp(scheme, "ws") != 0)) { if (url) g_uri_unref(url); return fail(1006, "invalid URL"); }
        std::string name = strchr(host, ':') ? "[" + std::string(host) + "]" : host;
        if (g_uri_get_port(url) > 0) name += ":" + std::to_string(g_uri_get_port(url));
        std::string path = *g_uri_get_path(url) ? g_uri_get_path(url) : "/";
        if (g_uri_get_query(url)) path += std::string("?") + g_uri_get_query(url);
        g_uri_unref(url);
        handle = api->init();
        api->setopt(handle, 10002, ((secure ? "https://" : "http://") + name + "/").c_str());
        api->setopt(handle, 99, 1L);
        // Connect only, and HTTP/1.1 (the TLS handshake would offer HTTP/2).
        api->setopt(handle, 141, 1L);
        api->setopt(handle, 84, 2L);
        api->setopt(handle, 156, 30000L);
        int error = api->perform(handle);
        if (error) return fail(1006, api->strerror(error));
        // CURLINFO_ACTIVESOCKET, and CURLINFO_LASTSOCKET before 7.45.
        long last = -1;
        if (api->getinfo(handle, 0x500000 + 44, &fd) != 0 || fd < 0) { api->getinfo(handle, 0x200000 + 29, &last); fd = (int)last; }
        if (fd < 0) return fail(1006, "cannot connect");
        guint32 raw[4];
        for (guint32 &word : raw) word = g_random_int();
        char *key = g_base64_encode((const guchar *)raw, sizeof raw);
        out = "GET " + path + " HTTP/1.1\r\nHost: " + name + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\n";
        if (!protocols.empty()) out += "Sec-WebSocket-Protocol: " + protocols + "\r\n";
        for (size_t at = 0; at < headers.size();) {
            size_t end = std::min(headers.find('\n', at), headers.size());
            std::string line = headers.substr(at, end - at);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.find(':') != std::string::npos) out += line + "\r\n";
            at = end + 1;
        }
        out += "\r\n";
        GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA1);
        g_checksum_update(sum, (const guchar *)(std::string(key) + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").c_str(), -1);
        guint8 digest[20];
        gsize size = sizeof digest;
        g_checksum_get_digest(sum, digest, &size);
        char *want = g_base64_encode(digest, size);
        std::string expected = want;
        g_checksum_free(sum);
        g_free(want);
        g_free(key);
        // What the app sends in the meantime waits: only the request is in `out`.
        gint64 until = g_get_monotonic_time() + 30 * G_USEC_PER_SEC;
        size_t head;
        while ((head = in.find("\r\n\r\n")) == std::string::npos) {
            if (in.size() > 65536) return fail(1006, "a header too long");
            if (g_get_monotonic_time() > until) return fail(1006, "the server did not answer");
            if (!pump(1000)) return false;
        }
        std::string accept, protocol, status = in.substr(0, in.find("\r\n"));
        for (size_t at = status.size() + 2; at < head;) {
            size_t end = in.find("\r\n", at), colon = in.find(':', at);
            if (colon < end) {
                std::string value = in.substr(colon + 1, end - colon - 1);
                g_strstrip(&value[0]);
                value.resize(strlen(value.c_str()));
                std::string field = in.substr(at, colon - at);
                if (g_ascii_strcasecmp(field.c_str(), "Sec-WebSocket-Accept") == 0) accept = value;
                if (g_ascii_strcasecmp(field.c_str(), "Sec-WebSocket-Protocol") == 0) protocol = value;
            }
            at = end + 2;
        }
        in.erase(0, head + 4);
        std::string number = status.size() > 12 ? status.substr(9, 3) : status;
        if (number != "101") return fail(1006, ("the server answered " + number).c_str());
        if (accept != expected) return fail(1006, "not a WebSocket server");
        socketTell(state, 0, 0, protocol);
        return true;
    }

    // Takes the frames in `in`; false at the end of the connection.
    bool frames() {
        size_t at = 0;
        const unsigned char *b = (const unsigned char *)in.data();
        for (;;) {
            size_t have = in.size() - at, head = 2;
            if (have < 2) break;
            int op = b[at] & 15, wide = (b[at + 1] & 127) == 126 ? 2 : (b[at + 1] & 127) == 127 ? 8 : 0;
            bool last = b[at] & 128;
            uint64_t n = b[at + 1] & 127;
            if ((b[at] & 112) || (b[at + 1] & 128) || (op > 2 && op < 8) || op > 10 || (op >= 8 && (!last || n > 125)) ||
                (op < 8 && (op == 0) != (kind != 0))) return fail(1002, "the server broke the protocol");
            if (have < head + wide) break;
            if (wide) for (n = 0; head < 2u + wide; head++) n = n << 8 | b[at + head];
            if (n > (64u << 20) - std::min<size_t>(parts.size(), 64u << 20)) return fail(1009, "a message too long");
            if (have - head < n) break;
            std::string data = in.substr(at + head, n);
            at += head + n;
            if (op == 8) {
                code = n >= 2 ? (unsigned char)data[0] << 8 | (unsigned char)data[1] : 1005;
                why = n > 2 ? data.substr(2) : "";
                return false;
            }
            if (op == 9) out += socketFrame(10, data);
            if (op >= 8) continue;
            if (op) kind = op;
            parts += data;
            if (!last) continue;
            if (kind == 1 && !g_utf8_validate_len(parts.data(), parts.size(), nullptr)) return fail(1007, "a text that is not UTF-8");
            socketTell(state, kind, 0, parts);
            parts.clear();
            kind = 0;
        }
        in.erase(0, at);
        return true;
    }

    void run(const std::string &url, const std::string &protocols, const std::string &headers) {
        gint64 until = 0;
        if (connect(url, protocols, headers)) while (frames()) {
            { std::lock_guard<std::mutex> hold(state->lock); if (state->closing && !until) until = g_get_monotonic_time() + 3 * G_USEC_PER_SEC; }
            // The app closed it: the server has a moment to answer.
            if (until && g_get_monotonic_time() > until) break;
            if (!pump(until ? 500 : -1)) break;
        }
        if (code != 1006 && !until) {
            out += socketFrame(8, code == 1005 ? "" : std::string{(char)(code >> 8), (char)code});
            pump(0);
        }
        if (handle) api->cleanup(handle);
        socketTell(state, 3, code, why);
    }
};

// Command 18: open a connection, send a message on it or close it.
static void socketCommand(int request, int count, const char **strings) {
    if (strcmp(strings[0], "open") == 0 && count >= 4) {
        auto state = std::make_shared<SocketState>();
        state->request = request;
        sockets[request] = state;
        Curl *api = curl();
        SocketRun run{state, api};
        // In every libcurl since 7.18.
        run.send = api ? (decltype(run.send))api->symbol("curl_easy_send") : nullptr;
        run.recv = api ? (decltype(run.recv))api->symbol("curl_easy_recv") : nullptr;
        if (!run.send || !run.recv || pipe2(state->wake, O_CLOEXEC | O_NONBLOCK) != 0) { socketTell(state, 3, 1006, "libcurl is not installed"); return; }
        std::string url = strings[1], protocols = strings[2], headers = strings[3];
        std::thread([=]() mutable { run.run(url, protocols, headers); }).detach();
        return;
    }
    auto found = sockets.find(request);
    std::string data;
    if (strcmp(strings[0], "send") == 0 && count >= 3) {
        int id = atoi(strings[2]), size = ui_request_body_size(id);
        unsigned char *bytes = ui_request_body(id);
        if (bytes) data.assign((const char *)bytes, (size_t)size);
        free(bytes);
        if (found != sockets.end()) socketQueue(found->second.get(), socketFrame(strings[1][0] == '1' ? 2 : 1, data));
    } else if (strcmp(strings[0], "close") == 0 && found != sockets.end()) {
        std::shared_ptr<SocketState> state = found->second;
        sockets.erase(found);
        { std::lock_guard<std::mutex> hold(state->lock); state->closing = true; }
        socketQueue(state.get(), socketFrame(8, "\x03\xe8"));
    }
}
