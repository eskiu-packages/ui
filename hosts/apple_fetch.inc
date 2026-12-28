// apple_fetch.inc: ui_fetch on iOS and macOS through NSURLSession, its answers and progress on
// the main queue. Part of both hosts' host.mm, which #include it.

static NSMutableDictionary<NSNumber *, NSURLSessionTask *> *fetches;

// Tells the core how far a request is: what it received by observing the task, and what it sent
// as the task's delegate (observing that says nothing).
@interface UiFetchWatch : NSObject <NSURLSessionTaskDelegate>
@property(nonatomic) int request;
@property(nonatomic, strong) NSURLSessionTask *task;
@end
@implementation UiFetchWatch
- (void)tell:(bool)receiving done:(double)done total:(double)total {
    int request = self.request;
    dispatch_async(dispatch_get_main_queue(), ^{ if (fetches[@(request)]) ui_dispatch_fetch_progress(request, receiving, done, total > 0 ? total : 0); });
}
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    NSURLSessionTask *task = object;
    [self tell:true done:task.countOfBytesReceived total:task.countOfBytesExpectedToReceive];
}
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didSendBodyData:(int64_t)sent
    totalBytesSent:(int64_t)done totalBytesExpectedToSend:(int64_t)total {
    [self tell:false done:done total:total];
}
- (void)start {
    [self.task addObserver:self forKeyPath:@"countOfBytesReceived" options:0 context:nil];
    if (@available(iOS 15.0, macOS 12.0, *)) self.task.delegate = self;
}
- (void)stop { [self.task removeObserver:self forKeyPath:@"countOfBytesReceived"]; }
@end
static NSMutableDictionary<NSNumber *, UiFetchWatch *> *fetchWatches;

// The request is over: its answer, unless the app stopped it.
static void fetchDone(int request, int status, NSData *body, NSString *headers) {
    [fetchWatches[@(request)] stop];
    [fetchWatches removeObjectForKey:@(request)];
    if (!fetches[@(request)]) return;
    [fetches removeObjectForKey:@(request)];
    // The core reads a zero after the body.
    NSMutableData *text = [NSMutableData dataWithData:body ?: [NSData data]];
    [text increaseLengthBy:1];
    ui_dispatch_fetch(request, status, (const char *)text.bytes, (int)(text.length - 1), headers.UTF8String);
}

// Command 10: the URL, the method, the headers, nothing, the timeout, whether there is a body and
// the file for a 2xx answer's.
static void startFetch(int request, int count, const char **strings) {
    if (!fetches) { fetches = [NSMutableDictionary new]; fetchWatches = [NSMutableDictionary new]; }
    NSData *body = nil;
    if (strings[5][0] == '1') {
        int size = ui_request_body_size(request);
        unsigned char *bytes = ui_request_body(request);
        body = bytes ? [NSData dataWithBytesNoCopy:bytes length:(NSUInteger)size freeWhenDone:YES] : [NSData data];
    }
    NSURL *url = [NSURL URLWithString:@(strings[0])];
    if (!url) { ui_dispatch_fetch(request, 0, "invalid URL", 11, ""); return; }
    NSMutableURLRequest *call = [NSMutableURLRequest requestWithURL:url];
    call.HTTPMethod = @(strings[1]);
    for (NSString *line in [@(strings[2]) componentsSeparatedByString:@"\n"]) {
        NSRange colon = [line rangeOfString:@":"];
        if (colon.location == NSNotFound) continue;
        NSString *name = [[line substringToIndex:colon.location] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
        NSString *value = [[line substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        [call setValue:value forHTTPHeaderField:name];
    }
    int timeout = atoi(strings[4]);
    if (timeout > 0) call.timeoutInterval = timeout / 1000.0;
    NSString *saveTo = count >= 7 && strings[6][0] ? @(strings[6]) : nil;
    void (^done)(NSData *, NSURLResponse *, NSError *) = ^(NSData *data, NSURLResponse *response, NSError *error) {
        int status = error ? 0 : [response isKindOfClass:NSHTTPURLResponse.class] ? (int)((NSHTTPURLResponse *)response).statusCode : 200;
        if (saveTo && status >= 200 && status < 300) {
            NSError *writing = nil;
            [data ?: [NSData data] writeToFile:saveTo options:NSDataWritingAtomic error:&writing];
            if (writing) { status = 0; error = writing; }
            data = nil;
        }
        if (error) data = [error.localizedDescription dataUsingEncoding:NSUTF8StringEncoding];
        NSMutableString *headers = [NSMutableString new];
        if (status && [response isKindOfClass:NSHTTPURLResponse.class]) {
            [((NSHTTPURLResponse *)response).allHeaderFields enumerateKeysAndObjectsUsingBlock:^(id name, id value, BOOL *stop) {
                [headers appendFormat:@"%@: %@\n", name, value];
            }];
        }
        dispatch_async(dispatch_get_main_queue(), ^{ fetchDone(request, status, data, headers); });
    };
    // An upload task, so what it sends is counted.
    NSURLSessionTask *task = body ? [NSURLSession.sharedSession uploadTaskWithRequest:call fromData:body completionHandler:done]
                                  : [NSURLSession.sharedSession dataTaskWithRequest:call completionHandler:done];
    fetches[@(request)] = task;
    // Once the commit is applied: whether the app follows it comes right after.
    dispatch_async(dispatch_get_main_queue(), ^{ if (fetches[@(request)] == task) [task resume]; });
}

// Command 16: stop the request, or tell its progress.
static void aboutFetch(int request, const char *what) {
    NSURLSessionTask *task = fetches[@(request)];
    if (!task) return;
    if (strcmp(what, "cancel") == 0) {
        [fetchWatches[@(request)] stop];
        [fetchWatches removeObjectForKey:@(request)];
        [fetches removeObjectForKey:@(request)];
        [task cancel];
    } else if (!fetchWatches[@(request)]) {
        UiFetchWatch *watch = [UiFetchWatch new];
        watch.request = request;
        watch.task = task;
        [watch start];
        fetchWatches[@(request)] = watch;
    }
}
