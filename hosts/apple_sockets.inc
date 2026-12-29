// apple_sockets.inc: ui_socket on iOS and macOS through NSURLSessionWebSocketTask, its events on
// the main queue. Part of both hosts' host.mm, which #include it.

@interface UiSocket : NSObject <NSURLSessionWebSocketDelegate>
@property(nonatomic) int request;
@property(nonatomic, strong) NSURLSession *session;
@property(nonatomic, strong) NSURLSessionWebSocketTask *task;
@end
static NSMutableDictionary<NSNumber *, UiSocket *> *sockets;

@implementation UiSocket
// Everything here runs on the main queue (the session's delegate queue; the handlers of the
// task's own methods hop to it).
- (void)tell:(int)what code:(int)code data:(NSData *)data {
    if (sockets[@(self.request)] != self) return;
    if (what == 3) [self end];
    // The core reads a zero after the bytes.
    NSMutableData *bytes = [NSMutableData dataWithData:data ?: [NSData data]];
    [bytes increaseLengthBy:1];
    ui_dispatch_socket(self.request, what, code, (const char *)bytes.bytes, (int)(bytes.length - 1));
}
// Forgets the socket; the session lets go of its delegate once its task ends.
- (void)end {
    [sockets removeObjectForKey:@(self.request)];
    [self.session finishTasksAndInvalidate];
}
- (void)receive {
    [self.task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *message, NSError *error) {
        dispatch_async(dispatch_get_main_queue(), ^{
            // A connection that ends tells its delegate too, with the code.
            if (error || sockets[@(self.request)] != self) return;
            if (message.type == NSURLSessionWebSocketMessageTypeString) [self tell:1 code:0 data:[message.string dataUsingEncoding:NSUTF8StringEncoding]];
            else [self tell:2 code:0 data:message.data];
            [self receive];
        });
    }];
}
- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)task didOpenWithProtocol:(NSString *)protocol {
    [self tell:0 code:0 data:[protocol dataUsingEncoding:NSUTF8StringEncoding]];
    [self receive];
}
- (void)URLSession:(NSURLSession *)session webSocketTask:(NSURLSessionWebSocketTask *)task
    didCloseWithCode:(NSURLSessionWebSocketCloseCode)code reason:(NSData *)reason {
    [self tell:3 code:(int)code data:reason];
}
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error {
    NSInteger status = [task.response isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse *)task.response).statusCode : 0;
    NSString *why = status && status != 101 ? [NSString stringWithFormat:@"the server answered %ld", (long)status] : error.localizedDescription;
    int code = self.task.closeCode ? (int)self.task.closeCode : 1006;
    [self tell:3 code:code data:self.task.closeCode ? self.task.closeReason : [why dataUsingEncoding:NSUTF8StringEncoding]];
}
@end

// Command 18: open a connection, send a message on it or close it.
static void socketCommand(int request, int count, const char **strings) {
    if (!sockets) sockets = [NSMutableDictionary new];
    if (strcmp(strings[0], "open") == 0 && count >= 4) {
        UiSocket *socket = [UiSocket new];
        socket.request = request;
        sockets[@(request)] = socket;
        NSURL *url = [NSURL URLWithString:@(strings[1])];
        NSString *scheme = url.scheme.lowercaseString;
        if (!url.host || !([scheme isEqualToString:@"ws"] || [scheme isEqualToString:@"wss"])) {
            dispatch_async(dispatch_get_main_queue(), ^{ [socket tell:3 code:1006 data:[@"invalid URL" dataUsingEncoding:NSUTF8StringEncoding]]; });
            return;
        }
        NSMutableURLRequest *call = [NSMutableURLRequest requestWithURL:url];
        if (strings[2][0]) [call setValue:@(strings[2]) forHTTPHeaderField:@"Sec-WebSocket-Protocol"];
        for (NSString *line in [@(strings[3]) componentsSeparatedByString:@"\n"]) {
            NSRange colon = [line rangeOfString:@":"];
            if (colon.location == NSNotFound) continue;
            NSString *name = [[line substringToIndex:colon.location] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
            NSString *value = [[line substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            [call setValue:value forHTTPHeaderField:name];
        }
        socket.session = [NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.defaultSessionConfiguration
                                                       delegate:socket delegateQueue:NSOperationQueue.mainQueue];
        socket.task = [socket.session webSocketTaskWithRequest:call];
        socket.task.maximumMessageSize = 64 << 20;
        [socket.task resume];
        return;
    }
    UiSocket *socket = sockets[@(request)];
    if (strcmp(strings[0], "send") == 0 && count >= 3) {
        int id = atoi(strings[2]), size = ui_request_body_size(id);
        unsigned char *bytes = ui_request_body(id);
        NSData *data = bytes ? [NSData dataWithBytesNoCopy:bytes length:(NSUInteger)size freeWhenDone:YES] : [NSData data];
        NSURLSessionWebSocketMessage *message = strings[1][0] == '1' ? [[NSURLSessionWebSocketMessage alloc] initWithData:data]
            : [[NSURLSessionWebSocketMessage alloc] initWithString:[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: @""];
        // One that cannot be sent ends the connection, which its delegate is told.
        [socket.task sendMessage:message completionHandler:^(NSError *error) {}];
    } else if (strcmp(strings[0], "close") == 0 && socket) {
        [socket.task cancelWithCloseCode:NSURLSessionWebSocketCloseCodeNormalClosure reason:nil];
        [socket end];
    }
}
