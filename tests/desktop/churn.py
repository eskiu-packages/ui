#!/usr/bin/env python3
"""Removed elements on macOS: tests/desktop/churn-app makes elements of every kind again at each
turn, opens and closes a modal, and pushes and pops a screen. The nodes and the views alive,
counted by `heap`, have to be the same after many turns as after a few.

    python3 tests/desktop/churn.py
"""
import json
import os
from pathlib import Path
import re
import subprocess
import time

HERE = Path(__file__).resolve().parents[2]
APP = HERE / "tests/desktop/churn-app"
ENV = {**os.environ, "UI_PORT": os.environ.get("UI_PORT", "8797")}
KINDS = ("UiHostNode", "UiTextArea", "UiTextView", "UiTextField", "UiSecureField", "UiScroll", "UiClipView")


def agent(*ops):
    result = subprocess.run([HERE / "build/ui", "agent", "macos", "--json", *ops], cwd=APP, env=ENV, capture_output=True, text=True,
                            timeout=600)
    if result.returncode != 0:
        raise SystemExit(f"FAIL ui agent macos {' '.join(ops)}:\n{result.stdout}{result.stderr}")
    return json.loads(result.stdout.strip().splitlines()[-1])


def alive():
    time.sleep(1)  # what is autoreleased goes, and the screen that slid out
    pid = subprocess.run(["pgrep", "-n", "-x", "churnapp"], capture_output=True, text=True, check=True).stdout.strip()
    heap = subprocess.run(["heap", "-s", pid], capture_output=True, text=True, check=True).stdout
    counts = {}
    for kind in KINDS:
        found = re.search(rf"^\s*(\d+)\s.*\s{kind}\s", heap, re.M)
        counts[kind] = int(found.group(1)) if found else 0
    return counts


def churn(turns):
    agent(*["tap turn"] * turns)
    for _ in range(turns // 5):
        # In real time: a screen goes when its animation ends, which a stopped clock never lets it.
        for op in ("open", "close", "push", "back"):
            agent("clock real", f"tap {op}")
            time.sleep(0.5)
    return alive()


def main():
    subprocess.run([HERE / "build/ui", "agent", "macos", "--stop"], cwd=APP, env=ENV, capture_output=True)
    try:
        agent("state")
        few, many = churn(5), churn(40)
    finally:
        subprocess.run([HERE / "build/ui", "agent", "macos", "--stop"], cwd=APP, env=ENV, capture_output=True)
    failed = False
    for kind in KINDS:
        # A few of slack: AppKit keeps the last ones a while.
        ok = few[kind] > 0 and many[kind] <= few[kind] + 5
        failed = failed or not ok
        print(("PASS " if ok else "FAIL ") + f"macos: {kind}: {few[kind]} after 5 turns, {many[kind]} after 45")
    if failed:
        raise SystemExit("FAIL churn macos")
    print("PASS churn macos")


main()
