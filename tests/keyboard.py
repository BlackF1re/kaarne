import gi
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


def wait_for(check, description):
    until = time.monotonic() + 8
    while time.monotonic() < until:
        result = check()
        if result:
            return result
        time.sleep(0.04)
    raise AssertionError(description)


def test(daemon, wm_binary):
    run("setxkbmap", "-layout", "us,ru")
    with tempfile.TemporaryDirectory() as scratch:
        state = Path(scratch) / "state"
        wm = subprocess.Popen([wm_binary])
        keyboard = subprocess.Popen([daemon])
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
            q = (x + 4 + (width - 8) // 26, y + 4 + (height - 8) // 8)
            group = (x + 4 + (width - 8) // 16, y + 4 + 7 * (height - 8) // 8)
            click(q)
            wait_for(lambda: state.read_text().splitlines()[-1] == "q|", "touch did not type q")
            field_click(1)
            for _ in range(8):
                assert mapped(), "keyboard unmapped during a text-to-text transition"
                time.sleep(0.04)
            click(group)
            click(q)
            wait_for(lambda: state.read_text().splitlines()[-1] == "q|\u0439",
                     "touch did not use the second configured XKB layout")
            field_click(2)
            wait_for(lambda: not mapped(), "outside click did not close keyboard")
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
