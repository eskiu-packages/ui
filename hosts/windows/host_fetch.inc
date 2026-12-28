// host_fetch.inc: the network with WinHTTP: ui_fetch, its progress and stopping it, and remote
// images. Part of host.cpp, which #includes it (one translation unit).

// A request under way, which the app may stop or follow.
struct FetchState { int request; std::atomic<bool> stopped{false}, watched{false}; };
static std::map<int, std::shared_ptr<FetchState>> fetches;

static void fetchTold(FetchState *state, bool receiving, double done, double total) {
    if (!state || !state->watched || state->stopped) return;
    int request = state->request;
    onMain([=]() { if (fetches.count(request)) ui_dispatch_fetch_progress(request, receiving, done, total); });
}

static bool httpGet(const std::wstring &url, const std::string &method, const std::string &headers, const std::string *body,
                    int timeoutMs, int &status, std::vector<uint8_t> &out, std::string &responseHeaders, std::string &error, FetchState *state) {
    URL_COMPONENTS parts = {sizeof parts};
    wchar_t host[256] = {}, path[4096] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 255;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 4095;
    parts.dwExtraInfoLength = 1;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) { error = "invalid URL"; return false; }
    std::wstring target = path;
    if (parts.lpszExtraInfo && parts.dwExtraInfoLength) target.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    HINTERNET session = WinHttpOpen(L"eskiu-ui", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "the network is not available"; return false; }
    if (timeoutMs > 0) WinHttpSetTimeouts(session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
    HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, wide(method.c_str()).c_str(), target.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    bool ok = false;
    if (request) {
        std::wstring extra = wide(headers.c_str());
        // Each line ends in CR LF for WinHTTP; a line that already does is kept.
        for (size_t at = 0; (at = extra.find(L'\n', at)) != std::wstring::npos; at += 2) {
            if (at > 0 && extra[at - 1] == L'\r') { at -= 1; continue; }
            extra.replace(at, 1, L"\r\n");
        }
        std::string sent = body ? *body : std::string();
        LPCWSTR lines = extra.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extra.c_str();
        DWORD linesLength = extra.empty() ? 0 : (DWORD)-1L;
        if (state && state->watched && !sent.empty()) {
            // A piece at a time, to tell how far it is.
            ok = WinHttpSendRequest(request, lines, linesLength, WINHTTP_NO_REQUEST_DATA, 0, (DWORD)sent.size(), 0);
            for (size_t at = 0; ok && at < sent.size() && !state->stopped;) {
                DWORD wrote = 0;
                ok = WinHttpWriteData(request, sent.data() + at, (DWORD)std::min<size_t>(16384, sent.size() - at), &wrote);
                at += wrote;
                fetchTold(state, false, at, sent.size());
            }
            ok = ok && !state->stopped && WinHttpReceiveResponse(request, nullptr);
        } else ok = WinHttpSendRequest(request, lines, linesLength, sent.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)sent.data(),
                                       (DWORD)sent.size(), (DWORD)sent.size(), 0) &&
                    WinHttpReceiveResponse(request, nullptr);
        if (ok) {
            DWORD code = 0, size = sizeof code;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
            status = (int)code;
            DWORD length = 0;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &length, WINHTTP_NO_HEADER_INDEX);
            if (length) {
                std::wstring raw(length / sizeof(wchar_t), L'\0');
                if (WinHttpQueryHeaders(request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, &raw[0], &length, WINHTTP_NO_HEADER_INDEX)) {
                    std::string all = narrow(raw.c_str());
                    // The status line goes; each header on a line of its own.
                    size_t first = all.find("\r\n");
                    all = first == std::string::npos ? std::string() : all.substr(first + 2);
                    for (size_t at; (at = all.find("\r\n")) != std::string::npos;) all.replace(at, 2, "\n");
                    while (!all.empty() && all.back() == '\n' && all.size() > 1 && all[all.size() - 2] == '\n') all.pop_back();
                    responseHeaders = all;
                }
            }
            wchar_t known[32] = {};
            DWORD knownSize = sizeof known;
            double total = WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, known, &knownSize, WINHTTP_NO_HEADER_INDEX) ? _wtof(known) : 0;
            while (!state || !state->stopped) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available) || available == 0) break;
                size_t at = out.size();
                out.resize(at + available);
                DWORD got = 0;
                if (!WinHttpReadData(request, out.data() + at, available, &got)) { ok = false; break; }
                out.resize(at + got);
                fetchTold(state, true, out.size(), total);
            }
        }
        if (!ok) {
            wchar_t message[256] = {};
            DWORD code = GetLastError();
            FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS, GetModuleHandleW(L"winhttp.dll"), code, 0, message, 255, nullptr);
            error = message[0] ? narrow(message) : "the request failed (error " + std::to_string(code) + ")";
            while (!error.empty() && (error.back() == '\n' || error.back() == '\r')) error.pop_back();
        }
        WinHttpCloseHandle(request);
    } else error = "could not connect";
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}

// Command 10: the URL, the method, the headers, nothing, the timeout, whether there is a body and
// the file for a 2xx answer's. The thread starts once the commit is applied: whether the app
// follows it comes right after.
static void startFetch(int request, int count, const char **strings) {
    std::wstring url = wide(strings[0]);
    std::string method = strings[1], headers = strings[2], body;
    bool hasBody = strings[5][0] == '1';
    int timeout = atoi(strings[4]);
    std::string saveTo = count >= 7 ? strings[6] : "";
    if (hasBody) {
        int size = ui_request_body_size(request);
        unsigned char *bytes = ui_request_body(request);
        if (bytes) body.assign((const char *)bytes, (size_t)size);
        free(bytes);
    }
    std::shared_ptr<FetchState> state = std::make_shared<FetchState>();
    state->request = request;
    fetches[request] = state;
    auto run = [=]() {
        int status = 0;
        std::vector<uint8_t> bytes;
        std::string responseHeaders, error;
        bool ok = httpGet(url, method, headers, hasBody ? &body : nullptr, timeout, status, bytes, responseHeaders, error, state.get());
        std::string text;
        if (state->stopped) return;
        if (!ok) status = 0, text = error;
        else if (!saveTo.empty() && status >= 200 && status < 300) {
            // Whole or not at all: a partial file first.
            std::wstring path = wide(saveTo.c_str()), partial = path + L".part";
            FILE *file = _wfopen(partial.c_str(), L"wb");
            bool wrote = file && fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
            if (file) wrote = fclose(file) == 0 && wrote;
            if (!wrote || !MoveFileExW(partial.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) status = 0, text = "could not write " + saveTo;
        } else text.assign(bytes.begin(), bytes.end());
        onMain([=]() {
            if (fetches.erase(request)) ui_dispatch_fetch(request, status, text.c_str(), (int)text.size(), responseHeaders.c_str());
        });
    };
    onMain([run]() { std::thread(run).detach(); });
}

// Command 16: stop the request, or tell its progress.
static void aboutFetch(int request, const char *what) {
    auto found = fetches.find(request);
    if (found == fetches.end()) return;
    if (strcmp(what, "cancel") != 0) { found->second->watched = true; return; }
    found->second->stopped = true;
    fetches.erase(found);
}
