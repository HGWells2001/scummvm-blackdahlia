# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the rendered cursor with Win32 mouse input on an interactive Windows desktop.

Requires Pillow and, for full-screen OpenGL, DXcam 0.3 or later.
The test briefly takes focus, then restores the pointer position.
Screenshots are compared in memory. ScummVM writes its log to a temporary directory.
"""

import argparse
import ctypes as c
from ctypes import wintypes as w
import os
import pathlib
import subprocess
import tempfile
import time

from PIL import Image, ImageChops, ImageGrab

u = c.windll.user32
u.SetProcessDPIAware()
old = w.POINT()
u.GetCursorPos(c.byref(old))
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("exe")
parser.add_argument("data")
parser.add_argument("backend", nargs="?", default="opengl")
parser.add_argument("--fullscreen", action="store_true")
args = parser.parse_args()
capture_backend = None
if args.fullscreen and args.backend.startswith("opengl"):
    try:
        import dxcam as capture_backend
    except ImportError:
        parser.error("Full-screen OpenGL capture requires DXcam 0.3 or later")
work = pathlib.Path(tempfile.mkdtemp(prefix="blackdahlia-live-cursor-"))
ini, log = work / "scummvm.ini", work / "cursor.log"
ini.write_text(
    f"[scummvm]\nfullscreen={str(args.fullscreen).lower()}\n"
    f"gfx_mode={args.backend}\n"
    "enable_unsupported_game_warning=false\n"
    "last_window_width=960\nlast_window_height=720\n",
    encoding="ascii",
)
env = dict(os.environ, SDL_AUDIODRIVER="dummy")
p = subprocess.Popen(
    [args.exe, f"--path={args.data}", f"--config={ini}", f"--savepath={work}",
     f"--logfile={log}", "--debuglevel=1",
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


camera = None
try:
    hwnd = wait_for(window)
    wait_for(lambda: "loaded detail c01z1a.pcx" in content())
    u.SetForegroundWindow(hwnd)
    wait_for(lambda: u.GetForegroundWindow() == hwnd)
    rect, origin = w.RECT(), w.POINT()
    u.GetClientRect(hwnd, c.byref(rect))
    u.ClientToScreen(hwnd, c.byref(origin))
    bbox = (origin.x, origin.y, origin.x + rect.right, origin.y + rect.bottom)
    scale = min(rect.right / 640, rect.bottom / 480)
    left = (rect.right - 640 * scale) / 2
    top = (rect.bottom - 480 * scale) / 2
    if capture_backend is not None:
        # Windows GDI may return the startup screen instead of the current OpenGL frame.
        camera = capture_backend.create(output_color="BGRA")

    def position(x, y):
        return round(left + x * scale), round(top + y * scale)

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

    def capture():
        if camera is None:
            return ImageGrab.grab(bbox)
        frame = camera.grab(region=bbox, new_frame_only=False)
        if frame is None:
            raise RuntimeError("DXGI could not capture the game")
        return Image.frombytes("RGB", (frame.shape[1], frame.shape[0]), frame.tobytes(), "raw", "BGRX")

    def verify(first, second):
        move(*first)
        image1 = capture()
        move(*second)
        image2 = capture()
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
