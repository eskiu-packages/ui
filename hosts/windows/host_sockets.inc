// host_sockets.inc: ui_socket with WinHTTP. A connection reads on a thread and writes on
// another; what happens on it is told on the window's thread. Part of host.cpp, which #includes
// it (one translation unit).

// A message to send, or the end: kind 1 a text, 2 bytes, 8 a close.
struct SocketSend { int kind; std::string data; };
struct SocketState {
    int request;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<SocketSend> queue;
    HINTERNET socket = nullptr;   // once open, until both threads are done
    bool ended = false;   // the reader is done
    bool closed = false;   // the writer closed the handle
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

static void socketWriter(std::shared_ptr<SocketState> state) {
    for (;;) {
        SocketSend send;
        {
            std::unique_lock<std::mutex> hold(state->lock);
            state->wake.wait(hold, [&]() { return state->ended || !state->queue.empty(); });
            if (state->ended) return;
            send = std::move(state->queue.front());
            state->queue.pop_front();
        }
        if (send.kind == 8) {
            WinHttpWebSocketShutdown(state->socket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
            // The server's answer ends the reader; without one, closing the handle does.
            std::unique_lock<std::mutex> hold(state->lock);
            if (state->wake.wait_for(hold, std::chrono::seconds(3), [&]() { return state->ended; })) return;
            state->closed = true;
            hold.unlock();
            WinHttpCloseHandle(state->socket);
            return;
        }
        DWORD error = WinHttpWebSocketSend(state->socket, send.kind == 1 ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                           send.data.empty() ? nullptr : (void *)send.data.data(), (DWORD)send.data.size());
        if (error != NO_ERROR) return;
    }
}

// The error of a call that failed, in words.
static std::string socketError(const char *what) {
    char text[96];
    snprintf(text, sizeof text, "%s (WinHTTP error %lu)", what, (unsigned long)GetLastError());
    return text;
}

// The handshake: the open socket, or null with `error`.
static HINTERNET socketConnect(HINTERNET session, HINTERNET &connection, const std::wstring &address, const std::string &protocols,
                               const std::string &headers, std::string &protocol, std::string &error) {
    // WinHTTP takes an http or https address for a WebSocket.
    std::wstring url = address;
    if (_wcsnicmp(url.c_str(), L"wss:", 4) == 0) url.replace(0, 3, L"https");
    else if (_wcsnicmp(url.c_str(), L"ws:", 3) == 0) url.replace(0, 2, L"http");
    else { error = "invalid URL"; return nullptr; }
    URL_COMPONENTS parts = {sizeof parts};
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || !parts.dwHostNameLength) { error = "invalid URL"; return nullptr; }
    std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath, parts.dwUrlPathLength);
    path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    path = path.substr(0, path.find(L'#'));
    connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path.empty() ? L"/" : path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (!request) { error = socketError("cannot connect"); return nullptr; }
    std::string lines;
    if (!protocols.empty()) lines = "Sec-WebSocket-Protocol: " + protocols + "\r\n";
    for (size_t at = 0; at < headers.size();) {
        size_t end = std::min(headers.find('\n', at), headers.size());
        std::string line = headers.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find(':') != std::string::npos) lines += line + "\r\n";
        at = end + 1;
    }
    HINTERNET socket = nullptr;
    std::wstring extra = wide(lines.c_str());
    if (WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
        WinHttpSendRequest(request, extra.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extra.c_str(), extra.empty() ? 0 : (DWORD)-1L,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, size = sizeof code;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
        wchar_t chosen[256] = {};
        size = sizeof chosen - sizeof(wchar_t);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, L"Sec-WebSocket-Protocol", chosen, &size, WINHTTP_NO_HEADER_INDEX)) protocol = narrow(chosen);
        if (code != 101) error = "the server answered " + std::to_string(code);
        else if (!(socket = WinHttpWebSocketCompleteUpgrade(request, 0))) error = socketError("not a WebSocket server");
    } else error = socketError("cannot connect");
    WinHttpCloseHandle(request);
    return socket;
}

static void socketRun(std::shared_ptr<SocketState> state, std::wstring url, std::string protocols, std::string headers) {
    std::string protocol, why;
    int code = 1006;
    HINTERNET connection = nullptr;
    HINTERNET session = WinHttpOpen(L"eskiu-ui", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET socket = session ? socketConnect(session, connection, url, protocols, headers, protocol, why) : nullptr;
    if (socket) {
        state->socket = socket;
        // A quiet connection is not a lost one: no limit on the wait for a message.
        DWORD never = 0;
        WinHttpSetOption(socket, WINHTTP_OPTION_RECEIVE_TIMEOUT, &never, sizeof never);
        std::thread writer(socketWriter, state);
        socketTell(state, 0, 0, protocol);
        std::string message;
        std::vector<char> buffer(65536);
        for (;;) {
            DWORD read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            DWORD error = WinHttpWebSocketReceive(socket, buffer.data(), (DWORD)buffer.size(), &read, &type);
            if (error != NO_ERROR) { why = "the connection was lost"; break; }
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                USHORT status = 1005;
                char reason[124];
                DWORD length = 0;
                WinHttpWebSocketQueryCloseStatus(socket, &status, reason, sizeof reason - 1, &length);
                code = status;
                why.assign(reason, length);
                break;
            }
            message.append(buffer.data(), read);
            if (message.size() > (64u << 20)) { code = 1009; why = "a message too long"; break; }
            bool text = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
            if (!text && type != WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) continue;
            socketTell(state, text ? 1 : 2, 0, message);
            message.clear();
        }
        bool closed;
        { std::lock_guard<std::mutex> hold(state->lock); state->ended = true; closed = state->closed; }
        state->wake.notify_all();
        if (!closed && code != 1006) WinHttpWebSocketClose(socket, (USHORT)(code == 1005 ? 1000 : code), nullptr, 0);
        // Closing the handle ends a send that waits.
        if (!closed) WinHttpCloseHandle(socket);
        writer.join();
    }
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    socketTell(state, 3, code, why);
}

// Command 18: open a connection, send a message on it or close it.
static void socketCommand(int request, int count, const char **strings) {
    if (strcmp(strings[0], "open") == 0 && count >= 4) {
        auto state = std::make_shared<SocketState>();
        state->request = request;
        sockets[request] = state;
        std::thread(socketRun, state, wide(strings[1]), std::string(strings[2]), std::string(strings[3])).detach();
        return;
    }
    auto found = sockets.find(request);
    SocketSend send{8, {}};
    if (strcmp(strings[0], "send") == 0 && count >= 3) {
        int id = atoi(strings[2]), size = ui_request_body_size(id);
        unsigned char *bytes = ui_request_body(id);
        send.kind = strings[1][0] == '1' ? 2 : 1;
        if (bytes) send.data.assign((const char *)bytes, (size_t)size);
        free(bytes);
    }
    if (found == sockets.end()) return;
    std::shared_ptr<SocketState> state = found->second;
    if (send.kind == 8) sockets.erase(found);
    { std::lock_guard<std::mutex> hold(state->lock); state->queue.push_back(std::move(send)); }
    state->wake.notify_all();
}
