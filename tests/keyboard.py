import ctypes
import gi
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk, GLib


def client(path):
    window = Gtk.Window(title="Keyboard focus fixture")
    window.set_default_size(560, 240)
    window.move(10, 10)
    box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
    first, second = Gtk.Entry(), Gtk.Entry()
    other = Gtk.Button(label="Outside both fields")
    for widget in (first, second, other):
        box.pack_start(widget, False, False, 8)
    window.add(box)
    window.show_all()
    other.grab_focus()

    def publish():
        geometry = window.get_window().get_origin()
        coords = [(geometry.x + 100, geometry.y + w.get_allocation().y + 12)
                  for w in (first, second, other)]
        payload = "\n".join(f"{x} {y}" for x, y in coords)
        temp = path.with_suffix(".tmp")
        temp.write_text(f"{payload}\n{first.get_text()}|{second.get_text()}\n")
        temp.replace(path)
        return True

    GLib.timeout_add(30, publish)
    Gtk.main()


def run(*command):
    return subprocess.check_output(command, text=True, timeout=5)


def lock_group(group):
    x11 = ctypes.CDLL("libX11.so.6")
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XkbLockGroup.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    display = x11.XOpenDisplay(None)
    assert display
    try:
        assert x11.XkbLockGroup(display, 0x0100, group)
    finally:
        x11.XCloseDisplay(display)


def pixmap_bytes(window):
    # Query server-side resources rather than client RSS. XRes accepts
    # a resource ID belonging to the client whose pixmaps are counted.
    x11 = ctypes.CDLL("libX11.so.6")
    xres = ctypes.CDLL("libXRes.so.1")
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    xres.XResQueryClientPixmapBytes.argtypes = [
        ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_ulong)]
    xres.XResQueryClientPixmapBytes.restype = ctypes.c_int
    display = x11.XOpenDisplay(None)
    assert display
    try:
        size = ctypes.c_ulong()
        assert xres.XResQueryClientPixmapBytes(display, int(window, 16), ctypes.byref(size))
        return size.value
    finally:
        x11.XCloseDisplay(display)


def wait_for(check, description):
    until = time.monotonic() + 8
    while time.monotonic() < until:
        result = check()
        if result:
            return result
        time.sleep(0.04)
    raise AssertionError(description)


def test(daemon, wm_binary):
    run("setxkbmap", "-layout", "us,ru,de")
    with tempfile.TemporaryDirectory() as scratch:
        state = Path(scratch) / "state"
        wm = subprocess.Popen([wm_binary])
        config = Path(scratch) / "kaarne"
        config.mkdir()
        (config / "keyboard.conf").write_text("250 320 32 1\n")
        keyboard = subprocess.Popen([daemon], env=dict(os.environ, XDG_CONFIG_HOME=scratch))
        app = None
        try:
            def window_id():
                listing = run("xwininfo", "-root", "-tree")
                match = re.search(r'(0x[0-9a-f]+) "Kaarne Keyboard"', listing)
                return match.group(1) if match else None

            kid = wait_for(window_id, "keyboard window was not created")
            time.sleep(0.4)
            app = subprocess.Popen([sys.executable, __file__, "--client", str(state)])
            wait_for(state.exists, "GTK application did not start")

            def mapped():
                return "Map State: IsViewable" in run("xwininfo", "-id", kid)

            def click(xy):
                run("xdotool", "mousemove", *map(str, xy), "click", "1")

            def field_click(number):
                lines = state.read_text().splitlines()
                click(lines[number].split())

            assert not mapped(), "keyboard opened on a non-editable control"
            field_click(0)
            wait_for(mapped, "GTK text focus did not open the keyboard")
            raw = run("xwininfo", "-id", kid)
            bounds = [int(re.search(rf"{key}:\s+(-?\d+)", raw).group(1))
                      for key in ("Absolute upper-left X", "Absolute upper-left Y", "Width", "Height")]
            x, y, width, height = bounds

            def position(row, fraction, rows=5):
                return (x + 6 + int((width - 12) * fraction),
                        y + 4 + (2*row+1) * (height-8) // (2*rows))

            def hold(xy):
                run("xdotool", "mousemove", *map(str, xy), "mousedown", "1",
                    "sleep", "0.36", "mouseup", "1")

            def expect(text, message):
                try:
                    wait_for(lambda: state.read_text().splitlines()[-1] == text, message)
                except AssertionError:
                    raise AssertionError(f"{message}: {state.read_text().splitlines()[-1]!r}") from None

            q = position(1, .037)
            space = position(4, .5)
            click(q)
            expect("q|", "touch did not type q")
            field_click(1)
            for _ in range(8):
                assert mapped(), "keyboard unmapped during a text-to-text transition"
                time.sleep(0.04)

            hold(space)
            click((x + width//2, y + 10 + 54 + 26))
            click(q)
            expect("q|й", "radio selection did not switch to Russian")
            keymap_before = run("xmodmap", "-pke")
            hold(q)
            expect("q|й%", "single alternate was not typed on release")
            hold(position(1, 4.5/11))
            click((x+6+4*(width-12)//11 + 55, y+47))
            expect("q|й%ё", "secondary popup did not type ё")
            hold(position(2, 2.5/11))
            expect("q|й%ё₽", "alternate was not delivered to the GTK entry")
            wait_for(lambda: run("xmodmap", "-pke") == keymap_before,
                     "temporary Unicode keycodes were not released")

            shift = position(3, .04)
            run("xdotool", "mousemove", *map(str, shift), "click", "--repeat", "2",
                "--delay", "80", "1")
            click(q)
            click(q)
            expect("q|й%ё₽ЙЙ", "double-tap did not lock Shift across key presses")
            click(shift)
            click(q)
            click(shift)
            click(position(0, .05))
            click(q)
            click(space)
            expect("q|й%ё₽ЙЙй!й ", "shift or short space did not return to lowercase")

            run("setxkbmap", "-layout", "us,ru")
            lock_group(0)
            time.sleep(.2)
            hold(space)
            click(q)
            expect("q|й%ё₽ЙЙй!й й", "two-layout hold did not switch layouts without typing a space")

            app_window = re.search(r'(0x[0-9a-f]+) "Keyboard focus fixture"', run("xwininfo", "-root", "-tree")).group(1)
            run(daemon, "--preview-for", app_window, "25", "0", "11")
            wait_for(lambda: re.search(r"Height:\s+256\b", run("xwininfo", "-id", kid)),
                     "height preview did not use the draft height")
            click((x + 32, y+height-256 + 30))
            time.sleep(.12)
            assert state.read_text().splitlines()[-1] == "q|й%ё₽ЙЙй!й й", "preview typed into the focused entry"
            run(daemon, "--hide-for", app_window)
            wait_for(lambda: not mapped(), "preview did not close")
            field_click(0)
            wait_for(mapped, "keyboard did not reopen after preview")
            # The server must actually release the back buffer, including
            # any Xft Picture retaining it. Repeat after preview and typing.
            visible_bytes = pixmap_bytes(kid)
            field_click(2)
            wait_for(lambda: not mapped(), "outside click did not close keyboard")
            wait_for(lambda: visible_bytes - pixmap_bytes(kid) >= width * height,
                     "hidden keyboard retained its server-side back buffer")
            hidden_bytes = pixmap_bytes(kid)
            for _ in range(3):
                field_click(0)
                wait_for(mapped, "keyboard did not reopen")
                wait_for(lambda: pixmap_bytes(kid) - hidden_bytes >= width * height,
                         "keyboard back buffer was not recreated")
                field_click(2)
                wait_for(lambda: not mapped(), "keyboard did not hide again")
                wait_for(lambda: pixmap_bytes(kid) <= hidden_bytes + 4096,
                         "keyboard pixmaps accumulated after hide/show")
            print(f"Keyboard server pixmaps: shown={visible_bytes} hidden={hidden_bytes} bytes")
        finally:
            for proc in (app, keyboard, wm):
                if proc is not None:
                    proc.terminate()
                    proc.wait(timeout=5)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--client":
        client(Path(sys.argv[2]))
    else:
        test(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "openbox")
