# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the rendered cursor with Win32 mouse input on an interactive Windows desktop.

Requires Pillow. The test briefly takes focus, then restores the pointer position.
Screenshots are compared in memory. ScummVM writes its log to a temporary directory.
"""

import ctypes as c
from ctypes import wintypes as w
import os
import pathlib
import subprocess
import sys
import tempfile
import time

from PIL import ImageChops, ImageGrab

u = c.windll.user32
u.SetProcessDPIAware()
old = w.POINT()
u.GetCursorPos(c.byref(old))
if len(sys.argv) not in (3, 4):
    raise SystemExit("Usage: python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA [BACKEND]")
exe, data = sys.argv[1:3]
backend = sys.argv[3] if len(sys.argv) == 4 else "opengl"
work = pathlib.Path(tempfile.mkdtemp(prefix="blackdahlia-live-cursor-"))
ini, log = work / "scummvm.ini", work / "cursor.log"
ini.write_text(
    "[scummvm]\nfullscreen=false\nenable_unsupported_game_warning=false\n"
    "last_window_width=960\nlast_window_height=720\n",
    encoding="ascii",
)
env = dict(os.environ, SDL_AUDIODRIVER="dummy")
p = subprocess.Popen(
    [exe, f"--path={data}", f"--config={ini}", f"--savepath={work}",
     f"--logfile={log}", "--debuglevel=1", f"--gfx-mode={backend}",
     "--no-console", "--boot-param=67", "blackdahlia"],
    env=env,
)


def wait_for(predicate):
    for _ in range(240):
        if p.poll() is not None:
            raise RuntimeError("ScummVM exited")
        value = predicate()
        if value:
            return value
        time.sleep(0.1)
    raise RuntimeError("timed out")


def window():
    found = []

    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def visit(hwnd, unused):
        pid = w.DWORD()
        u.GetWindowThreadProcessId(hwnd, c.byref(pid))
        if pid.value == p.pid and u.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    u.EnumWindows(visit, 0)
    return found[0] if found else None


def content():
    return log.read_text(errors="replace") if log.exists() else ""


try:
    hwnd = wait_for(window)
    wait_for(lambda: "loaded detail c01z1a.pcx" in content())
    u.SetForegroundWindow(hwnd)
    wait_for(lambda: u.GetForegroundWindow() == hwnd)
    rect, origin = w.RECT(), w.POINT()
    u.GetClientRect(hwnd, c.byref(rect))
    u.ClientToScreen(hwnd, c.byref(origin))
    bbox = (origin.x, origin.y, origin.x + rect.right, origin.y + rect.bottom)

    def position(x, y):
        return round(x * rect.right / 640), round(y * rect.bottom / 480)

    def move(x, y):
        px, py = position(x, y)
        if u.GetForegroundWindow() != hwnd:
            raise RuntimeError("ScummVM lost focus during the mouse test")
        if not u.SetCursorPos(origin.x + px, origin.y + py):
            raise RuntimeError("Windows could not move the cursor")
        time.sleep(0.15)

    def click(x, y):
        move(x, y)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        u.mouse_event(0x0004, 0, 0, 0, 0)

    def verify(first, second):
        move(*first)
        image1 = ImageGrab.grab(bbox)
        move(*second)
        image2 = ImageGrab.grab(bbox)
        delta = ImageChops.difference(image1, image2)
        assert delta.getbbox(), (first, second, "cursor pixels stayed fixed")
        for point in (first, second):
            x, y = position(*point)
            assert delta.crop((x - 25, y - 25, x + 50, y + 50)).getbbox(), (point, "no local cursor change")
        print("Visible cursor moved", first, second, flush=True)

    verify((290, 85), (350, 105))
    verify((305, 230), (400, 260))
    click(335, 95)
    wait_for(lambda: "loaded detail c01z1c.pcx" in content())
    verify((305, 90), (400, 110))
    click(90, 60)
    wait_for(lambda: content().count("loaded detail c01z1a.pcx") >= 2)
    click(345, 240)
    wait_for(lambda: "loaded detail c01z1b.pcx" in content())
    verify((275, 125), (425, 155))
    click(90, 60)
    wait_for(lambda: content().count("loaded detail c01z1a.pcx") >= 3)
    verify((305, 230), (400, 260))
    click(90, 60)
    assert p.wait(timeout=8) == 0
    print("Both document close-ups and return verified.")
finally:
    u.SetCursorPos(old.x, old.y)
    if p.poll() is None:
        p.terminate()
        p.wait()
    print(log)
