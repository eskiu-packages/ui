// host_fetch.inc: the network with libcurl: ui_fetch, its progress and stopping it, and remote
// images. Part of host.cpp, which #includes it (one translation unit).

// libcurl, loaded on first use (no link-time dependency): fetch and remote images.
struct Curl {
    void *(*init)(void);
    int (*setopt)(void *, int, ...);
    int (*perform)(void *);
    int (*getinfo)(void *, int, ...);
    void (*cleanup)(void *);
    void *(*slistAppend)(void *, const char *);
    void (*slistFree)(void *);
    const char *(*strerror)(int);
    int (*globalInit)(long);
    void *lib;
    void *symbol(const char *name) { return dlsym(lib, name); }
};
static Curl *curl(void) {
    static Curl api;
    static int state;
    if (state) return state == 1 ? &api : nullptr;
    state = 2;
    const char *names[] = {"libcurl.so.4", "libcurl.so", "libcurl-gnutls.so.4", "libcurl.4.dylib", "libcurl.dylib"};
    void *lib = nullptr;
    for (const char *name : names) if ((lib = dlopen(name, RTLD_NOW | RTLD_LOCAL))) break;
    if (!lib) return nullptr;
#define UI_CURL(field, name) api.field = (decltype(api.field))dlsym(lib, name); if (!api.field) return nullptr;
    UI_CURL(init, "curl_easy_init") UI_CURL(setopt, "curl_easy_setopt") UI_CURL(perform, "curl_easy_perform")
    UI_CURL(getinfo, "curl_easy_getinfo") UI_CURL(cleanup, "curl_easy_cleanup") UI_CURL(slistAppend, "curl_slist_append")
    UI_CURL(slistFree, "curl_slist_free_all") UI_CURL(strerror, "curl_easy_strerror") UI_CURL(globalInit, "curl_global_init")
#undef UI_CURL
    api.lib = lib;
    api.globalInit(3);
    state = 1;
    return &api;
}

// A request under way, which the app may stop or follow.
struct FetchState { int request; std::atomic<bool> stopped{false}, watched{false}; };
static std::map<int, std::shared_ptr<FetchState>> fetches;

struct FetchCall {
    std::string url, method, headers, body, saveTo;
    bool hasBody = false;
    long timeoutMs = 0;
    std::shared_ptr<FetchState> state;
};
struct FetchResult {
    int status = 0;
    std::string body, headers;
};

static size_t curlWrite(char *data, size_t size, size_t count, void *out) {
    ((std::string *)out)->append(data, size * count);
    return size * count;
}

static int curlProgress(void *data, int64_t toReceive, int64_t received, int64_t toSend, int64_t sent) {
    FetchState *state = (FetchState *)data;
    if (state->stopped) return 1;
    if (!state->watched || (!received && !sent)) return 0;
    int request = state->request;
    onMain([=]() {
        if (!fetches.count(request)) return;
        if (sent) ui_dispatch_fetch_progress(request, 0, (double)sent, (double)toSend);
        if (received) ui_dispatch_fetch_progress(request, 1, (double)received, (double)toReceive);
    });
    return 0;
}

// One request with libcurl, on the calling thread.
static FetchResult fetchNow(const FetchCall &call) {
    FetchResult result;
    Curl *api = curl();
    if (!api) { result.body = "libcurl is not installed"; return result; }
    void *handle = api->init();
    void *list = nullptr;
    size_t start = 0;
    while (start < call.headers.size()) {
        size_t end = call.headers.find('\n', start);
        if (end == std::string::npos) end = call.headers.size();
        std::string line = call.headers.substr(start, end - start);
        if (line.find(':') != std::string::npos) list = api->slistAppend(list, line.c_str());
        start = end + 1;
    }
    api->setopt(handle, 10002, call.url.c_str());
    api->setopt(handle, 52, 1L);
    api->setopt(handle, 99, 1L);
    if (!call.method.empty() && call.method != "GET") api->setopt(handle, 10036, call.method.c_str());
    if (call.method == "HEAD") api->setopt(handle, 44, 1L);
    if (list) api->setopt(handle, 10023, list);
    if (call.hasBody) {
        api->setopt(handle, 30120, (int64_t)call.body.size());
        api->setopt(handle, 10015, call.body.data());
    }
    if (call.timeoutMs > 0) api->setopt(handle, 155, call.timeoutMs);
    std::string headerText;
    api->setopt(handle, 20011, curlWrite);
    api->setopt(handle, 10001, &result.body);
    api->setopt(handle, 20079, curlWrite);
    api->setopt(handle, 10029, &headerText);
    // Told as it goes, and stopped by returning 1.
    if (call.state) {
        api->setopt(handle, 43, 0L);
        api->setopt(handle, 20219, curlProgress);
        api->setopt(handle, 10057, call.state.get());
    }
    int code = api->perform(handle);
    if (code != 0) {
        result.body = api->strerror(code);
    } else {
        long status = 0;
        api->getinfo(handle, 0x200002, &status);
        result.status = (int)status;
        // The last response's headers (after redirects), "Name: value" lines.
        size_t at = 0;
        while (at < headerText.size()) {
            size_t end = headerText.find('\n', at);
            if (end == std::string::npos) end = headerText.size();
            std::string line = headerText.substr(at, end - at);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("HTTP/", 0) == 0) result.headers.clear();
            else if (line.find(':') != std::string::npos) result.headers += line + "\n";
            at = end + 1;
        }
    }
    if (list) api->slistFree(list);
    api->cleanup(handle);
    return result;
}

static void httpGet(const std::string &url, std::function<void(int status, std::string body)> done) {
    curl();
    std::thread([url, done]() {
        FetchCall call;
        call.url = url;
        call.method = "GET";
        FetchResult result = fetchNow(call);
        onMain([done, result]() { done(result.status, result.body); });
    }).detach();
}

// Command 10: the URL, the method, the headers, nothing, the timeout, whether there is a body and
// the file for a 2xx answer's.
static void startFetch(int request, int count, const char **strings) {
    FetchCall call;
    call.url = strings[0];
    call.method = strings[1];
    call.headers = strings[2];
    call.timeoutMs = atol(strings[4]);
    call.hasBody = strings[5][0] == '1';
    if (count >= 7) call.saveTo = strings[6];
    if (call.hasBody) {
        int size = ui_request_body_size(request);
        unsigned char *bytes = ui_request_body(request);
        if (bytes) call.body.assign((const char *)bytes, (size_t)size);
        free(bytes);
    }
    call.state = std::make_shared<FetchState>();
    call.state->request = request;
    fetches[request] = call.state;
    curl();
    std::thread([call, request]() {
        FetchResult result = fetchNow(call);
        if (!call.state->stopped && !call.saveTo.empty() && result.status >= 200 && result.status < 300) {
            std::string temporary = call.saveTo + ".part";
            FILE *file = fopen(temporary.c_str(), "wb");
            bool ok = file && fwrite(result.body.data(), 1, result.body.size(), file) == result.body.size();
            if (file) ok = fclose(file) == 0 && ok;
            ok = ok && rename(temporary.c_str(), call.saveTo.c_str()) == 0;
            if (ok) result.body.clear();
            else { result.status = 0; result.body = "could not write " + call.saveTo; }
        }
        onMain([request, result]() {
            if (!fetches.erase(request)) return;
            ui_dispatch_fetch(request, result.status, result.body.c_str(), (int)result.body.size(), result.headers.c_str());
        });
    }).detach();
}

// Command 16: stop the request, or tell its progress.
static void aboutFetch(int request, const char *what) {
    auto found = fetches.find(request);
    if (found == fetches.end()) return;
    if (strcmp(what, "cancel") != 0) { found->second->watched = true; return; }
    found->second->stopped = true;
    fetches.erase(found);
}
