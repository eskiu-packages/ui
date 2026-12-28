package org.eskiu.ui;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

// ui_fetch through HttpURLConnection, each request on its own thread; its answer and progress
// come back on the UI thread.
final class UiFetch {
    private final UiActivity activity;
    private final Map<Integer, Call> calls = new HashMap<>();

    UiFetch(UiActivity activity) { this.activity = activity; }

    // A request under way. `stopped` and `watched` are set on the UI thread and read on its own.
    private static final class Call {
        volatile boolean stopped, watched;
        volatile HttpURLConnection connection;
    }

    // Command 16: stop the request, or tell its progress.
    void about(int request, String what) {
        Call call = calls.get(request);
        if (call == null) return;
        if (!what.equals("cancel")) { call.watched = true; return; }
        calls.remove(request);
        call.stopped = true;
        HttpURLConnection connection = call.connection;
        // Closing a connection waits for the network, which the UI thread may not.
        if (connection != null) new Thread(connection::disconnect).start();
    }

    private void progress(int request, Call call, boolean receiving, long done, long total) {
        if (!call.watched || call.stopped) return;
        UiActivity.mainThread.post(() -> { if (activity.active && !call.stopped) activity.nativeFetchProgress(request, receiving, done, Math.max(0, total)); });
    }

    // Command 10: the URL, the method, the headers, nothing, the timeout, whether there is a body
    // and the file for a 2xx answer's.
    void start(int request, String[] strings) {
        Call call = new Call();
        calls.put(request, call);
        byte[] sent = strings[5].equals("1") ? activity.nativeRequestBody(request) : null;
        new Thread(() -> {
            int status = 0;
            byte[] body;
            StringBuilder headers = new StringBuilder();
            try {
                HttpURLConnection connection = (HttpURLConnection)new URL(strings[0]).openConnection();
                call.connection = connection;
                connection.setRequestMethod(strings[1]);
                for (String line : strings[2].split("\n")) {
                    int colon = line.indexOf(':');
                    if (colon > 0) connection.setRequestProperty(line.substring(0, colon).trim(), line.substring(colon + 1).trim());
                }
                int timeout = Integer.parseInt(strings[4]);
                if (timeout > 0) { connection.setConnectTimeout(timeout); connection.setReadTimeout(timeout); }
                if (sent != null) {
                    connection.setDoOutput(true);
                    connection.setFixedLengthStreamingMode(sent.length);
                    try (OutputStream out = connection.getOutputStream()) {
                        for (int at = 0; at < sent.length && !call.stopped; ) {
                            int n = Math.min(16384, sent.length - at);
                            out.write(sent, at, n);
                            at += n;
                            progress(request, call, false, at, sent.length);
                        }
                    }
                }
                status = connection.getResponseCode();
                InputStream stream = status >= 400 ? connection.getErrorStream() : connection.getInputStream();
                // FetchRequest.save_to: a 2xx body goes to the file whole (a partial file first).
                String saveTo = strings.length >= 7 ? strings[6] : "";
                boolean saving = !saveTo.isEmpty() && status >= 200 && status < 300;
                File partial = new File(saveTo + ".part");
                long total = connection.getContentLengthLong(), received = 0;
                try (OutputStream out = saving ? new FileOutputStream(partial) : new ByteArrayOutputStream()) {
                    if (stream != null) {
                        byte[] buffer = new byte[16384];
                        for (int n; !call.stopped && (n = stream.read(buffer)) > 0; ) {
                            out.write(buffer, 0, n);
                            received += n;
                            progress(request, call, true, received, total);
                        }
                        stream.close();
                    }
                    body = saving ? new byte[0] : ((ByteArrayOutputStream)out).toByteArray();
                }
                if (call.stopped) { if (saving) partial.delete(); return; }
                if (saving && !partial.renameTo(new File(saveTo))) throw new IOException("cannot write " + saveTo);
                for (Map.Entry<String, List<String>> header : connection.getHeaderFields().entrySet()) {
                    if (header.getKey() != null) headers.append(header.getKey()).append(": ").append(String.join(", ", header.getValue())).append('\n');
                }
                connection.disconnect();
            } catch (Exception error) {
                status = 0;
                body = error.toString().getBytes(StandardCharsets.UTF_8);
            }
            final int code = status;
            final byte[] answer = body;
            UiActivity.mainThread.post(() -> {
                if (call.stopped) return;
                calls.remove(request);
                if (activity.active) activity.nativeFetch(request, code, answer, headers.toString());
            });
        }).start();
    }
}
