# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the rendered cursor with Win32 mouse input on an interactive Windows desktop.

Requires Pillow and, for full-screen OpenGL, DXcam 0.3 or later.
The test briefly takes focus, then restores the pointer position.
Screenshots are compared in memory. ScummVM writes its log to a temporary directory.
"""

import argparse
import ctypes as c
from ctypes import wintypes as w
import gzip
import io
import math
import os
import pathlib
import re
import runpy
import shutil
import struct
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
fixtures = parser.add_mutually_exclusive_group()
fixtures.add_argument("--telegram-save", type=pathlib.Path, help="test P68 from the mode 119 save")
fixtures.add_argument("--menu-save", type=pathlib.Path, help="test the original menu from the mode 20 save")
fixtures.add_argument("--scummvm-menu-save", type=pathlib.Path, help="check F5 and the native ScummVM save and load dialogs")
fixtures.add_argument("--scummvm-video-save", type=pathlib.Path, help="toggle original video rendering from the ScummVM menu")
fixtures.add_argument("--finale-save", type=pathlib.Path, help="play L22 with the mouse from the continuous mode 171 save")
fixtures.add_argument("--dialogue", action="store_true", help="test the original dialogue scroll arrows")
fixtures.add_argument("--subtitles", action="store_true", help="test the subtitles of the original library interview")
fixtures.add_argument("--inventory-scroll", action="store_true", help="test the original inventory list and scroll buttons")
fixtures.add_argument("--inventory-pages", action="store_true", help="test the tall inventory pages and their original hot spots")
fixtures.add_argument("--invitation-save", type=pathlib.Path, help="check the inventory invitation from Black Dahlia slot 064")
fixtures.add_argument("--inventory-revolver", action="store_true", help="test all grip frames and retrieve the original inventory key")
fixtures.add_argument("--office-cabinet", action="store_true", help="use the revolver safety on the original office cabinet")
fixtures.add_argument("--revolver-drawer", action="store_true", help="move the original P0 sheet to reveal the revolver")
fixtures.add_argument("--map-photos", action="store_true", help="compare map highlights with the original aligned bitmap rows")
fixtures.add_argument("--toolbar-save", type=pathlib.Path, help="check the original toolbar highlights and click targets from a save")
fixtures.add_argument("--music-slider", action="store_true", help="check the music slider placement, drag and mixer settings")
fixtures.add_argument("--dresser-key", action="store_true", help="retry the original P15 lock after cancelling with the key in use")
fixtures.add_argument("--bellhop-door-save", type=pathlib.Path, help="click the C18A transom from the mode 37 save")
fixtures.add_argument("--crypt-object", choices=("artifact", "rocks"), help="use the original optional crypt objects")
fixtures.add_argument("--rune-mesh", action="store_true", help="test the 3D rune board inside the original inventory")
fixtures.add_argument("--rune-solution", type=pathlib.Path, help="replay the P2 drags recorded in a mode 75 log")
fixtures.add_argument("--window-shutter", action="store_true", help="test the original P29 shutter drag")
fixtures.add_argument("--fire-escape-window", action="store_true", help="test all four scrollable L11 window views")
fixtures.add_argument("--dream-passage", action="store_true", help="enter and leave the D02A portal with the mouse")
fixtures.add_argument("--panorama-spin", action="store_true", help="trigger the original spin film in both directions")
fixtures.add_argument("--scene-labels", choices=("lockers", "cassandra", "temple"), help="test original AGES panorama labels")
fixtures.add_argument("--pipe-valves", action="store_true", help="test the original P32 valve drag and solution")
fixtures.add_argument("--antechamber-bars", action="store_true", help="test the original P34 lever clicks and bars")
fixtures.add_argument("--winslow-crate", action="store_true", help="test all 19 clicks and both inspection views of P59")
fixtures.add_argument("--winslow-crate-save", type=pathlib.Path, help="walk to P59 from a T03/N2 save after reading the baggage chart")
fixtures.add_argument("--tower-panels", action="store_true", help="test hover, clicks and the solution of the P35 tower panels")
fixtures.add_argument("--santini-report", action="store_true", help="test the overlapping hotspots and three pages of Santini's report")
fixtures.add_argument("--santini-solitaire", action="store_true", help="test P78 pegs, pile and return to the desk")
fixtures.add_argument("--compass-save", type=pathlib.Path, help="check the compass and camera rotation from checkpoint 063 or 059")
fixtures.add_argument("--graveyard-grate-save", type=pathlib.Path, help="click the upper C39B grate from checkpoint 061")
fixtures.add_argument("--candle-pins", action="store_true", help="solve the original P36 candle pins with the mouse")
fixtures.add_argument("--treasure-keys", action="store_true", help="remove, reinsert and turn the P40 keys with the mouse")
fixtures.add_argument("--slider-code", action="store_true", help="type the original P46 code from the E09 close-up")
fixtures.add_argument("--slider-solution", action="store_true", help="solve the E09 slider lock with the mouse")
fixtures.add_argument("--text-prompt", choices=("phone", "conductor"), help="test the original typed response")
args = parser.parse_args()
if args.telegram_save and (args.fullscreen or args.backend != "opengl"):
    parser.error("The P68 inventory test uses a windowed OpenGL build")
capture_backend = None
if args.fullscreen and args.backend.startswith("opengl"):
    try:
        import dxcam as capture_backend
    except ImportError:
        parser.error("Full-screen OpenGL capture requires DXcam 0.3 or later")
work = pathlib.Path(tempfile.mkdtemp(prefix="blackdahlia-live-cursor-"))
ini, log = work / "scummvm.ini", work / "cursor.log"
shortcut = "blackdahlia_hotkey_2=k\n" if args.office_cabinet else ""
initial_volume = "music_volume=128\n" if args.music_slider else ""
if args.slider_solution or args.santini_solitaire:
    initial_volume = "music_volume=0\nspeech_volume=0\nsfx_volume=192\n"
scummvm_menu_config = "gui_saveload_chooser=list\n" if args.scummvm_menu_save else ""
ini.write_text(
    f"[scummvm]\nfullscreen={str(args.fullscreen).lower()}\n"
    f"gfx_mode={args.backend}\n"
    f"subtitles={str(args.subtitles).lower()}\n"
    f"{shortcut}"
    f"{initial_volume}"
    f"{scummvm_menu_config}"
    "enable_unsupported_game_warning=false\n"
    "last_window_width=960\nlast_window_height=720\n"
    "\n[blackdahlia]\nengineid=blackdahlia\ngameid=blackdahlia\n"
    f"path={pathlib.Path(args.data).resolve()}\n",
    encoding="utf-8",
)
env = dict(os.environ, SDL_AUDIODRIVER="dummy")
if args.slider_solution:
    slider_audio = work / "slider-audio.raw"
    env.update(SDL_AUDIODRIVER="disk", SDL_DISKAUDIOFILE=str(slider_audio))
if args.santini_solitaire:
    solitaire_audio = work / "solitaire-audio.raw"
    env.update(SDL_AUDIODRIVER="disk", SDL_DISKAUDIOFILE=str(solitaire_audio))
startup = "--boot-param=67"
ready = "loaded detail c01z1a.pcx"
if args.telegram_save:
    shutil.copyfile(args.telegram_save, work / "blackdahlia.076")
    startup = "-x76"
    ready = "loaded 3 original mouse cursors"
elif args.menu_save:
    for slot in range(77, 86):
        shutil.copyfile(args.menu_save, work / f"blackdahlia.{slot:03}")
    startup = "--boot-param=0"
    ready = "opened the original MAINMENU.SMK"
elif args.toolbar_save or args.scummvm_menu_save or args.scummvm_video_save:
    shutil.copyfile(args.toolbar_save or args.scummvm_menu_save or args.scummvm_video_save, work / "blackdahlia.077")
    startup = "-x77"
    ready = "loaded 3 original mouse cursors"
elif args.music_slider:
    startup = "--boot-param=0"
    ready = "opened the original MAINMENU.SMK"
elif args.dresser_key:
    startup = "--boot-param=191"
    ready = "opened the original dresser lock"
elif args.bellhop_door_save:
    shutil.copyfile(args.bellhop_door_save, work / "blackdahlia.076")
    startup = "-x76"
    ready = "loaded 3 original mouse cursors"
elif args.finale_save:
    shutil.copyfile(args.finale_save, work / "blackdahlia.047")
    startup = "-x47"
    ready = "loaded 3 original mouse cursors"
elif args.compass_save:
    shutil.copyfile(args.compass_save, work / "blackdahlia.076")
    startup = "-x76"
    ready = "loaded 3 original mouse cursors"
elif args.graveyard_grate_save:
    shutil.copyfile(args.graveyard_grate_save, work / "blackdahlia.061")
    startup = "-x61"
    ready = "loaded 3 original mouse cursors"
elif args.candle_pins:
    startup = "--boot-param=205"
    ready = "opened the original P36 candle pins"
elif args.treasure_keys:
    startup = "--boot-param=206"
    ready = "opened the original P40 key locks"
elif args.invitation_save:
    shutil.copyfile(args.invitation_save, work / "blackdahlia.064")
    startup = "-x64"
    ready = "loaded 3 original mouse cursors"
elif args.dialogue:
    startup = "--boot-param=122"
    ready = "opened original AGES choices in style 1"
elif args.subtitles:
    startup = "--boot-param=127"
    ready = "showing original movie subtitles"
elif args.inventory_scroll or args.rune_mesh or args.rune_solution:
    startup = "--boot-param=139"
    ready = "opened the original INVENTOR.PCX inventory"
elif args.inventory_pages:
    startup = "--boot-param=174"
    ready = "opened the original INVENTOR.PCX inventory"
elif args.inventory_revolver:
    startup = "--boot-param=183"
    ready = "opened the original INVENTOR.PCX inventory"
elif args.office_cabinet:
    startup = "--boot-param=184"
    ready = "loaded 3 original mouse cursors"
elif args.revolver_drawer:
    startup = "--boot-param=189"
    ready = "opened the original P0 drawer with the revolver covered"
elif args.map_photos:
    startup = "--boot-param=190"
    ready = "opened world map WMAP1A.PCX"
elif args.crypt_object:
    startup = "--boot-param=188" if args.crypt_object == "artifact" else "--boot-param=187"
    ready = "movie e08mid.smk displayed" if args.crypt_object == "artifact" else "movie e10z3.smk displayed"
elif args.window_shutter:
    startup = "--boot-param=143"
    ready = "opened original P29 shutter 9"
elif args.fire_escape_window:
    startup = "--boot-param=175"
    ready = "opened fixed view l11_window1 at (20,90), 600x300 from row 262"
elif args.dream_passage:
    startup = "--boot-param=199"
    ready = "loaded 3 original mouse cursors"
elif args.panorama_spin:
    startup = "--boot-param=176"
    ready = "loaded 3 original mouse cursors"
elif args.scene_labels:
    modes = {"lockers": 180, "cassandra": 181, "temple": 182}
    startup = f"--boot-param={modes[args.scene_labels]}"
    ready = "loaded 3 original mouse cursors"
elif args.pipe_valves:
    startup = "--boot-param=147"
    ready = "opened original P32 pipe valves"
elif args.antechamber_bars:
    startup = "--boot-param=150"
    ready = "opened original P34 antechamber bars"
elif args.winslow_crate or args.winslow_crate_save:
    if args.winslow_crate_save:
        shutil.copyfile(args.winslow_crate_save, work / "blackdahlia.053")
    startup = "--boot-param=210" if args.winslow_crate_save else "--boot-param=173"
    ready = "opened the original P59 crate"
elif args.tower_panels:
    startup = "--boot-param=202"
    ready = "opened the original P35 tower panels"
elif args.santini_report:
    startup = "--boot-param=203"
    ready = "loaded detail c31z0"
elif args.santini_solitaire:
    startup = "--boot-param=216"
    ready = "opened C33A desk detail"
elif args.slider_code or args.slider_solution:
    startup = "--boot-param=195"
    ready = "movie e09mid.smk displayed"
elif args.text_prompt:
    style = 2 if args.text_prompt == "phone" else 1
    startup = "--boot-param=166" if style == 2 else "--boot-param=167"
    prompt = f"opened original AGES text input in style {style}"
    ready = "entered fixed view N6" if style == 2 else prompt
trace_input = (args.text_prompt == "phone" or args.scene_labels or args.crypt_object
               or args.music_slider or args.winslow_crate or args.winslow_crate_save or args.slider_solution
               or args.santini_solitaire
               or startup == "--boot-param=67")
debug_level = 2 if trace_input else 1
with (work / "engine-stdout.txt").open("wb") as console:
    p = subprocess.Popen(
        [args.exe, f"--path={args.data}", f"--config={ini}", f"--savepath={work}",
         f"--logfile={log}", f"--debuglevel={debug_level}",
         "--no-console", startup, "blackdahlia"],
        env=env, stdout=console, stderr=subprocess.STDOUT,
    )


def wait_for(predicate, timeout=24):
    for _ in range(int(timeout * 10)):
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
    ready_timeout = 260 if args.text_prompt else 65 if args.dream_passage else 24
    wait_for(lambda: ready in content(), timeout=ready_timeout)

    def focus_game():
        if u.GetForegroundWindow() != hwnd:
            u.keybd_event(0x12, 0, 0, 0)
            u.keybd_event(0x12, 0, 2, 0)
        u.SetForegroundWindow(hwnd)
        wait_for(lambda: u.GetForegroundWindow() == hwnd)

    focus_game()
    if args.dream_passage or args.santini_report:
        time.sleep(0.35)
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

    def move(x, y, settle=0.15):
        px, py = position(x, y)
        if u.GetForegroundWindow() != hwnd:
            raise RuntimeError("ScummVM lost focus during the mouse test")
        if not u.SetCursorPos(origin.x + px, origin.y + py):
            raise RuntimeError("Windows could not move the cursor")
        time.sleep(settle)

    def click(x, y, tolerance=2, settle=0.15):
        move(x, y, settle)
        px, py = position(x, y)
        actual = w.POINT()
        u.GetCursorPos(c.byref(actual))
        if u.GetForegroundWindow() != hwnd:
            raise RuntimeError("The game lost focus before the click")
        if abs(actual.x - origin.x - px) > tolerance or abs(actual.y - origin.y - py) > tolerance:
            raise RuntimeError(f"The pointer moved before the click at {(x, y)}")
        u.mouse_event(0x0002, 0, 0, 0, 0)
        time.sleep(0.05)
        u.mouse_event(0x0004, 0, 0, 0, 0)

    def toolbar(x, y, keyboard=False):
        openings = content().count("opened the original TB0.BBM")
        move(320, 240)
        if keyboard:
            key(0x1B)
        else:
            u.mouse_event(0x0008, 0, 0, 0, 0)
            u.mouse_event(0x0010, 0, 0, 0, 0)
        wait_for(lambda: content().count("opened the original TB0.BBM") > openings)
        click(x, y)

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

    def key(code):
        if u.GetForegroundWindow() != hwnd:
            raise RuntimeError("ScummVM lost focus during the keyboard test")
        scan = u.MapVirtualKeyW(code, 0)
        extended = int(0x23 <= code <= 0x28)
        u.keybd_event(code, scan, extended, 0)
        time.sleep(0.1)
        u.keybd_event(code, scan, extended | 2, 0)
        time.sleep(0.35)

    def save_caption_present(path, caption):
        if not path.exists():
            return False
        data = path.read_bytes()
        if data.startswith(b"\x1f\x8b"):
            try:
                data = gzip.decompress(data)
            except EOFError:
                return False
        offset = int.from_bytes(data[-4:], "little")
        if data[offset:offset + 6] != b"SVMCR\x00" or offset + 18 > len(data):
            return False
        length = data[offset + 17]
        return data[offset + 18:offset + 18 + length].lower() == caption

    if args.scene_labels:
        move(320, 95)
        if args.scene_labels == "lockers":
            area = (*position(318, 320), *position(383, 342))
            baseline = capture().crop(area)
            move(320, 300)
            caption = "scene L14.AEX/N2 mouse label: 033-038"
            wait_for(lambda: caption.lower() in content().lower())
            def rendered_caption(rect):
                pixels = capture().crop(rect)
                border = pixels.crop((round(12 * scale), 0, round(39 * scale), round(5 * scale)))
                interior = pixels.crop((round(5 * scale), round(5 * scale), round(39 * scale), round(16 * scale)))
                return (sum(max(rgb) < 30 for rgb in border.getdata()) >= round(22 * scale)
                        and any(min(rgb) >= 240 for rgb in interior.getdata())
                        and any(max(rgb) < 30 for rgb in interior.getdata()))

            wait_for(lambda: rendered_caption(area), timeout=3)
            move(320, 95)
            assert not ImageChops.difference(baseline, capture().crop(area)).getbbox(), "The corridor label did not clear"
            click(320, 300)
            wait_for(lambda: "loaded detail l14z3338.pcx" in content())
            move(75, 156)
            wait_for(lambda: "document lockers33_38 mouse label: 037" in content())
            move(75, 358)
            wait_for(lambda: "document lockers33_38 mouse label: 038" in content())
            key(0x1B)
            move(320, 300)
            wait_for(lambda: content().lower().count(caption.lower()) >= 3)
            drag_area = (*position(329, 320), *position(394, 342))
            u.mouse_event(0x0002, 0, 0, 0, 0)
            try:
                move(331, 300)
                assert not rendered_caption(drag_area), "The label stayed visible during rotation"
            finally:
                u.mouse_event(0x0004, 0, 0, 0, 0)
            wait_for(lambda: rendered_caption(drag_area), timeout=3)
        else:
            caption = "Lascia" if args.scene_labels == "cassandra" else "Entrato qui"
            previous = content().count(f"mouse label: {caption}")
            if args.scene_labels == "temple":
                # The next door has not been visited in this fixture.
                move(610, 240)
                assert content().count(f"mouse label: {caption}") == previous, "An unvisited door showed the visited label"
            move(320, 240)
            wait_for(lambda: content().count(f"mouse label: {caption}") > previous)
        key(0x1B)
        assert p.wait(timeout=8) == 0
        print("Original scene hotspot labels verified", args.scene_labels, flush=True)
    elif args.subtitles:
        area = (*position(120, 395), *position(520, 437))
        def subtitles_mask():
            return capture().crop(area).convert("L").point(lambda x: 255 if x > 150 else 0)

        time.sleep(0.35)
        first = subtitles_mask()
        assert first.getbbox(), "No visible subtitle"
        wait_for(lambda: ImageChops.difference(first, subtitles_mask()).getbbox())
        assert p.wait(timeout=55) == 0
        assert "movie hs109ia.ssk displayed 616 frames, 1 audio tracks, completed" in content()
        print("Original movie subtitles were visible and scrolled during the complete clip.")
    elif args.telegram_save:
        def open_telegram():
            openings = content().count("opened the original INVENTOR.PCX")
            key(0x49)
            wait_for(lambda: content().count("opened the original INVENTOR.PCX") > openings)
            click(530, 27)
            click(570, 414)
            move(560, 470)
            time.sleep(0.3)
            image = capture()
            assert image.getpixel(position(550, 150)) == (0, 0, 0), "P68 margin missing"
            assert image.crop((*position(25, 30), *position(450, 390))).getbbox(), "P68 fragments missing"
            return image

        before = open_telegram()
        verify((165, 55), (230, 110))
        move(190, 70)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        try:
            move(234, 109)
        finally:
            u.mouse_event(0x0004, 0, 0, 0, 0)
        move(560, 470)
        after = capture()
        fragment = (*position(150, 40), *position(290, 160))
        assert ImageChops.difference(before, after).crop(fragment).getbbox(), "P68 fragment stayed in place"
        key(0x1B)
        reopened = open_telegram()
        board = (*position(0, 0), *position(500, 450))
        assert not ImageChops.difference(after, reopened).crop(board).getbbox(), "P68 layout changed on reopen"
        print("P68 inventory selection, pointer movement, drag and reopen verified.")
    elif args.dialogue:
        layout = re.search(r"style 1 at \((\d+),(\d+)\), (\d+)x(\d+)", content())
        assert layout, "Dialogue layout missing from the test log"
        x, y, width, height = map(int, layout.groups())
        before_arrow = (x + 5, y + height + 10)
        next_arrow = (x + width - 5, y + height + 10)
        text_bounds = (*position(x, y), *position(x + width, y + height))
        move(320, 365)
        rest = capture()
        rest.save(work / "dialogue-rest.png")
        first = rest.crop(text_bounds)
        artwork = (pathlib.Path(args.data) / "BDAHLIA/INTERFAC/DBMENU0.BBM").read_bytes()
        palette = artwork.index(b"CMAP") + 8
        red = tuple(artwork[palette + 254 * 3:palette + 255 * 3])
        highlight = tuple(artwork[palette + 248 * 3:palette + 249 * 3])
        # SDL Surface can quantize the palette to RGB565.
        tolerance = 7 if args.backend == "surfacesdl" else 0

        def matches_color(pixel, color):
            return all(abs(channel - expected) <= tolerance for channel, expected in zip(pixel, color))

        row_height = (height - 2) // 3
        row_end = position(x, y + 1 + row_height)[1] - text_bounds[1]
        assert any(matches_color(pixel, red) for pixel in first.getdata()), "The original text color was not displayed"
        move(x + 2, y + row_height)
        hover = capture()
        hover.save(work / "dialogue-highlight.png")
        hovered = hover.crop(text_bounds)
        first_row = (0, 0, first.width, row_end)
        original_glyph = [after for before, after in zip(first.crop(first_row).getdata(), hovered.crop(first_row).getdata())
                          if matches_color(before, red)]
        assert original_glyph and all(max(pixel) < 32 for pixel in original_glyph), "Highlighted glyph ink is not black"
        assert any(matches_color(pixel, highlight) for pixel in hovered.crop(first_row).getdata()), "The original highlight color was not displayed"
        move(320, 365)
        assert not ImageChops.difference(first, capture().crop(text_bounds)).getbbox(), "Highlight stayed visible after leaving the choice"
        click(*next_arrow)
        move(320, 365)
        wait_for(lambda: ImageChops.difference(first, capture().crop(text_bounds)).getbbox(), timeout=3)
        click(*before_arrow)
        move(320, 365)
        assert not ImageChops.difference(first, capture().crop(text_bounds)).getbbox(), "Left arrow did not restore the topics"
        click(*next_arrow)
        click(x + width // 2, y + 1 + 2 * row_height + row_height // 2)
        assert p.wait(timeout=8) == 0
        assert "verified the original scroll arrows and fourth dialogue choice" in content()
        print("Original dialogue colors, hover, scroll arrows and fourth choice verified.")
    elif args.window_shutter:
        scene = (*position(100, 30), *position(500, 460))
        verify((304, 131), (475, 220))
        move(625, 470)
        closed = capture().crop(scene)
        move(304, 131)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(350, 131)
        assert ImageChops.difference(closed, capture().crop(scene)).getbbox(), "The shutter did not follow the drag"
        u.mouse_event(0x0004, 0, 0, 0, 0)
        move(625, 470)
        wait_for(lambda: not ImageChops.difference(closed, capture().crop(scene)).getbbox())
        move(304, 131)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(480, 131)
        u.mouse_event(0x0004, 0, 0, 0, 0)
        assert p.wait(timeout=8) == 0
        assert "verified the original P29 window clue" in content()
        print("Original P29 shutter followed the drag, closed after a partial release, and revealed the clue.")
    elif args.pipe_valves:
        def rotate(center, steps):
            cx, cy = center
            move(cx, cy + 26)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            for i in range(1, abs(steps) + 1):
                angle = math.radians(-i * 20 if steps > 0 else i * 20)
                move(round(cx - 26 * math.sin(angle)), round(cy + 26 * math.cos(angle)))
            u.mouse_event(0x0004, 0, 0, 0, 0)

        centers = [(71, 373), (262, 323), (390, 420), (565, 363)]
        first_gauge = (*position(499, 53), *position(567, 125))
        verify((190, 130), (425, 240))
        before = capture().crop(first_gauge)
        rotate(centers[0], -2)
        assert not ImageChops.difference(before, capture().crop(first_gauge)).getbbox(), "The valve passed its stop"
        rotate(centers[0], 5)
        assert ImageChops.difference(before, capture().crop(first_gauge)).getbbox(), "The gauge did not follow the drag"
        rotate(centers[3], 26)
        rotate(centers[2], 22)
        rotate(centers[1], 25)
        rotate(centers[1], -15)
        rotate(centers[0], -5)
        assert p.wait(timeout=8) == 0
        assert "solved original P32 pipe valves" in content()
        print("Original P32 tested with the mouse, including the stop, gauge changes and full solution.")
    elif args.text_prompt:
        if style == 2:
            assert "entered fixed view N6 at (20,90), 600x300 from (216,244)" in content()
            move(10, 210)

            def booth_has_borders():
                booth = capture()
                top_band = booth.crop((*position(21, 20), *position(619, 89)))
                bottom_band = booth.crop((*position(21, 391), *position(619, 460)))
                return top_band.getcolors(1) and bottom_band.getcolors(1)

            wait_for(booth_has_borders)
            verify((308, 192), (348, 205))
            click(315, 60)
            assert "loaded detail c06s7.pcx" not in content()
            cursor_area = (*position(285, 35), *position(345, 89))
            outside_cursor = capture().crop(cursor_area)
            assert outside_cursor.getcolors(1) is None, "The cursor was missing from the border"
            click(315, 190)
            wait_for(lambda: "opened telephone keypad c06s7.pcx" in content())
            move(315, 60)
            key(0x1B)
            wait_for(lambda: not ImageChops.difference(outside_cursor, capture().crop(cursor_area)).getbbox(), timeout=12)
            print("The booth restored its cursor at the current position after closing the keypad.", flush=True)
            click(315, 190)
            wait_for(lambda: content().count("opened telephone keypad c06s7.pcx") == 2)
            verify((357, 140), (237, 273))
            keys = {"2": (357, 140), "6": (237, 273), "7": (269, 318),
                    "5": (232, 219), "9": (372, 333)}
            click(357, 92)
            wait_for(lambda: "telephone click at (357,92), digit -1" in content())

            def dial_with_mouse():
                count = content().count("telephone dialed")
                for digit in "267259":
                    move(*keys[digit])
                    u.mouse_event(0x0002, 0, 0, 0, 0)
                    time.sleep(0.08)
                    u.mouse_event(0x0004, 0, 0, 0, 0)
                    count += 1
                    wait_for(lambda: content().count("telephone dialed") == count)
                    assert re.findall(r"telephone dialed (\d)", content())[-1] == digit
                    time.sleep(0.12)

            dial_with_mouse()
            wait_for(lambda: content().count(prompt) == 1, timeout=90)
            key(0x1B)
            wait_for(lambda: re.search(r"movie jp106g.ssk .* completed", content()), timeout=90)
            dial_with_mouse()
            wait_for(lambda: content().count(prompt) == 2, timeout=90)
        layout = re.findall(r"text input in style \d at \((\d+),(\d+)\), (\d+)x(\d+)", content())
        x, y, width, height = (int(value) for value in layout[-1])
        assert y == (450 if style == 2 else 395) and height == 30
        assert abs(2 * x + width - 640) <= 1
        move(600, 300)
        # Ignore the first few pixels where the empty input caret blinks.
        typed_area = (*position(x + 12, y + 14), *position(x + width, y + height))
        title_area = (*position(x, y), *position(x + width, y + 13))
        before = capture()
        key(0x58)
        key(0x08)
        phrase = "LOUIE FISCHTERWALD" if style == 2 else "MATT COLLINS"
        for character in phrase:
            key(ord(character))
        after = capture()
        assert ImageChops.difference(before.crop(typed_area), after.crop(typed_area)).getbbox(), "Typed response was not drawn"
        assert not ImageChops.difference(before.crop(title_area), after.crop(title_area)).getbbox(), "Prompt title changed"
        key(0x0D)
        if style == 2:
            wait_for(lambda: "movie jp106h.ssk" in content(), timeout=90)
            key(0x1B)
        assert p.wait(timeout=180) == 0
        print(f"Original style {style} displayed typed input and accepted the edited answer.")
    elif args.antechamber_bars:
        bar = (*position(314, 81), *position(358, 117))
        verify((190, 130), (430, 250))
        move(560, 430)
        initial = capture().crop(bar)
        click(351, 255)
        move(560, 430)
        wait_for(lambda: ImageChops.difference(initial, capture().crop(bar)).getbbox())
        for point in ((257, 290), (319, 365), (321, 177)):
            time.sleep(1.2)
            click(*point)
        assert p.wait(timeout=8) == 0
        assert "solved original P34 antechamber bars" in content()
        print("Original P34 tested with the mouse, including the moving bars and full solution.")
    elif args.slider_code or args.slider_solution:
        click(65, 168)
        wait_for(lambda: "opened the original P46 slider lock" in content())
        if args.slider_code:
            for letter in "BLOCKHEAD":
                key(ord(letter))
            wait_for(lambda: "accepted puzzle code blockhead" in content())
        else:
            def slider_cell(cell):
                row, column = divmod(cell, 10)
                return 56 + 53 * column + 26, 68 + 53 * row + 26

            def slide(source, destination, blocked=False, inspect=False):
                log = content()
                log_start = len(log)
                completed = log.count("P46 slide completed")
                source_x, source_y = slider_cell(source)
                target_x, target_y = slider_cell(destination)
                move(source_x, source_y, settle=0.06)
                u.mouse_event(0x0002, 0, 0, 0, 0)
                try:
                    time.sleep(0.04)
                    frame = None
                    if inspect:
                        move(source_x + 8, source_y, settle=0.12)
                        frame = capture()
                        wait_for(lambda: content().count("P46 slide completed") == completed + 1, timeout=3)
                        mouse_position = w.POINT()
                        u.GetCursorPos(c.byref(mouse_position))
                        px, py = position(target_x, target_y)
                        assert abs(mouse_position.x - origin.x - px) <= 2 and abs(mouse_position.y - origin.y - py) <= 2, (
                            "P46 did not bring the held pointer along with the block"
                        )
                    else:
                        move(target_x, target_y, settle=0.12)
                finally:
                    u.mouse_event(0x0004, 0, 0, 0, 0)
                if blocked:
                    time.sleep(0.5)
                    assert content().count("P46 slide completed") == completed
                else:
                    try:
                        wait_for(lambda: content().count("P46 slide completed") == completed + 1, timeout=3)
                    except RuntimeError as error:
                        raise RuntimeError(f"P46 did not complete slide {source} to {destination}") from error
                    source_row, source_column = divmod(source, 10)
                    target_row, target_column = divmod(destination, 10)
                    expected = f"P46 slide from ({source_column},{source_row}) to ({target_column},{target_row})"
                    assert expected in content()[log_start:], expected
                return frame

            move(320, 45)
            initial = capture()
            slide(4, 5, blocked=True)  # Occupied by a horizontal block.
            move(320, 45)
            area = (*position(56, 68), *position(586, 386))
            assert not ImageChops.difference(initial.crop(area), capture().crop(area)).getbbox(), "P46 allowed a collision"

            # Row-major cell indices from the original P46_INI.INI.
            route = (
                (47, 48), (31, 41), (48, 47), (32, 31), (47, 48), (23, 33), (21, 22), (12, 11),
                (11, 21), (13, 12), (4, 14), (5, 4), (12, 11), (14, 13), (15, 14), (7, 6),
                (8, 7), (7, 8), (8, 7),  # Cover and uncover the top-right corner again.
                (27, 17), (37, 27), (48, 47), (47, 37), (37, 38), (36, 37), (38, 48),
                (26, 36), (48, 38), (27, 26), (38, 28), (37, 38), (56, 46), (58, 57), (57, 56),
                (36, 37), (56, 57), (34, 35), (33, 34), (31, 32), (21, 31), (57, 56), (22, 21),
                (38, 48), (13, 23), (37, 38), (23, 13), (24, 23), (26, 25), (35, 36), (34, 35),
                (32, 33), (42, 32), (50, 51), (25, 26), (35, 25), (36, 35), (38, 37), (28, 38),
                (26, 27), (6, 16), (4, 5), (2, 3), (0, 1),
            )
            animation = (*position(427, 282), *position(533, 300))
            sound_start = slider_audio.stat().st_size
            first = slide(*route[0], inspect=True).crop(animation)
            wait_for(lambda: ImageChops.difference(first, capture().crop(animation)).getbbox())
            assert ImageChops.difference(initial.crop(animation), first).getbbox(), "P46 did not draw the moving block"
            sound_end = slider_audio.stat().st_size
            for source, destination in route[1:]:
                slide(source, destination)
            for effect in ("P46_MOVE.WAV", "P46_HIT.WAV"):
                assert content().count(f"played P46 effect {effect}") == len(route), effect
            for effect in ("P46LOCK.WAV", "P46UNLOK.WAV"):
                assert f"played P46 effect {effect}" in content(), effect
            wait_for(lambda: "movie jp409a.ssk displayed" in content(), timeout=80)
            assert re.search(r"movie jp409a\.ssk displayed 110 frames, .* completed", content().lower()), (
                "The final drag release skipped the P46 movie"
            )
            assert "accepted puzzle code blockhead" not in content()
        wait_for(lambda: "movie e09mid1.smk displayed" in content(), timeout=80)
        focus_game()
        key(0x1B)
        if p.poll() is None:
            key(0x1B)
        assert p.wait(timeout=12) == 0
        if args.slider_solution:
            with slider_audio.open("rb") as recorded:
                recorded.seek(sound_start)
                assert any(recorded.read(sound_end - sound_start)), "P46 emitted no sound during the first slide"
        method = "accepted the original code" if args.slider_code else "was solved with the mouse"
        print(f"P46 {method} and opened the next scripted detail.")
    elif args.santini_solitaire:
        desk_board = (470, 230)
        peg, hole, pile = (111, 248), (279, 352), (205, 430)

        def board_picture():
            return capture().crop((*position(85, 95), *position(407, 462)))

        move(570, 200)
        desk = board_picture()
        click(*desk_board)
        wait_for(lambda: "opened original P78" in content())
        move(570, 200)
        initial = board_picture()
        move(*peg)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(*hole)
        assert ImageChops.difference(initial, board_picture()).getbbox(), "P78 peg did not leave its hole"
        hole_sound_start = solitaire_audio.stat().st_size
        u.mouse_event(0x0004, 0, 0, 0, 0)
        wait_for(lambda: "P78 placed peg at 5, pile 1" in content())
        time.sleep(0.65)
        hole_sound_end = solitaire_audio.stat().st_size
        click(214, 348)  # Pick up the peg now drawn in hole 5.
        pile_sound_start = solitaire_audio.stat().st_size
        click(*pile)
        move(570, 200)
        wait_for(lambda: "P78 placed peg at 10, pile 2" in content())
        time.sleep(0.65)
        pile_sound_end = solitaire_audio.stat().st_size
        assert ImageChops.difference(initial, board_picture()).getbbox()
        click(38, 255)
        wait_for(lambda: "restored the C33A detail after P78" in content())
        move(570, 200)
        assert ImageChops.difference(desk, board_picture()).getbbox() is None
        click(*desk_board)
        wait_for(lambda: content().count("opened original P78") == 2)
        move(570, 200)
        assert ImageChops.difference(initial, board_picture()).getbbox() is None
        key(0x1B)
        wait_for(lambda: content().count("restored the C33A detail after P78") == 2)
        key(0x1B)
        assert p.wait(timeout=8) == 0
        with solitaire_audio.open("rb") as recorded:
            for start, end in ((hole_sound_start, hole_sound_end), (pile_sound_start, pile_sound_end)):
                recorded.seek(start)
                assert end > start and any(recorded.read(end - start)), "P78 placement emitted no sound"
        print("P78 mouse transfers, both placement sounds, return and initial layout on reopening passed.")
    elif args.santini_report:
        def loaded(page):
            return content().lower().count(f"loaded detail {page}.pcx")

        click(130, 182)
        wait_for(lambda: loaded("c31z1a"))
        verify((430, 240), (290, 240))
        click(290, 240)
        wait_for(lambda: re.search(r"movie pm331ic\.ssk displayed .* completed", content().lower()), timeout=55)
        focus_game()
        assert not loaded("c31z1b")
        for page in ("c31z1b", "c31z1c"):
            click(430, 240)
            wait_for(lambda: loaded(page))
        verify((430, 140), (430, 240))
        click(430, 140)
        assert loaded("c31z1a") == 1, "The page turned instead of recording the clue"
        click(430, 140)
        wait_for(lambda: loaded("c31z1a") == 2)
        click(32, 50)
        wait_for(lambda: loaded("c31z0b") + loaded("c31z0a") >= 2)
        click(130, 196)
        wait_for(lambda: loaded("c31z2"))
        click(245, 180)
        wait_for(lambda: re.search(r"movie pm331ie\.ssk displayed .* completed", content().lower()), timeout=55)
        focus_game()
        click(32, 50)
        wait_for(lambda: loaded("c31z0b") + loaded("c31z0a") >= 3)
        click(32, 50)
        assert p.wait(timeout=12) == 0
        assert "verified the Santini casefile conversation, recorded clue and both destinations" in content()
        print("Santini's original file tabs, overlapping hotspots, three pages, clue and both destinations verified.")
    elif args.tower_panels:
        # Hit points and visible sprite samples from the six P35_B*.BBM masks.
        points = ((252, 66), (334, 67), (417, 70), (260, 196), (335, 309), (403, 191))
        samples = ((207, 35), (386, 34), (415, 44), (272, 152), (294, 261), (391, 155))
        regions = [(*position(x - 5, y - 5), *position(x + 6, y + 6)) for x, y in samples]

        def panel_images():
            frame = capture()
            return [frame.crop(region) for region in regions]

        move(320, 450)
        idle = panel_images()
        sequence = (4, 1, 3, 2, 0, 5, 3, 5)
        # Cancel the first panel of the solution last, so a later input cannot hide accidental progress.
        for index in (0, 1, 2, 3, 5, 4):
            point = points[index]
            move(*point)
            assert panel_images() == idle, f"Hover moved panel {index}"
            u.mouse_event(0x0002, 0, 0, 0, 0)
            try:
                time.sleep(0.15)
                pressed = panel_images()
                changed = [i for i in range(len(points)) if pressed[i] != idle[i]]
                assert changed == [index], f"Pressing panel {index} moved panels {changed}"
                move(320, 450)
                assert panel_images() == idle, f"Panel {index} stayed down after dragging away"
            finally:
                u.mouse_event(0x0004, 0, 0, 0, 0)

        for index in sequence[1:]:
            click(*points[index])
        move(320, 450)
        assert p.poll() is None, "A cancelled press advanced the solution"
        assert panel_images() == idle, "A released panel stayed down"
        for index in sequence:
            click(*points[index])
        assert p.wait(timeout=12) == 0
        assert "solved the original P35 tower panels" in content()
        print("P35 hover, individual presses, drag cancellation and the complete mouse solution verified.")
    elif args.winslow_crate or args.winslow_crate_save:
        # Park the short pin in the front hole, then inspect the crate.
        sequence = ((475, 81), (498, 266), (516, 114), (228, 128), (536, 359),
                    (569, 103), (555, 218), (548, 267), (577, 106), (540, 237),
                    (525, 364), (105, 242), (481, 128), (117, 246), (149, 227),
                    (498, 266), (526, 347), (102, 242), (537, 251), (526, 348),
                    (498, 266), (498, 266), (526, 347), (527, 89), (498, 266))
        inspected = (*position(145, 75), *position(450, 365))
        pin_seats = (
            (*position(430, 60), *position(516, 95)),
            (*position(510, 331), *position(566, 380)),
        )

        def pin_seat_images():
            frame = capture()
            return tuple(frame.crop(box) for box in pin_seats)

        def crate_difference(before, after):
            # The desktop compositor can round a captured channel by one
            # even where the indexed game framebuffer did not change.
            return ImageChops.difference(before, after).point(lambda value: 255 if value > 2 else 0).getbbox()

        def same_pin_seats(reference):
            return all(not crate_difference(before, after) for before, after in zip(reference, pin_seat_images()))

        def inspection_changed(before, after):
            delta = ImageChops.difference(before, after).convert("L")
            return sum(delta.histogram()[12:]) > delta.width * delta.height * 0.05

        move(320, 455)
        idle = pin_seat_images()
        move(*sequence[0])
        presses = content().count("P59 press at")
        u.mouse_event(0x0002, 0, 0, 0, 0)
        try:
            wait_for(lambda: content().count("P59 press at") > presses, timeout=2)
            move(320, 455)
            held = pin_seat_images()
            assert not same_pin_seats(idle), "The short pin did not move on press"
            move(*sequence[2])
        finally:
            u.mouse_event(0x0004, 0, 0, 0, 0)
        move(320, 455)
        assert same_pin_seats(held), "Releasing over another pin moved a piece"
        # Compare two points away from the sockets. The carried image must
        # move without painting a second copy into the crate.
        # The vertical sprite extends above the pointer and the horizontal
        # sprite extends left of it, outside the standard cursor footprint.
        upper = (*position(250, 154), *position(268, 178))
        left_of_pointer = (*position(289, 278), *position(309, 293))
        move(255, 190)
        upper_with_pin = capture().crop(upper)
        move(325, 280)
        assert crate_difference(capture().crop(upper), upper_with_pin), "The original vertical pin sprite is missing"
        sideways_with_pin = capture().crop(left_of_pointer)
        move(255, 190)
        assert not crate_difference(capture().crop(upper), upper_with_pin), "The held pin did not return to its original image"
        assert crate_difference(capture().crop(left_of_pointer), sideways_with_pin), "The original horizontal pin sprite is missing"
        click(*sequence[4])
        move(320, 455, settle=0.4)
        assert same_pin_seats(held), "A second click replaced the held pin"
        front = (*position(450, 205), *position(620, 325))
        pin_origin = position(490, 259)
        pin_end = position(504, 271)
        before_pin = capture().crop(front)
        click(498, 266)
        move(320, 455, settle=0.4)
        inserted_pin = capture().crop(front)
        changed = crate_difference(before_pin, inserted_pin)
        assert changed, "The short pin did not appear in the front hole"
        changed_left, changed_top, changed_right, changed_bottom = changed
        assert (
            pin_origin[0] - 1 <= front[0] + changed_left <= front[0] + changed_right <= pin_end[0] + 1
            and pin_origin[1] - 1 <= front[1] + changed_top <= front[1] + changed_bottom <= pin_end[1] + 1
        ), "The short pin drew outside its original 14-by-12 sprite"
        verify(sequence[1], sequence[4])
        for index, point in enumerate(sequence[2:], 2):
            if index == len(sequence) - 2:
                # Drag the mounted handle directly onto the front socket.
                move(*point)
                u.mouse_event(0x0002, 0, 0, 0, 0)
                try:
                    move(*sequence[-1])
                    assert "movie jp5t3e.ssk" not in content().lower(), "Moving the handle solved the crate before release"
                finally:
                    u.mouse_event(0x0004, 0, 0, 0, 0)
                break
            if index == 3:
                move(580, 394)
                exterior = capture().crop(inspected)
            click(*point)
            if index == 3:
                move(580, 394)
                inside = capture().crop(inspected)
                assert inspection_changed(exterior, inside), "The lid did not open"
                verify((260, 145), (380, 260))
                move(320, 220)
                u.mouse_event(0x0002, 0, 0, 0, 0)
                try:
                    move(580, 394)
                    assert not inspection_changed(capture().crop(inspected), inside), "Pressing changed the inspection view"
                    move(320, 220)
                finally:
                    u.mouse_event(0x0004, 0, 0, 0, 0)
                move(580, 394)
                assert inspection_changed(inside, capture().crop(inspected)), "The bottles did not appear"
                click(580, 250)
                move(580, 394)
                assert not inspection_changed(exterior, capture().crop(inspected)), "The crate exterior was not restored"
            if index == 13:
                move(320, 455)
                blocked_front = capture().crop(front)
                presses = content().count("P59 press at (537,251) selected -1")
                click(537, 251)
                wait_for(lambda: content().count("P59 press at (537,251) selected -1") > presses, timeout=2)
                move(320, 455)
                assert not inspection_changed(capture().crop(front), blocked_front), "The plate covered the short pin"
        assert p.wait(timeout=55) == 0
        assert re.search(r"movie jp5t3e\.ssk displayed 427 frames, [^\n]* completed", content(), re.IGNORECASE)
        assert "verified AGES command 59, JP5T3E and the solved crate hotspot" in content()
        print("P59 carried sprites, both inspections, incompatible clicks and the handle drag verified.")
    elif args.graveyard_grate_save:
        move(320, 220)
        for _ in range(12):
            key(0x25)
        for _ in range(4):
            key(0x26)
        click(320, 110)
        wait_for(lambda: re.search(r"(?:iavf|movie) [^\r\n]*cin339b2\.[^\r\n]* completed", content(), re.IGNORECASE),
                 timeout=120)
        print("C39B upper grate opened by clicking the panorama from a normal save.")
    elif args.treasure_keys:
        rack = [(x, 148) for x in (154, 190, 230, 270, 307, 348, 396, 440)]
        holes = ((208, 226), (273, 229), (338, 233), (209, 285),
                 (273, 290), (336, 294), (239, 346), (309, 349))
        turns = [(x + 24, y + 27) for x, y in holes]
        heads = [(x + 7, y + 17) for x, y in holes]

        def lock_click(point):
            click(*point, tolerance=round(4 * scale), settle=0.03)

        def lock_image(hole=0):
            x, y = holes[hole]
            move(65, 75)
            return capture().crop((*position(x - 14, y - 12), *position(x + 44, y + 42)))

        def matches(image):
            return ImageChops.difference(lock_image(), image).getbbox() is None

        empty = lock_image()
        lock_click(rack[0])
        lock_click(turns[0])
        wrong_key = lock_image()
        assert ImageChops.difference(empty, wrong_key).getbbox(), "P40 rejected an incompatible key at insertion"
        lock_click(turns[0])
        assert matches(wrong_key), "An incompatible P40 key turned"

        x, y = heads[0]
        move(x, y)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(x + 2, y)
        u.mouse_event(0x0004, 0, 0, 0, 0)
        assert matches(empty), "A click on the visible key head did not extract it"
        lock_click((x, y))
        assert matches(wrong_key), "The extracted key could not return to the same lock"
        lock_click(heads[0])
        lock_click(rack[0])
        assert matches(empty), "The removed key still appears in the lock"

        lock_click(rack[5])
        lock_click(turns[0])
        unturned = lock_image()
        lock_click(turns[0])
        rotated = lock_image()
        assert ImageChops.difference(unturned, rotated).getbbox(), "P40 did not rotate a compatible key"
        move(*heads[0])
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(*rack[5])
        u.mouse_event(0x0004, 0, 0, 0, 0)
        assert matches(rotated), "A turned P40 key could be extracted"
        lock_click(turns[0])
        assert matches(unturned), "P40 did not straighten the key"
        move(*heads[0])
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(*rack[5])
        u.mouse_event(0x0004, 0, 0, 0, 0)
        assert matches(empty), "Straightened key did not drag back to the rack"

        rules = (pathlib.Path(args.data) / "P4A" / "PUZZLE" / "P40" / "P40.INI").read_text()
        answer = re.findall(r"^keyhole (\d)\s*=\s*(\d)", rules, re.MULTILINE)
        assert len(answer) == 8
        for hole_number, key_number in answer:
            hole, key_index = int(hole_number), int(key_number)
            unoccupied = lock_image(hole)
            lock_click(rack[key_index])
            lock_click(turns[hole])
            lock_click(heads[hole])
            assert ImageChops.difference(unoccupied, lock_image(hole)).getbbox() is None, f"P40 lock {hole} retained its key"
            lock_click(turns[hole])
            lock_click(turns[hole])
        assert p.wait(timeout=10) == 0
        assert "verified all eight P40 keyholes and their final combination" in content()
        print("P40 incompatible key, extraction, reinsertion, rotation, drag and mouse solution verified.")
    elif args.candle_pins:
        package = (pathlib.Path(args.data) / "P3B" / "PUZZLE" / "P36" / "PUZZLE.PL").read_bytes()
        count, directory = struct.unpack_from("<HI", package)
        entries = [struct.unpack_from("<I8s4s", package, directory + i * 20) for i in range(count)]
        background = next(package[start:end] for (start, name, ext), (end, _, _) in
                          zip(entries, entries[1:] + [(directory, b"", b"")])
                          if name.rstrip(b"\0").upper() == b"P36_BG" and ext.rstrip(b"\0").upper() == b"PCX")
        # Compare the pin end of the handle, where the transposed overlays were visible.
        original = Image.open(io.BytesIO(background)).convert("RGB").crop((290, 280, 500, 449))
        area = (*position(310, 295), *position(520, 464))

        def pin_face():
            return capture().crop(area).resize(original.size, Image.Resampling.NEAREST)

        move(105, 74)
        before = pin_face()
        error = ImageChops.difference(original, before).convert("L").histogram()
        assert sum(error[12:]) < original.width * original.height // 50, "P36 rest image differs from the original PCX"
        click(95, 229)  # The old transposed position must not activate a control.
        time.sleep(0.7)  # A rotation would log its result after six 100 ms frames.
        assert "P36 rotated region" not in content()
        for region, point in ((1, (234, 90)), (9, (326, 302))):
            click(*point)
            wait_for(lambda: f"P36 rotated region {region}" in content())
            move(105, 74)
            after = pin_face()
            assert ImageChops.difference(before, after).getbbox(), "P36 pin heights did not change"
            before = after
        click(268, 138)
        assert p.wait(timeout=10) == 0
        assert "verified the P36 candle pins and result 233" in content()
        print("Original P36 background, both rotation directions, pin updates and mouse solution verified.")
    elif args.compass_save:
        region = (*position(551, 391), *position(640, 480))

        def compass_image():
            return capture().crop(region).convert("L").resize((89, 89), Image.Resampling.NEAREST)

        move(320, 350)
        before = compass_image()
        before.save(work / "compass-restored.png")
        low, high = before.getextrema()
        assert high - low > 45, "The compass is missing or unreadable"
        threshold = (low + high) // 2
        # Ignore the outermost capture pixels where a fractional window scale can include the frame.
        bright = before.crop((2, 2, 87, 87)).point(lambda value: 255 if value > threshold else 0)
        x0, y0, x1, y1 = bright.getbbox()
        assert 10 <= x0 < 23 and 64 <= x1 <= 76 and 2 <= y0 <= 24 and 63 <= y1 <= 74, (x0, y0, x1, y1)
        for _ in range(8):
            key(0x27)
        turned = compass_image()
        assert ImageChops.difference(before, turned).getbbox(), "The compass did not turn with the camera"
        turned.save(work / "compass-turned.png")
        for _ in range(8):
            key(0x25)
        restored = compass_image()
        changed = sum(a != b for a, b in zip(before.getdata(), restored.getdata()))
        assert changed < 89 * 89 * 0.02, f"Turning back changed {changed} compass pixels"
        print("Single compass dial, restored heading and rotation verified.")
    elif args.finale_save:
        move(320, 245)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        move(500, 245)
        u.mouse_event(0x0004, 0, 0, 0, 0)
        click(325, 245)
        wait_for(lambda: "l22s2.smk" in content().lower(), timeout=120)
        click(329, 245)
        wait_for(lambda: "P77 input enabled" in content(), timeout=410)
        if u.GetForegroundWindow() != hwnd:
            u.keybd_event(0x12, 0, 0, 0)
            u.keybd_event(0x12, 0, 2, 0)
            u.SetForegroundWindow(hwnd)
        verify((450, 120), (474, 150))
        click(463, 130)
        wait_for(lambda: "L22 dispatched shoot_dahlia to win_the_game" in content(), timeout=480)
        wait_for(lambda: "opened the original MAINMENU.SMK" in content())
        print("Won the original finale from the continuous save with real mouse input and returned to the main menu.")
    elif args.panorama_spin:
        def hold_turn(x):
            move(320, 220)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            try:
                move(x, 220)
            except BaseException:
                u.mouse_event(0x0004, 0, 0, 0, 0)
                raise

        started = "starting panorama spin movie JPSPINEE"
        restored = "restored the panorama and cursor after JPSPINEE"
        hold_turn(355)
        try:
            time.sleep(2)
        finally:
            u.mouse_event(0x0004, 0, 0, 0, 0)
        assert started not in content()
        for count, x in enumerate((595, 45), 1):
            hold_turn(x)
            try:
                wait_for(lambda: content().count(started) == count, timeout=40)
                assert content().count(restored) == count - 1
            finally:
                u.mouse_event(0x0004, 0, 0, 0, 0)
            wait_for(lambda: content().count(restored) == count, timeout=40)
            verify((210, 170), (420, 230))
        assert len(re.findall(r"IAVF .*JPSPINEE\.TSH completed", content(), re.IGNORECASE)) == 2
        key(0x1B)
        assert p.wait(timeout=8) == 0
        print("Original JPSPINEE completed after button release in both directions and the cursor returned.")
    elif args.dream_passage:
        def cross(turn, rise, point, target):
            marker = f"d02a.aex -> p3a/d02s{target}.pcx"
            previous = content().lower().count(marker)
            focus_game()
            for _ in range(abs(turn)):
                key(0x27 if turn > 0 else 0x25)
            for _ in range(rise):
                key(0x26)
            click(*point)
            wait_for(lambda: content().lower().count(marker) > previous)
            time.sleep(0.25)

        cross(0, 0, (320, 240), 2)
        cross(6, 0, (320, 385), 3)
        cross(13, 0, (320, 300), 5)
        cross(25, 0, (320, 285), 4)
        cross(3, 7, (320, 175), 5)
        cross(7, 0, (320, 270), 3)
        cross(6, 0, (320, 140), 2)
        focus_game()
        for _ in range(16):
            key(0x25)
        click(320, 200)
        assert p.wait(timeout=8) == 0
        assert "verified the d02a portal, side passage and return" in content().lower()
        print("Original D02A portal and side passage verified.")
    elif args.fire_escape_window:
        image_area = (*position(110, 125), *position(450, 365))

        def drag_window(start_y, end_y):
            move(450, start_y)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            move(450, end_y)
            u.mouse_event(0x0004, 0, 0, 0, 0)
            time.sleep(0.25)

        move(300, 240)
        with Image.open(pathlib.Path(args.data) / "P6A" / "L11Z1.PCX") as source:
            border = tuple(source.getpalette()[:3])

        def window_has_borders():
            frame = capture()
            if frame.crop(image_area).getcolors(1):
                return None
            for top_y, bottom_y in ((15, 85), (395, 470)):
                pixels = frame.crop((*position(20, top_y), *position(620, bottom_y)))
                # SDL Surface may quantize the palette to RGB565.
                if any(low != high or abs(low - value) > 7
                       for (low, high), value in zip(pixels.getextrema(), border)):
                    return None
            return frame

        first = wait_for(window_has_borders)
        click(320, 45)
        assert "opened fixed view l11_window2" not in content()
        drag_window(140, 450)
        assert ImageChops.difference(first.crop(image_area), capture().crop(image_area)).getbbox(), "The window did not scroll"
        verify((38, 200), (280, 125))
        click(320, 122)
        wait_for(lambda: "opened fixed view l11_window2 at (20,90), 600x300 from row 0" in content())
        click(430, 136)
        wait_for(lambda: "opened fixed view l11_window3 at (20,90), 600x300 from row 0" in content())
        drag_window(380, 90)
        click(320, 332)
        wait_for(lambda: "opened fixed view l11_window4 at (20,90), 600x300 from row 290" in content())
        click(320, 250)
        assert p.wait(timeout=45) == 0
        assert "verified the four original window views and entry to L12" in content()
        print("Original L11 viewport, cursor, scroll limits and all four window views verified.")
    elif args.crypt_object:
        if args.crypt_object == "artifact":
            click(350, 215)
            wait_for(lambda: "loaded detail e08mid1.pcx" in content())
            key(ord("I"))
            wait_for(lambda: "opened the original INVENTOR.PCX inventory" in content())
            click(571, 413)
            wait_for(lambda: "movie e08mid3.ssk displayed" in content())
            click(320, 193)
            wait_for(lambda: "movie jp408b.ssk displayed" in content().lower())
            key(0x1B)
        else:
            def drag_piece(start, finish):
                move(*start)
                u.mouse_event(0x0002, 0, 0, 0, 0)
                try:
                    time.sleep(0.08)
                    move(*finish)
                finally:
                    u.mouse_event(0x0004, 0, 0, 0, 0)
                time.sleep(0.1)

            key(ord("I"))
            wait_for(lambda: "opened the original P47 inventory pieces" in content())
            drag_piece((445, 162), (397, 212))
            click(571, 413)
            pool = "opened the original P47 pool with twelve rock pieces"
            wait_for(lambda: pool in content())
            key(0x1B)
            wait_for(lambda: "P47 detail event 3 enabled=1" in content())
            click(350, 350)
            wait_for(lambda: content().count(pool) == 2)
            # Move two pieces aside before filling the three rows.
            for start, finish in (
                ((294, 262), (150, 57)), ((237, 131), (334, 198)), ((73, 118), (335, 271)),
                ((190, 226), (59, 57)), ((422, 225), (186, 197)), ((154, 342), (260, 196)),
                ((150, 57), (410, 197)), ((369, 388), (187, 270)), ((504, 147), (261, 270)),
                ((247, 395), (186, 343)), ((79, 255), (260, 345)), ((355, 92), (335, 345)),
                ((464, 323), (410, 345)), ((59, 57), (410, 271)),
            ):
                drag_piece(start, finish)
            wait_for(lambda: "solved P47 and revealed the pool runes" in content())
        assert p.wait(timeout=100) == 0
        assert "verified the original crypt object sequence" in content()
        print("Original crypt item use verified:", args.crypt_object)
    elif args.map_photos:
        folder = pathlib.Path(args.data) / "BDAHLIA/INTERFAC/WMAP"
        with Image.open(folder / "WMAP1A.PCX") as background:
            palette = background.getpalette()
        table = (folder / "WMAP1.LTB").read_bytes()
        colors = []
        for index in range(256):
            lit_indices = {index} | {table[level * 256 + index] for level in range(32)}
            colors.append([tuple(palette[i * 3:i * 3 + 3]) for i in lit_indices])

        for asset, (photo_x, photo_y), pointer in (
            ("C01A", (200, 219), (307, 327)),
            ("C05A", (400, 107), (515, 196)),
            ("C06A", (198, 81), (293, 145)),
        ):
            bitmap = (folder / f"{asset}.BBM").read_bytes()
            width, height = struct.unpack_from(">HH", bitmap, 20)
            stride = (width + 1) & ~1
            offset = 12
            while bitmap[offset:offset + 4] != b"BODY":
                length = struct.unpack_from(">I", bitmap, offset + 4)[0]
                offset += 8 + length + (length & 1)
                assert offset + 8 <= len(bitmap), asset
            length = struct.unpack_from(">I", bitmap, offset + 4)[0]
            body = io.BytesIO(bitmap[offset + 8:offset + 8 + length])
            pixels = bytearray()
            while control := body.read(1):
                if control[0] < 128:
                    pixels.extend(body.read(control[0] + 1))
                elif control[0] > 128:
                    pixels.extend(body.read(1) * (257 - control[0]))
            assert len(pixels) == stride * height, asset

            samples = []
            for y in range(3, height - 3, 5):
                for x in range(3, width - 3, 5):
                    px, py = photo_x + x, photo_y + y
                    index = pixels[y * stride + x]
                    if index == 255 or max(abs(px - pointer[0]), abs(py - pointer[1])) < 32:
                        continue
                    point = (int(left + (px + 0.5) * scale), int(top + (py + 0.5) * scale))
                    samples.append((point, colors[index]))
            assert len(samples) > 450, asset
            for attempt in range(4):
                move(*pointer)
                actual = capture()
                mismatched = 0
                for point, expected_colors in samples:
                    rgb = actual.getpixel(point)[:3]
                    if not any(max(abs(a - b) for a, b in zip(rgb, expected)) <= 8 for expected in expected_colors):
                        mismatched += 1
                if mismatched <= len(samples) * 0.03:
                    break
            assert mismatched <= len(samples) * 0.03, (asset, mismatched, len(samples))
            print(f"Map photo {asset}: {len(samples) - mismatched}/{len(samples)} matching pixels")
        key(0x1B)
        assert p.wait(timeout=10) == 0
    elif args.revolver_drawer:
        def verify_drawer_margins(image):
            for left, top, right, bottom in ((21, 0, 619, 89), (21, 391, 619, 480),
                                              (0, 91, 19, 389), (621, 91, 640, 389)):
                assert image.crop((*position(left, top), *position(right, bottom))).getbbox() is None, "the sheet draws over a black margin"

        move(535, 325)
        before = capture()
        verify_drawer_margins(before)
        sheet_area = (*position(145, 120), *position(453, 389))
        click(400, 288)
        move(535, 325)
        assert ImageChops.difference(before.crop(sheet_area), capture().crop(sheet_area)).getbbox(), "the covered revolver did not open the sheet close-up"
        assert "took the revealed P0 revolver" not in content()
        key(0x1B)
        move(535, 325)
        assert ImageChops.difference(before.crop(sheet_area), capture().crop(sheet_area)).getbbox() is None, "closing the close-up changed the sheet position"
        move(280, 240)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        try:
            time.sleep(0.08)
            move(280, 233)
            verify_drawer_margins(capture())
            move(280, 192)
        finally:
            u.mouse_event(0x0004, 0, 0, 0, 0)
        wait_for(lambda: "moved the P0 task list" in content())
        move(535, 325)
        after = capture()
        verify_drawer_margins(after)
        x1, y1 = position(388, 283)
        x2, y2 = position(416, 307)
        assert ImageChops.difference(before.crop((x1, y1, x2, y2)), after.crop((x1, y1, x2, y2))).getbbox(), "the sheet still covers the revolver"
        click(400, 288)
        assert p.wait(timeout=10) == 0
        assert "took the revealed P0 revolver" in content()
        print("Moved the original sheet and took the revealed revolver")
    elif args.office_cabinet:
        click(320, 310)
        wait_for(lambda: "loaded detail c02z8d.pcx" in content())
        click(342, 184)
        key(ord("K"))
        wait_for(lambda: "opened the original INVENTOR.PCX inventory" in content())
        click(571, 413)
        wait_for(lambda: "played the original inventory rejection sound" in content())
        key(0x1B)
        toolbar(320, 190)
        wait_for(lambda: content().count("opened the original INVENTOR.PCX inventory") == 2)
        click(529, 55)
        wait_for(lambda: "opened original inventory page inv26.pcx" in content())
        click(571, 413)
        wait_for(lambda: "movie c02z8.ssk displayed" in content())
        click(140, 176)
        wait_for(lambda: "loaded detail c02z8b.pcx" in content())
        time.sleep(1.3)
        key(0x1B)
        wait_for(lambda: "loaded detail c02z8a.pcx" in content())
        click(280, 260)
        wait_for(lambda: "loaded detail c02z8c.pcx" in content())
        key(0x1B)
        wait_for(lambda: content().count("loaded detail c02z8a.pcx") == 2)
        key(0x1B)
        click(320, 310)
        wait_for(lambda: content().count("movie c02z8.ssk displayed") == 2)
        key(0x1B)
        key(0x1B)
        assert p.wait(timeout=8) == 0
        print("Original cabinet lock, remapped inventory key, right-click toolbar, both documents and reopening verified.")
    elif args.inventory_revolver:
        objects = pathlib.Path(args.data) / "BDAHLIA" / "INVENTOR"
        package = (objects / "PUZZLE" / "PINV0" / "PUZZLE.PL").read_bytes()
        count, directory = struct.unpack_from("<HI", package)
        entries = [struct.unpack_from("<I8s4s", package, directory + i * 20) for i in range(count)]
        members = {name.rstrip(b"\0"): package[start:end]
                   for (start, name, ext), (end, _, _) in zip(entries, entries[1:] + [(directory, b"", b"")])
                   if ext.rstrip(b"\0").upper() == b"PCX"}
        art = Image.open(io.BytesIO(members[b"INV0"])).convert("RGB")
        preview_area = (*position(0, 0), *position(500, 449))

        def verify_revolver(original, pointer):
            if scale != 1 or args.backend != "surfacesdl":
                return
            expected = original.crop((0, 0, 500, 449))
            x, y = pointer

            def matches_original():
                delta = ImageChops.difference(expected, capture().crop(preview_area))
                delta.paste((0, 0, 0), (x - 30, y - 30, x + 40, y + 40))
                return all(high <= limit for (_, high), limit in zip(delta.getextrema(), (8, 4, 8)))

            wait_for(matches_original, timeout=3)

        def frame(number):
            expected = art.copy()
            grip = Image.open(io.BytesIO(members[f"INV0HND{number}".encode("ascii")])).convert("RGB")
            expected.paste(grip, (48, 140))
            return expected

        def start_drag(x, y):
            move(x, y)
            u.mouse_event(0x0002, 0, 0, 0, 0)

        def release_drag():
            u.mouse_event(0x0004, 0, 0, 0, 0)
            time.sleep(0.2)

        start_drag(200, 150)
        try:
            move(200, 215)
            verify_revolver(frame(0), (200, 215))
        finally:
            release_drag()

        start_drag(105, 220)
        try:
            move(105, 242)
            verify_revolver(frame(2), (105, 242))
        finally:
            release_drag()
        verify_revolver(frame(0), (105, 242))

        start_drag(105, 220)
        try:
            for i in range(6):
                point = (105, 220 + 10 * i)
                move(*point)
                verify_revolver(frame(i), point)
        finally:
            release_drag()
        wait_for(lambda: "opened the original revolver grip in the inventory" in content())
        move(475, 447)
        verify_revolver(frame(5), (475, 447))
        click(84, 280)
        wait_for(lambda: "opened original inventory page inv0a.pcx" in content())
        move(475, 447)
        verify_revolver(Image.open(objects / "INV0A.PCX").convert("RGB"), (475, 447))
        click(250, 230)
        wait_for(lambda: "opened original inventory page inv0b.pcx" in content())
        move(475, 447)
        verify_revolver(Image.open(objects / "INV0B.PCX").convert("RGB"), (475, 447))
        click(567, 451)
        assert p.wait(timeout=8) == 0
        print("Original revolver grip, hit mask and key pickup verified.")
    elif args.invitation_save:
        move(320, 240)
        key(ord("I"))
        wait_for(lambda: "opened the original INVENTOR.PCX inventory" in content())
        marker = "opened the original P26 folding invitation"
        invitation_row = None
        for row in range(24):
            click(540, 27 + row * 14)
            time.sleep(0.15)
            if marker in content():
                invitation_row = row
                break
        assert invitation_row is not None, "The saved game has no folding invitation"
        move(510, 398)
        bounds = (*position(30, 0), *position(470, 450))
        initial = capture().crop(bounds)
        assert sum(max(pixel) > 32 for pixel in initial.getdata()) > initial.width * initial.height // 5, "Invitation preview is blank"
        key(0x70)  # F1 opens the original puzzle help.
        wait_for(lambda: "opened original contextual help 428" in content())
        key(0x1B)
        assert not ImageChops.difference(initial, capture().crop(bounds)).getbbox(), "Help changed the invitation"

        def flip_invitation():
            move(160, 224)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            try:
                time.sleep(0.10)
                move(340, 224)
            finally:
                u.mouse_event(0x0004, 0, 0, 0, 0)
            time.sleep(0.15)

        flip_invitation()
        assert ImageChops.difference(initial, capture().crop(bounds)).getbbox(), "The other side was not displayed"
        # Creases in the eight-fold solution, at the flat front or back view.
        creases = ((163, 278), (375, 106), (206, 183), (162, 278),
                   (191, 252), (293, 306), (293, 265), (206, 183))
        for count, (x, y) in enumerate(creases, 1):
            if count in (3, 5):
                flip_invitation()
            click(x, y + 1)
            fold_marker = f"P26 folded the invitation ({count} folds)"
            wait_for(lambda: fold_marker in content(), timeout=4)
            if count == 1:
                click(172, 279)
                wait_for(lambda: "P26 unfolded the invitation (0 folds)" in content(), timeout=4)
                click(x, y + 1)
                wait_for(lambda: content().count(fold_marker) == 2, timeout=4)
        move(510, 398)
        solution = capture().crop(bounds)
        solution.save(work / "invitation-folded.png")
        outline = solution.getbbox()
        assert outline and outline[2] - outline[0] < position(220, 0)[0] - position(0, 0)[0], "The eight folds did not form a diamond"
        # The solution brings eight yellow outlines together from both sides of the sheet.
        yellow = {(i % solution.width, i // solution.width) for i, (red, green, blue) in enumerate(solution.getdata())
                  if red > 188 and green > 144 and blue < 144}
        shapes = 0
        while yellow:
            stack = [yellow.pop()]
            size = 0
            while stack:
                x, y = stack.pop()
                size += 1
                neighbours = {(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)} & yellow
                yellow.difference_update(neighbours)
                stack.extend(neighbours)
            shapes += size >= 20 * scale * scale
        assert shapes == 8, f"The folded clue has {shapes} outlined shapes"
        click(565, 451)
        key(ord("I"))
        wait_for(lambda: content().count("opened the original INVENTOR.PCX inventory") == 2)
        click(540, 27 + invitation_row * 14)
        wait_for(lambda: f"{marker} (8 folds)" in content())
        move(510, 398)
        assert not ImageChops.difference(solution, capture().crop(bounds)).getbbox(), "Reopening changed the folded invitation"
        key(ord("U"))
        wait_for(lambda: "P26 unfolded the invitation (7 folds)" in content())
        key(0x24)  # Home resets the folds and rotation.
        move(510, 398)
        assert not ImageChops.difference(initial, capture().crop(bounds)).getbbox(), "Reset did not unfold the sheet"

        def crease_action(point, action, folds):
            event = f"P26 {action} the invitation ({folds} folds)"
            before = content().count(event)
            click(*point)
            wait_for(lambda: content().count(event) > before, timeout=4)

        # Fold opposite columns inwards. Open the first flap directly while
        # leaving the second fold in place, then compare with the second fold alone.
        crease_action((162, 279), "folded", 1)
        crease_action((337, 279), "folded", 2)
        crease_action((172, 279), "unfolded", 1)
        move(510, 398)
        right_only = capture().crop(bounds)
        key(0x24)
        crease_action((337, 279), "folded", 1)
        move(510, 398)
        assert not ImageChops.difference(right_only, capture().crop(bounds)).getbbox(), "Opening the first flap changed the second one"

        # A horizontal fold across the first vertical flap makes that flap
        # dependent. Its exposed upper edge cannot undo the lower fold.
        key(0x24)
        crease_action((162, 279), "folded", 1)
        crease_action((283, 308), "folded", 2)
        move(510, 398)
        dependent = capture().crop(bounds)
        dependent.save(work / "invitation-dependent.png")
        click(169, 196)
        time.sleep(0.35)
        move(510, 398)
        after = capture().crop(bounds)
        assert not ImageChops.difference(dependent, after).getbbox(), "A dependent flap could be opened"

        # A fold of the wider side moves the sheet beyond its resting outline.
        # The new view should still fit when the sheet turns.
        key(0x24)
        crease_action((174, 279), "folded", 1)
        flip_invitation()
        move(550, 392)
        full_page = capture().crop((*position(0, 0), *position(500, 450)))
        wide_fold = full_page.getbbox()
        assert wide_fold and 0 < wide_fold[0] < wide_fold[2] < full_page.width, "The sheet left the folding area horizontally"
        assert 0 < wide_fold[1] < wide_fold[3] < full_page.height, "The sheet left the folding area vertically"
        click(565, 451)
        print("P26 solution, independent flaps, wide fold, reopening, undo and reset verified.")
    elif args.inventory_pages:
        image_area = (*position(10, 10), *position(450, 445))

        def image():
            return capture().crop(image_area)

        if scale == 1 and args.backend == "surfacesdl":
            move(475, 420)
            source = pathlib.Path(args.data) / "BDAHLIA" / "INVENTOR" / "INV1B.PCX"
            with Image.open(source) as paper:
                original = paper.convert("RGB").crop((10, 10, 450, 445))
                difference = ImageChops.difference(original, image().convert("RGB"))
                # SDL Surface presents this indexed frame through RGB565.
                assert all(high <= limit for (_, high), limit in zip(difference.getextrema(), (8, 4, 8))), (
                    "The rendered report changed the colors in the original palette")

        def drag_page(start_y, end_y):
            move(475, start_y)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            time.sleep(0.08)
            move(475, end_y)
            u.mouse_event(0x0004, 0, 0, 0, 0)
            time.sleep(0.25)

        click(240, 190)
        wait_for(lambda: "opened original inventory page inv1c.pcx at row 0" in content())
        verify((160, 140), (350, 240))
        move(475, 420)
        first = image()
        drag_page(420, 20)
        bottom = image()
        assert ImageChops.difference(first, bottom).getbbox(), "The document did not scroll"
        drag_page(420, 20)
        assert not ImageChops.difference(bottom, image()).getbbox(), "The document scrolled beyond the last row"
        drag_page(20, 420)
        assert not ImageChops.difference(first, image()).getbbox(), "The document did not return to the first row"
        click(240, 190)
        wait_for(lambda: "opened original inventory page inv1a.pcx at row 0" in content())
        click(240, 190)
        wait_for(lambda: content().count("opened original inventory page inv1b.pcx") == 2)
        click(240, 190)
        wait_for(lambda: content().count("opened original inventory page inv1c.pcx") == 2)
        click(529, 42)
        wait_for(lambda: "opened original inventory page inv5a.pcx at row 0" in content())
        click(240, 190)
        wait_for(lambda: "opened original inventory page inv5b.pcx at row 0" in content())
        verify((160, 140), (350, 240))
        click(240, 190)
        wait_for(lambda: content().count("opened original inventory page inv5a.pcx") == 2)
        for item, row in ((22, 56), (23, 70), (25, 84)):
            front = f"opened original inventory page inv{item}a.pcx at row 0"
            back = f"opened original inventory page inv{item}b.pcx at row 0"
            click(529, row)
            wait_for(lambda: front in content())
            click(240, 190)
            wait_for(lambda: back in content())
            click(240, 190)
            wait_for(lambda: content().count(front) == 2)
        click(567, 451)
        assert p.wait(timeout=8) == 0
        assert "verified the original inventory note without duplicates" in content()
        print("Original inventory pages scrolled and turned with the mouse.")
    elif args.rune_solution:
        steps = re.findall(r"P2 step (\d+) at \((\d+),(\d+)\) to \((\d+),(\d+)\) after (\d+) turns",
                           args.rune_solution.read_text(errors="replace"))
        assert [int(step[0]) for step in steps] == list(range(1, 25)), "The mode 75 log must contain all 24 drags"
        click(523, 83)
        click(245, 180)
        wait_for(lambda: "opened the original inventory rune puzzle" in content())
        for _, source_x, source_y, target_x, target_y, turns in steps:
            move(int(source_x), int(source_y))
            for _ in range(int(turns)):
                u.mouse_event(0x0800, 0, 0, 120, 0)
                time.sleep(0.10)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            try:
                move(int(target_x), int(target_y))
            finally:
                u.mouse_event(0x0004, 0, 0, 0, 0)
            time.sleep(0.12)
        move(470, 435)
        assembled = capture()
        gem_area = (*position(185, 140), *position(315, 290))
        gold = sum(r > 148 and g > 103 and b < 88 for r, g, b in assembled.crop(gem_area).convert("RGB").getdata())
        assert gold > 100, "The mounted runes should expose their gold faces"
        key(0x1B)
        wait_for(lambda: "assembled the original P2 rune gemstone" in content())
        assembled.save(work / "rune-board-assembled.png")
        click(585, 384)
        click(523, 27)
        click(571, 413)
        wait_for(lambda: "opened the original DBMENU notice 78" in content())
        click(462, 230)
        assert p.wait(timeout=8) == 0
        print("Original P2 solved inside the inventory with all 24 mouse drags.")
    elif args.inventory_scroll or args.rune_mesh:
        click(571, 413)
        wait_for(lambda: "played the original inventory rejection sound" in content())
        click(523, 83)
        rows = (*position(502, 20), *position(635, 356))
        if args.rune_mesh:
            move(455, 420)
            before_puzzle = capture().crop(rows)
        click(245, 180)
        wait_for(lambda: "opened the original inventory rune puzzle" in content())
        if args.rune_mesh:
            verify((395, 65), (470, 200))
            move(550, 384)
            initial = capture()
            board = (*position(0, 0), *position(500, 450))
            assert (0, 255, 0) not in initial.crop(board).getdata(), "A P2 transparency key was drawn as green"
            rune_pack = pathlib.Path(args.data) / "BDAHLIA/INVENTOR/PUZZLE/P2/RUNES.PL"
            mesh_tool = runpy.run_path(str(pathlib.Path(__file__).with_name("inspect-rune-mesh.py")))
            assets = dict(mesh_tool["members"](rune_pack))
            cloth = Image.open(io.BytesIO(assets["BG.PCX"])).convert("RGB")
            wire_index = assets["BG.RTP"][768 + 8]
            palette = assets["BG.PCX"][-768:]
            wire_rgb = tuple(palette[wire_index * 3:wire_index * 3 + 3])

            def board_pixel(x, y):
                point = (int(left + (x + 0.5) * scale), int(top + (y + 0.5) * scale))
                return initial.getpixel(point)[:3]

            cloth_pixels = wire_pixels = 0
            for y in range(183, 244):
                for x in range(217, 283):
                    rgb = board_pixel(x, y)
                    if max(abs(a - b) for a, b in zip(rgb, cloth.getpixel((x, y)))) <= 8:
                        cloth_pixels += 1
                    if max(abs(a - b) for a, b in zip(rgb, wire_rgb)) <= 8:
                        wire_pixels += 1
            assert cloth_pixels > 3400 and wire_pixels > 80, (cloth_pixels, wire_pixels, "P2 should show the cloth through its wireframe")
            for x1, y1, x2, y2 in ((49, 211, 74, 249), (176, 50, 203, 78), (401, 207, 425, 247), (352, 183, 376, 222)):
                pixels = (board_pixel(x, y) for y in range(y1, y2) for x in range(x1, x2))
                gold = sum(r > 148 and g > 103 and b < 88 for r, g, b in pixels)
                assert gold > 100, (x1, y1, gold, "The gold rune is cropped or missing")
            initial.save(work / "rune-board.png")
            model = (*position(190, 160), *position(310, 285))
            move(250, 220)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            move(290, 233)
            u.mouse_event(0x0004, 0, 0, 0, 0)
            move(550, 384)
            rotated = capture()
            assert ImageChops.difference(initial.crop(model), rotated.crop(model)).getbbox(), "The gem did not turn"
            rotated.save(work / "rune-board-rotated.png")
            move(418, 100)
            u.mouse_event(0x0002, 0, 0, 0, 0)
            move(400, 180)
            u.mouse_event(0x0004, 0, 0, 0, 0)
            move(550, 384)
            dropped = capture()
            for point in ((418, 100), (400, 180)):
                x, y = point
                area = (*position(x - 15, y - 15), *position(x + 15, y + 15))
                assert ImageChops.difference(rotated.crop(area), dropped.crop(area)).getbbox(), (point, "The rune did not move")
            click(585, 384)
        else:
            key(0x1B)
        wait_for(lambda: "returned to inventory from the rune puzzle" in content())
        move(455, 420)
        if args.rune_mesh:
            assert ImageChops.difference(before_puzzle, capture().crop(rows)).getbbox(), "The click on the scroll arrow was lost"
            click(550, 384)
            move(455, 420)
            assert not ImageChops.difference(before_puzzle, capture().crop(rows)).getbbox(), "The arrow did not restore the rows"
            openings = content().count("opened the original inventory rune puzzle")
            returns = content().count("returned to inventory from the rune puzzle")
            click(245, 180)
            wait_for(lambda: content().count("opened the original inventory rune puzzle") == openings + 1)
            move(550, 384)
            assert not ImageChops.difference(dropped.crop(board), capture().crop(board)).getbbox(), "Reopening changed the rune board"
            key(0x1B)
            wait_for(lambda: content().count("returned to inventory from the rune puzzle") == returns + 1)
            move(455, 420)
        first_items = capture().crop(rows)
        click(585, 384)
        move(455, 420)
        assert ImageChops.difference(first_items, capture().crop(rows)).getbbox(), "Inventory down button did not scroll"
        click(550, 384)
        move(455, 420)
        assert not ImageChops.difference(first_items, capture().crop(rows)).getbbox(), "Inventory up button did not restore the list"
        click(585, 384)
        click(523, 27)
        click(571, 413)
        wait_for(lambda: "verified selection of inventory item 101 after scrolling" in content())
        wait_for(lambda: "opened the original DBMENU notice 78" in content())
        click(462, 230)
        assert p.wait(timeout=8) == 0
        print("Original inventory rejection, rune hotspot, scroll buttons, item selection and empty notice verified.")
    elif args.dresser_key:
        controls = "opened the original P15 key controls"
        key(0x49)
        wait_for(lambda: "opened the original INVENTOR.PCX inventory" in content())
        click(575, 414)
        wait_for(lambda: content().count(controls) == 1)
        key(0x1B)
        wait_for(lambda: content().count(ready) == 2)
        toolbar(320, 196)
        wait_for(lambda: content().count("opened the original INVENTOR.PCX inventory") == 2)
        click(575, 414)
        wait_for(lambda: content().count(controls) == 2)
        handle, left_turn, right_turn = (228, 342), (150, 260), (300, 260)
        for point in (handle, left_turn, handle, right_turn, right_turn, handle, left_turn, handle):
            click(*point)
        wait_for(lambda: any("movie c16z7a.ssk" in line and "completed" in line for line in content().splitlines()))
        click(330, 310)
        wait_for(lambda: "loaded detail c16z7b.pcx" in content() or "loaded detail c16z7c.pcx" in content())
        if "loaded detail c16z7c.pcx" not in content():
            click(330, 310)
        wait_for(lambda: "loaded detail c16z7c.pcx" in content())
        click(25, 240)
        if p.poll() is None and u.GetForegroundWindow() == hwnd:
            try:
                p.wait(timeout=1)
            except subprocess.TimeoutExpired:
                click(25, 240)
        assert p.wait(timeout=12) == 0
        assert "verified retrying the original dresser lock after cancellation" in content()
        print("Saved key lockout repaired, cancellation retried from the toolbar, and tooth collected.")
    elif args.bellhop_door_save:
        assert "c18a.aex -> p2a/c18s2.pcx" in content().lower()
        move(320, 110)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        time.sleep(0.15)
        u.mouse_event(0x0004, 0, 0, 0, 0)
        wait_for(lambda: "c19a.aex ->" in content().lower(), timeout=190)
        assert re.search(r"(?:movie jp218e\.ssk displayed [^\n]*completed|IAVF .*jp218e\.tsh completed)",
                         content(), re.IGNORECASE)
        print("The C18A transom played JP218E and entered C19A after loading the save.")
    elif args.music_slider:
        click(480, 345)
        wait_for(lambda: "opened the original OPTION1.BBM" in content())
        crop = (*position(238, 146), *position(403, 181))
        move(430, 180)
        middle = capture().crop(crop)
        move(324, 173)
        u.mouse_event(0x0002, 0, 0, 0, 0)
        try:
            time.sleep(0.15)
            assert "music mixer volume" not in content(), "Grabbing the thumb changed its value"
            move(440, 210)
            wait_for(lambda: "music mixer volume 256" in content())
            right_frame = capture().crop(crop)
            move(230, 210)
            wait_for(lambda: "music mixer volume 0" in content())
            left_frame = capture().crop(crop)
        finally:
            u.mouse_event(0x0004, 0, 0, 0, 0)
        for end, px in ((left_frame, 245), (right_frame, 395)):
            offset = position(px, 156)
            edge = (offset[0] - crop[0], offset[1] - crop[1])
            changed = ImageChops.difference(middle, end)
            assert changed.crop((*edge, position(px + 5, 176)[0] - crop[0],
                                 position(px + 5, 176)[1] - crop[1])).getbbox(), "The thumb missed the original track endpoint"
            changed_bounds = changed.getbbox()
            assert changed_bounds[1] >= edge[1] and changed_bounds[3] <= position(px, 176)[1] - crop[1], changed_bounds
        click(321, 173)
        wait_for(lambda: "music mixer volume 126" in content())
        key(0x1B)
        wait_for(lambda: re.search(r"^music_volume=126$", ini.read_text(), re.MULTILINE))
        print("Original slider track, unchanged grab, live mixer endpoints and persisted volume verified.")
    elif args.scummvm_video_save:
        key(0x74)  # F5
        for expected in ("true", "false"):
            key(ord("O"))
            click(101, 123)
            click(477, 380)
            time.sleep(0.35)  # Let ScummVM release the Windows config file before reading it.
            wait_for(lambda: f"blackdahlia_original_video={expected}" in ini.read_text())
        print("Original video rendering was enabled and disabled from ScummVM's Game options.")
    elif args.scummvm_menu_save:
        panorama_area = (*position(80, 120), *position(560, 365))
        move(600, 440)
        # Save at a different angle from the input slot to identify the restored save.
        key(0x27)
        previous = capture().crop(panorama_area)
        key(0x74)  # F5
        wait_for(lambda: ImageChops.difference(previous, capture().crop(panorama_area)).getbbox())
        click(320, 209)
        click(85, 70)
        for letter in "F5 TEST":
            key(ord(letter))
        click(575, 451)
        slot = work / "blackdahlia.001"
        wait_for(lambda: save_caption_present(slot, b"f5 test"))
        hwnd = wait_for(window)
        focus_game()
        wait_for(lambda: not ImageChops.difference(previous, capture().crop(panorama_area)).getbbox())
        key(0x27)  # Pan right before loading.
        wait_for(lambda: ImageChops.difference(previous, capture().crop(panorama_area)).getbbox())
        hwnd = wait_for(window)
        focus_game()
        key(0x74)
        click(320, 181)
        click(85, 52)
        click(575, 451)
        wait_for(lambda: content().count(ready) == 2)
        move(600, 440)
        wait_for(lambda: not ImageChops.difference(previous, capture().crop(panorama_area)).getbbox())
        print("F5 opened ScummVM's menu, saved the named slot and restored the original panorama.")
    elif args.toolbar_save:
        openings = content().count("opened the original TB0.BBM")
        move(320, 240)
        key(0x1B)
        wait_for(lambda: content().count("opened the original TB0.BBM") > openings)
        # TB0 is centered at (320, 240). Sample the left portion of the
        # rows, away from the mouse sprite on the right edge.
        area = (*position(270, 149), *position(347, 331))
        move(390, 240)
        idle = capture().crop(area)
        for row in range(8):
            row_top = 170 + 18 * row
            move(360, row_top + 8)
            changed = wait_for(lambda: ImageChops.difference(idle, capture().crop(area)).getbbox(), timeout=3)
            top_pixels = position(0, row_top)[1] - area[1]
            bottom_pixels = position(0, row_top + 18)[1] - area[1]
            assert changed[1] >= top_pixels and changed[3] <= bottom_pixels, (row, changed, "Highlight overlaps a different menu row")
        move(390, 240)
        assert not ImageChops.difference(idle, capture().crop(area)).getbbox(), "Toolbar did not restore the idle artwork"
        # The old hitboxes selected Help from this edge of the Notebook row.
        click(320, 239)
        wait_for(lambda: "opened the original NOTEBOOK.PCX with 1 notes" in content())
        key(0x1B)
        toolbar(320, 243, keyboard=True)
        help_info = wait_for(lambda: re.search(r"opened original contextual help \d+ \((\d+) lines\)", content()))
        help_top = (480 - (22 + min(int(help_info.group(1)), 10) * 14)) // 2
        verify((512, help_top + 8), (470, help_top + 25))
        click(512, help_top + 8)
        print("All eight toolbar highlights, the Notebook row edge and the Help cursor verified.")
    elif args.menu_save:
        def confirm_restore(check_cancel=False):
            prompt = "opened the original SAVE3.BBM restore prompt"
            previous = content().count(prompt)
            paper = (*position(264, 134), *position(468, 288))
            off_card = (510, 130)
            move(*off_card)
            page = capture().crop(paper) if check_cancel else None
            click(180, 55)
            wait_for(lambda: content().count(prompt) == previous + 1)
            if check_cancel:
                move(*off_card)
                assert ImageChops.difference(page, capture().crop(paper)).getbbox(), "Restore confirmation is missing"
                click(290, 256)
                wait_for(lambda: "cancelled the original SAVE3.BBM restore prompt" in content())
                move(*off_card)
                assert not ImageChops.difference(page, capture().crop(paper)).getbbox(), "Cancel changed the save page"
                click(180, 55)
                wait_for(lambda: content().count(prompt) == previous + 2)
            click(290, 237)

        click(480, 345)
        wait_for(lambda: "opened the original OPTION1.BBM" in content())
        move(430, 250)
        before = capture()
        click(276, 160)
        move(430, 250)
        after = capture()
        slider = (*position(244, 151), *position(400, 171))
        assert ImageChops.difference(before, after).crop(slider).getbbox(), "music slider stayed in place"
        click(350, 217)
        key(0x4B)
        wait_for(lambda: "assigned original shortcut 2 to k" in content())
        key(0x1B)
        wait_for(lambda: content().count(ready) == 2)
        click(350, 305)
        wait_for(lambda: "opened the original SAVE.PCX" in content())
        confirm_restore(check_cancel=True)
        wait_for(lambda: content().count("loaded 3 original mouse cursors") == 1)
        for letter in "DVH":
            key(ord(letter))
        key(0x49)
        assert "opened the original INVENTOR.PCX inventory" not in content()
        key(0x4B)
        wait_for(lambda: "opened the original INVENTOR.PCX inventory" in content())
        key(0x1B)
        toolbar(320, 225, keyboard=True)
        wait_for(lambda: "opened the original NOTEBOOK.PCX with 1 notes" in content())
        key(0x1B)
        toolbar(320, 243)
        help_info = wait_for(lambda: re.search(r"opened original contextual help (\d+) \((\d+) lines\)", content()))
        help_lines = int(help_info.group(2))
        help_height = 22 + min(help_lines, 10) * 14
        help_top = (480 - help_height) // 2
        if help_lines > 10:
            help_area = (*position(130, help_top + 18), *position(490, help_top + help_height - 4))
            move(320, 140)
            help_first = capture().crop(help_area)
            click(510, help_top + help_height - 10)
            move(320, 140)
            assert ImageChops.difference(help_first, capture().crop(help_area)).getbbox(), "Help did not scroll"
        click(512, help_top + 8)
        toolbar(320, 279)
        wait_for(lambda: "opened the original SAVE.PCX save screen" in content())
        click(180, 55)
        edit = wait_for(lambda: re.search(r"editing original save caption for slot (\d+)", content()))
        new_save = work / f"blackdahlia.{int(edit.group(1)):03}"
        for letter in "NOTA":
            key(ord(letter))
        key(0x0D)
        wait_for(lambda: save_caption_present(new_save, b"nota"))
        toolbar(320, 279)
        wait_for(lambda: content().count("opened the original SAVE.PCX save screen") == 2)
        click(28, 220)
        wait_for(lambda: content().count("turned the original save book to page 1") == 1)
        click(180, 55)
        wait_for(lambda: content().count("editing original save caption") == 2)
        before_cancel = new_save.read_bytes()
        key(0x08)
        key(0x1B)
        assert new_save.read_bytes() == before_cancel, "Cancelling changed the existing save"
        click(180, 55)
        wait_for(lambda: content().count("editing original save caption") == 3)
        for _ in "nota":
            key(0x08)
        for letter in "TITOLO":
            key(ord(letter))
        key(0x0D)
        wait_for(lambda: save_caption_present(new_save, b"titolo"))
        assert len(list(work.glob("blackdahlia.[0-9][0-9][0-9]"))) == 10, "Overwriting created a new slot"
        toolbar(320, 261)
        wait_for(lambda: content().count("opened the original SAVE.PCX restore screen") == 2)
        spine = (*position(15, 80), *position(52, 420))
        page_label = (*position(84, 95), *position(107, 164))
        first_page = capture()
        click(625, 220)
        wait_for(lambda: "turned the original save book to page 2" in content())
        second_page = capture()
        assert ImageChops.difference(first_page.crop(spine), second_page.crop(spine)).getbbox(), "The book spine did not change"
        assert ImageChops.difference(first_page.crop(page_label), second_page.crop(page_label)).getbbox(), "Page label did not change"
        click(28, 220)
        wait_for(lambda: content().count("turned the original save book to page 1") == 2)
        move(320, 155)
        returned_page = capture()
        assert not ImageChops.difference(first_page.crop(spine), returned_page.crop(spine)).getbbox(), "The first spine was not restored"
        assert not ImageChops.difference(first_page.crop(page_label), returned_page.crop(page_label)).getbbox(), "The first page label was not restored"
        confirm_restore()
        wait_for(lambda: content().count("loaded 3 original mouse cursors") == 2)
        key(0x08)
        wait_for(lambda: content().count(ready) == 3)
        click(355, 269)
        wait_for(lambda: content().count("loaded 3 original mouse cursors") == 3)
        key(0x08)
        wait_for(lambda: content().count(ready) == 4)
        click(555, 420)
        assert p.wait(timeout=8) == 0
        assert "blackdahlia_hotkey_2=k" in ini.read_text()
        print("Original options, shortcuts, help, save naming, overwrite, page turning and restore confirmation verified.")
    else:
        verify((290, 85), (350, 105))
        verify((305, 230), (400, 260))
        # A visible strip at the bottom of the report was below the old hitbox.
        click(348, 428)
        wait_for(lambda: "loaded detail c01z1c.pcx" in content())
        move(95, 290)
        unlabelled = capture()
        for x, y in ((320, 90), (320, 425)):
            move(x, y)
            # Cursor 5 is 22 pixels tall. The original renders the label below it.
            area = (*position(x - 2, y + 20), *position(x + 65, y + 42))
            label = capture().crop(area)
            difference = ImageChops.difference(unlabelled.crop(area), label)
            assert difference.getbbox(), "The label was not drawn"
            border = label.crop((round(30 * scale), 0, round(60 * scale), round(5 * scale)))
            assert sum(max(rgb) < 30 for rgb in border.getdata()) >= round(25 * scale), (
                difference.getbbox(), "The label should have a dark border")
            interior = label.crop((round(5 * scale), round(5 * scale), round(57 * scale), round(16 * scale)))
            assert sum(min(rgb) >= 240 for rgb in interior.getdata()) > 40 * scale * scale
            assert any(max(rgb) < 30 for rgb in interior.getdata()), "The label has no text"
            move(95, 290)
            assert not ImageChops.difference(unlabelled.crop(area), capture().crop(area)).getbbox(), "The label stayed on the report"
        captions = re.findall(r"document police_report mouse label: (.+)", content())
        assert len(set(captions)) == 2, captions
        print("Original report mouse labels verified", ", ".join(dict.fromkeys(captions)), flush=True)
        verify((305, 90), (400, 110))
        click(90, 60)
        wait_for(lambda: content().count("loaded detail c01z1a.pcx") >= 2)
        # The lower half of the card was previously treated as the report.
        click(360, 342)
        wait_for(lambda: "loaded detail c01z1b.pcx" in content())
        verify((275, 125), (425, 155))
        click(90, 80)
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
