#!/usr/bin/env python3
"""Views over a native view on a desktop host: tests/desktop/glass-app puts elements of every
kind over a plain green one, which has to show wherever they leave it clear (docs/hosts.md).

    python3 tests/desktop/glass.py windows      # or macos

It drives the app with `ui agent` and reads the colors of its screenshot.
"""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import zlib

HERE = Path(__file__).resolve().parents[2]
APP = HERE / "tests/desktop/glass-app"
HOST = sys.argv[1] if len(sys.argv) > 1 else {"darwin": "macos", "win32": "windows"}.get(sys.platform, "")
UI = HERE / ("build/ui.exe" if sys.platform == "win32" else "build/ui")
ENV = {**os.environ, "UI_PORT": os.environ.get("UI_PORT", "8798")}
GREEN = (0, 200, 0)
BLEND = 55  # macOS mixes in the display's color space
failures = []


def agent(*ops):
    result = subprocess.run([UI, "agent", HOST, "--json", *ops], cwd=APP, env=ENV, capture_output=True, text=True, timeout=600)
    if result.returncode != 0:
        raise SystemExit(f"FAIL ui agent {HOST} {' '.join(ops)}:\n{result.stdout}{result.stderr}")
    return json.loads(result.stdout.strip().splitlines()[-1])


def pixels(path):
    """A PNG's size and its rows of (r, g, b)."""
    data, at, body = Path(path).read_bytes(), 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IHDR":
            w, h, depth, color = struct.unpack(">IIBB", data[at + 8:at + 18])
        elif kind == b"IDAT":
            body += data[at + 8:at + 8 + size]
        at += size + 12
    assert depth == 8 and color in (2, 6), f"a PNG of depth {depth}, color {color}"
    n = 3 if color == 2 else 4
    raw, rows, last, at = zlib.decompress(body), [], bytearray(w * n), 0
    for _ in range(h):
        kind, row = raw[at], bytearray(raw[at + 1:at + 1 + w * n])
        at += 1 + w * n
        for i in range(w * n):
            a, b, c = row[i - n] if i >= n else 0, last[i], last[i - n] if i >= n else 0
            if kind == 1:
                row[i] = (row[i] + a) & 255
            elif kind == 2:
                row[i] = (row[i] + b) & 255
            elif kind == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif kind == 4:
                p, pa, pb, pc = a + b - c, abs(b - c), abs(a - c), abs(a + b - 2 * c)
                row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(row)
        last = row
    return w, h, lambda x, y: tuple(rows[y][x * n:x * n + 3])


def close(a, b, by):
    return all(abs(x - y) <= by for x, y in zip(a, b))


def main():
    shot = HERE / f"build/glass-{HOST}.png"
    shot.parent.mkdir(exist_ok=True)
    subprocess.run([UI, "agent", HOST, "--stop"], cwd=APP, env=ENV, capture_output=True)
    try:
        agent("state")
        found = {node["test_id"]: node for node in agent("layout")["frames"] if node.get("test_id")}
        agent("clock settle")
        agent(f"screenshot {shot}")
        w, _, at = pixels(shot)
        frame = lambda name: [found[name][side] for side in ("x", "y", "width", "height")]
        scale = w / frame("stage")[2]

        def color(name, dx, dy):
            x, y, bw, bh = frame(name)
            return at(int((x + dx * bw) * scale), int((y + dy * bh) * scale))

        def expect(what, have, want, by=12):
            ok = close(have, want, by)
            print(("PASS " if ok else "FAIL ") + f"{HOST}: {what}: {have}" + ("" if ok else f", expected {want}"))
            if not ok:
                failures.append(what)

        expect("the stage in the open", color("stage", 0.7, 0.5), GREEN)
        expect("beside a text's letters", color("counts", 0.995, 0.02), GREEN)
        expect("a picture's clear corner", color("logo", 0.02, 0.02), GREEN)
        expect("half red", color("faded", 0.5, 0.5), (128, 100, 0), BLEND)
        expect("a dark veil", color("veil", 0.5, 0.5), (0, 100, 0), BLEND)
        expect("outside its round corner", color("veil", 0.03, 0.03), GREEN)
        expect("a turned box", color("turned", 0.5, 0.5), (255, 200, 0))
        expect("outside the turned box", color("turned", 0.03, 0.03), GREEN)
        expect("the panel", color("panel", 0.97, 0.5), (255, 255, 255))
        expect("a badge of its own", color("badge", 0.5, 0.5), (255, 255, 255))
        expect("a field's veil", color("clear-field", 0.9, 0.5), (0, 106, 0), BLEND)
        # Above its button, whose bezel is white on macOS 15.
        expect("an opaque bar", color("bar", 0.1, 0.05), (10, 10, 10))
        expect("a round element on another", color("round", 0.5, 0.5), (0, 0, 255), BLEND)
        expect("outside its corner, the other", color("round", 0.03, 0.03), (255, 200, 0), BLEND)
        expect("a clear element on another", color("target", 0.5, 0.5), (255, 200, 0), BLEND)
        expect("a gradient's top", color("on-shade", 0.9, 0.05), (242, 0, 13), BLEND)
        expect("a gradient's bottom", color("on-shade", 0.9, 0.95), (13, 0, 242), BLEND)
        # The elements still take their input, and the picture follows.
        agent("tap open", "clock settle")
        # On macOS a Modal is a sheet, a window of its own.
        if HOST == "windows":
            agent(f"screenshot {shot}")
            _, _, at = pixels(shot)
            expect("a modal dims the stage", at(int(w * 0.7), int(100 * scale)), (0, 120, 0), BLEND)
        agent("tap sheet-close", "clock settle")
        agent("tap bare", "clock settle")
        agent(f"screenshot {shot}")
        _, _, at = pixels(shot)
        expect("without the interface", at(int(60 * scale), int(60 * scale)), GREEN)
    finally:
        subprocess.run([UI, "agent", HOST, "--stop"], cwd=APP, env=ENV, capture_output=True)
    if failures:
        raise SystemExit(f"FAIL glass {HOST}: {len(failures)}")
    print(f"PASS glass {HOST}")


main()
