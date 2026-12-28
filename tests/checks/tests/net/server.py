#!/usr/bin/env python3
"""The server of fetch.uitest: python3 -I tests/net/server.py, on 127.0.0.1:8931."""
import http.server
import time

BIG = 1 << 20


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def answer(self, body, length=None):
        self.send_response(200)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "*")
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(body) if length is None else length))
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        self.answer(b"")

    def do_GET(self):
        if self.path == "/slow":
            # Never ends: the app stops it.
            self.answer(bytes(1 << 17), BIG)
            time.sleep(20)
            self.close_connection = True
            return
        for_big = memoryview(bytes(range(256)) * (BIG // 256))
        self.answer(b"", BIG)
        for at in range(0, BIG, 1 << 16):
            self.wfile.write(for_big[at:at + (1 << 16)])
            self.wfile.flush()
            time.sleep(0.01)

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path != "/form":
            self.answer(body if self.path == "/echo" else str(len(body)).encode())
            return
        boundary = self.headers["Content-Type"].split("boundary=")[1].encode()
        parts = [part.partition(b"\r\n\r\n") for part in body.split(b"--" + boundary)[1:-1]]
        self.answer(b" ".join(head.split(b'name="')[1].split(b'"')[0] + b"=" + value[:-2].hex().encode() for head, _, value in parts))


http.server.ThreadingHTTPServer(("127.0.0.1", 8931), Handler).serve_forever()
