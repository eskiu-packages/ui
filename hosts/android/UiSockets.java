package org.eskiu.ui;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;

// ui_socket: a WebSocket client (RFC 6455) over the system's sockets and TLS, since Android's
// SDK has none. A connection reads on a thread and writes on another; what happens on it is told
// on the UI thread.
final class UiSockets {
    private static final int CONNECT_MS = 30000, CLOSE_MS = 3000, LONGEST = 64 << 20;
    private static final SecureRandom random = new SecureRandom();
    private final UiActivity activity;
    private final Map<Integer, Connection> connections = new HashMap<>();

    UiSockets(UiActivity activity) { this.activity = activity; }

    // Command 18: open a connection, send a message on it or close it.
    void command(int request, String[] strings) {
        if (strings[0].equals("open") && strings.length >= 4) {
            Connection connection = new Connection(request);
            connections.put(request, connection);
            new Thread(() -> connection.run(strings[1], strings[2], strings[3])).start();
            return;
        }
        Connection connection = connections.get(request);
        if (strings[0].equals("send") && strings.length >= 3) {
            byte[] data = activity.nativeRequestBody(Integer.parseInt(strings[2]));
            if (connection != null) connection.write(strings[1].equals("1") ? 2 : 1, data);
        } else if (strings[0].equals("close") && connection != null) {
            connections.remove(request);
            connection.finish();
        }
    }

    // Why a connection ends: the code the server is told, and the reason.
    private static final class Broken extends IOException {
        final int code;
        Broken(int code, String why) { super(why); this.code = code; }
    }

    private final class Connection {
        final int request;
        final ExecutorService writer = Executors.newSingleThreadExecutor();
        volatile Socket socket;
        volatile OutputStream out;
        volatile boolean stopped;
        boolean closeSent;   // the writer's

        Connection(int request) { this.request = request; }

        void tell(int what, int code, byte[] data) {
            UiActivity.mainThread.post(() -> {
                if (connections.get(request) != this) return;
                if (what == 3) connections.remove(request);
                if (activity.active) activity.nativeSocket(request, what, code, data);
            });
        }

        // Queue a frame; one that cannot be written ends the reader too, which tells why.
        void write(int kind, byte[] data) {
            later(() -> {
                if (closeSent || out == null) return;
                closeSent = kind == 8;
                try { frame(kind, data); } catch (IOException error) { shut(); }
            });
        }

        private void later(Runnable work) {
            try { writer.execute(work); } catch (java.util.concurrent.RejectedExecutionException over) { /* it ended */ }
        }

        private void frame(int kind, byte[] data) throws IOException {
            int n = data.length, head = n < 126 ? 2 : n < 65536 ? 4 : 10;
            byte[] all = new byte[head + 4 + n], key = new byte[4];
            all[0] = (byte)(128 | kind);
            all[1] = (byte)(128 | (head == 2 ? n : head == 4 ? 126 : 127));
            for (int i = 2; i < head; i++) all[i] = (byte)((long)n >> 8 * (head - 1 - i));
            random.nextBytes(key);
            System.arraycopy(key, 0, all, head, 4);
            for (int i = 0; i < n; i++) all[head + 4 + i] = (byte)(data[i] ^ key[i & 3]);
            out.write(all);
            out.flush();
        }

        private void shut() {
            try { if (socket != null) socket.close(); } catch (IOException error) { /* it was closed */ }
        }

        // The app closed it: say so, and give the server a moment to answer.
        void finish() {
            stopped = true;
            write(8, new byte[] {3, (byte)232});
            later(() -> { if (out == null) shut(); });
            UiActivity.mainThread.postDelayed(() -> new Thread(this::shut).start(), CLOSE_MS);
        }

        void run(String address, String protocols, String headers) {
            int code = 1006;
            byte[] why = new byte[0];
            try {
                DataInputStream in = connect(address, protocols, headers);
                byte[] close = read(in);
                code = close.length >= 2 ? (close[0] & 255) << 8 | close[1] & 255 : 1005;
                if (close.length > 2) why = java.util.Arrays.copyOfRange(close, 2, close.length);
                write(8, close.length >= 2 ? java.util.Arrays.copyOf(close, 2) : close);
            } catch (Broken error) {
                code = error.code;
                why = error.getMessage().getBytes(StandardCharsets.UTF_8);
                if (code != 1006) write(8, new byte[] {(byte)(code >> 8), (byte)code});
            } catch (Exception error) {
                why = String.valueOf(error.getMessage() != null ? error.getMessage() : error).getBytes(StandardCharsets.UTF_8);
            }
            tell(3, code, why);
            later(this::shut);
            writer.shutdown();
        }

        private DataInputStream connect(String address, String protocols, String headers) throws Exception {
            URI url = new URI(address);
            boolean secure = "wss".equalsIgnoreCase(url.getScheme());
            String host = url.getHost();
            if (host == null || !secure && !"ws".equalsIgnoreCase(url.getScheme())) throw new Broken(1006, "invalid URL");
            // The app's network security settings, as its other requests.
            if (!secure && !android.security.NetworkSecurityPolicy.getInstance().isCleartextTrafficPermitted(host))
                throw new Broken(1006, "Cleartext traffic to " + host + " not permitted");
            int port = url.getPort() > 0 ? url.getPort() : secure ? 443 : 80;
            String name = host.startsWith("[") ? host.substring(1, host.length() - 1) : host;
            Socket plain = new Socket();
            socket = plain;
            if (stopped) throw new IOException("closed");
            plain.connect(new InetSocketAddress(name, port), CONNECT_MS);
            plain.setTcpNoDelay(true);
            plain.setSoTimeout(CONNECT_MS);
            if (secure) {
                SSLSocket tls = (SSLSocket)((SSLSocketFactory)SSLSocketFactory.getDefault()).createSocket(plain, name, port, true);
                socket = tls;
                SSLParameters parameters = tls.getSSLParameters();
                parameters.setEndpointIdentificationAlgorithm("HTTPS");
                tls.setSSLParameters(parameters);
                tls.startHandshake();
            }
            byte[] raw = new byte[16];
            random.nextBytes(raw);
            String key = android.util.Base64.encodeToString(raw, android.util.Base64.NO_WRAP);
            String path = (url.getRawPath() == null || url.getRawPath().isEmpty() ? "/" : url.getRawPath()) + (url.getRawQuery() == null ? "" : "?" + url.getRawQuery());
            StringBuilder ask = new StringBuilder("GET " + path + " HTTP/1.1\r\nHost: " + host + (port == (secure ? 443 : 80) ? "" : ":" + port)
                + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\n");
            if (!protocols.isEmpty()) ask.append("Sec-WebSocket-Protocol: ").append(protocols.replaceAll("[\r\n]", "")).append("\r\n");
            for (String line : headers.split("[\r\n]+")) if (line.indexOf(':') > 0) ask.append(line).append("\r\n");
            OutputStream stream = socket.getOutputStream();
            stream.write(ask.append("\r\n").toString().getBytes(StandardCharsets.UTF_8));
            stream.flush();
            DataInputStream in = new DataInputStream(new BufferedInputStream(socket.getInputStream(), 16384));
            String status = line(in), accept = "", protocol = "";
            for (String line; !(line = line(in)).isEmpty(); ) {
                int colon = line.indexOf(':');
                if (colon < 0) continue;
                String value = line.substring(colon + 1).trim();
                if (line.substring(0, colon).equalsIgnoreCase("Sec-WebSocket-Accept")) accept = value;
                if (line.substring(0, colon).equalsIgnoreCase("Sec-WebSocket-Protocol")) protocol = value;
            }
            String[] words = status.split(" ");
            if (words.length < 2 || !words[1].equals("101")) throw new Broken(1006, "the server answered " + (words.length < 2 ? status : words[1]));
            byte[] sum = MessageDigest.getInstance("SHA-1").digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.US_ASCII));
            if (!accept.equals(android.util.Base64.encodeToString(sum, android.util.Base64.NO_WRAP))) throw new Broken(1006, "not a WebSocket server");
            socket.setSoTimeout(0);
            out = stream;
            if (stopped) throw new IOException("closed");
            tell(0, 0, protocol.getBytes(StandardCharsets.UTF_8));
            return in;
        }

        private String line(DataInputStream in) throws IOException {
            StringBuilder text = new StringBuilder();
            for (int c; (c = in.readUnsignedByte()) != '\n'; ) {
                if (text.length() > 16384) throw new Broken(1006, "a header too long");
                if (c != '\r') text.append((char)c);
            }
            return text.toString();
        }

        // Read messages until the close frame, whose bytes it returns.
        private byte[] read(DataInputStream in) throws IOException {
            ByteArrayOutputStream parts = new ByteArrayOutputStream();
            int kind = 0;
            while (true) {
                int first = in.readUnsignedByte(), second = in.readUnsignedByte(), op = first & 15;
                boolean last = (first & 128) != 0;
                long n = second & 127;
                if (n == 126) n = in.readUnsignedShort();
                else if (n == 127) n = in.readLong();
                if ((first & 112) != 0 || (second & 128) != 0 || op > 2 && op < 8 || op > 10 || op >= 8 && (!last || n > 125)
                    || (op == 0) != (kind != 0) && op < 8) throw new Broken(1002, "the server broke the protocol");
                if (n < 0 || n > LONGEST - parts.size()) throw new Broken(1009, "a message too long");
                byte[] data = new byte[(int)n];
                in.readFully(data);
                if (op == 8) return data;
                if (op == 9) write(10, data);
                if (op >= 8) continue;
                if (op != 0) kind = op;
                parts.write(data);
                if (!last) continue;
                byte[] message = parts.toByteArray();
                if (kind == 1) {
                    try { StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(message)); }
                    catch (java.nio.charset.CharacterCodingException error) { throw new Broken(1007, "a text that is not UTF-8"); }
                }
                tell(kind, 0, message);
                parts.reset();
                kind = 0;
            }
        }
    }
}
