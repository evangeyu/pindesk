#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 喻斌强
# SPDX-License-Identifier: MIT
"""Two-screen desktop test of pindesk inside an isolated, nested KWin.

Nothing here touches the real desktop session: the script starts its own D-Bus session,
its own headless KWin with two virtual outputs (1280x800 at scale 1.0 and 1280x800 at
scale 1.5), a pattern that identifies every pixel of every screen, and the program
under test with a private HOME. Input is injected through KWin's fake-input protocol
and what is really on screen is read back through KWin's own screenshot interface.

    python3 tests/desktop/run_nested.py [--build DIR] [--only a,b] [--keep] [--restricted | --real-portal]

--restricted leaves KWin's screenshot permission check on and runs the scenarios about
authorisation (install-desktop) instead of the normal set.
--real-portal runs the global-shortcut scenarios against the system's own
xdg-desktop-portal and its KDE backend (started inside the nested session) instead of
the stand-in, with the keys typed into the nested compositor.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SOCKET = "pindesk-test"
S0, S1 = "Virtual-0", "Virtual-1"
S1_X = 1280  # logical x of the second screen


# ---------------------------------------------------------------------------------------
def outer(args):
    build = os.path.abspath(args.build)
    for needed in ("pindesk", "pindesk_test_pattern", "libpindesk_layershell.so"):
        if not os.path.exists(os.path.join(build, needed)):
            sys.exit("missing %s in %s: build the project first" % (needed, build))
    for tool in ("kwin_wayland", "dbus-run-session", "kscreen-doctor"):
        if not shutil.which(tool):
            sys.exit("this test needs %s" % tool)
    root = tempfile.mkdtemp(prefix="pindesk-nested-")
    runtime = os.path.join(root, "rt")
    os.makedirs(runtime, mode=0o700)
    os.makedirs(os.path.join(root, "tmp"))
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": root,
        "XDG_RUNTIME_DIR": runtime,
        "TMPDIR": os.path.join(root, "tmp"),
        "LANG": "C.UTF-8",
        "XDG_CURRENT_DESKTOP": "KDE",
        "XDG_SESSION_TYPE": "wayland",
        "XDG_MENU_PREFIX": "plasma-",  # as in a Plasma session; without a menu KDE indexes no launcher entries
        "WAYLAND_DISPLAY": SOCKET,
        "QT_QPA_PLATFORM": "wayland",
        "LIBGL_ALWAYS_SOFTWARE": "1",
        "NO_AT_BRIDGE": "1",
        "QT_ACCESSIBILITY": "0",
    }
    if not args.restricted:
        env["KWIN_WAYLAND_NO_PERMISSION_CHECKS"] = "1"
        env["KWIN_SCREENSHOT_NO_PERMISSION_CHECKS"] = "1"
    interpreter = sys.executable
    if args.restricted:
        # KWin authorises a program by the path of its executable. Several launcher entries on a
        # normal system start "python3 ...", so the test gets an interpreter under a path of its own.
        os.makedirs(os.path.join(root, "bin"))
        interpreter = os.path.join(root, "bin", "pindesk-test-python")
        shutil.copy2(os.path.realpath(sys.executable), interpreter)
    command = ["timeout", "--kill-after=5", str(args.timeout), "dbus-run-session", "--", interpreter,
               os.path.abspath(__file__), "--inner", "--build", build]
    if args.only:
        command += ["--only", args.only]
    if args.restricted:
        command.append("--restricted")
    if args.real_portal:
        command.append("--real-portal")
    code = subprocess.call(command, env=env, cwd=root)
    sweep(runtime)
    if code != 0 or args.keep:
        print("logs kept in %s" % root)
    else:
        shutil.rmtree(root, ignore_errors=True)
    return code


def sweep(runtime):
    """Ends whatever the nested session left behind: services the session bus started on
    demand (the portal, System Settings opened by it ...) are not children of this script.
    They are recognised by the private runtime directory in their environment."""
    marker = ("XDG_RUNTIME_DIR=%s" % runtime).encode()
    import signal
    for signum in (signal.SIGTERM, signal.SIGKILL):
        found = []
        for entry in os.listdir("/proc"):
            if not entry.isdigit() or int(entry) == os.getpid():
                continue
            try:
                if marker in open("/proc/%s/environ" % entry, "rb").read().split(b"\0"):
                    found.append(int(entry))
            except OSError:
                continue
        for pid in found:
            try:
                os.kill(pid, signum)
            except OSError:
                pass
        if not found:
            return
        time.sleep(1.0)


# ---------------------------------------------------------------------------------------
def normal(col, row, index):
    return (8 + 15 * col, 8 + 25 * row, 60 + 120 * index)


def alt(col, row, index):
    return (247 - 15 * col, 247 - 25 * row, 100 + 120 * index)


def chrome_s0(x, y):
    """Parts of the first screen's overlay that are not the frame: hint bar and the magnifier."""
    return y < 80 or (x > 960 and y > 500)


def chrome_s1(x, y):
    return y < 90


def dimmed(colour):
    # The overlay's veil: QColor(4, 12, 25, 120) over the frame.
    return tuple(round(c * 135 / 255 + d * 120 / 255) for c, d in zip(colour, (4, 12, 25)))


def read_ppm(path):
    data = open(path, "rb").read()
    tokens, pos = [], 0
    while len(tokens) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        tokens.append(data[pos:end])
        pos = end
    assert tokens[0] == b"P6", tokens
    width, height = int(tokens[1]), int(tokens[2])
    pixels = data[pos + 1:]
    assert len(pixels) == width * height * 3, (len(pixels), width, height)
    return width, height, lambda x, y: tuple(pixels[(y * width + x) * 3:(y * width + x) * 3 + 3])


class Failure(Exception):
    pass


class Bed:
    """The nested session and the helpers the scenarios use."""

    def __init__(self, build, restricted, real_portal=False):
        self.build = build
        self.restricted = restricted
        self.real_portal = real_portal
        self.app_path = os.path.join(build, "pindesk")
        self.home = os.environ["HOME"]
        self.procs = []
        self.app = None
        self.passed = 0
        self.failed = []
        self.scenario = ""
        self.input = None

    # --- processes ------------------------------------------------------------------
    def spawn(self, label, argv, extra=None, remove=()):
        env = dict(os.environ)
        for key in remove:
            env.pop(key, None)
        env.update(extra or {})
        log = open(os.path.join(self.home, label + ".log"), "a")
        proc = subprocess.Popen(argv, stdout=log, stderr=subprocess.STDOUT, env=env)
        self.procs.append(proc)
        return proc

    def stop(self, proc):
        if proc and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                proc.kill()
        if proc in self.procs:
            self.procs.remove(proc)

    def stop_all(self):
        for proc in reversed(list(self.procs)):
            self.stop(proc)

    def start_compositor(self):
        # With the real portal the compositor also plays KDE's global shortcut service.
        shortcuts = [] if self.real_portal else ["--no-global-shortcuts"]
        self.spawn("kwin", ["kwin_wayland", "--virtual", "--output-count", "2", "--width", "1280", "--height", "800",
                            "--no-lockscreen", *shortcuts, "--no-kactivities", "--socket", SOCKET],
                   remove=("WAYLAND_DISPLAY", "QT_QPA_PLATFORM"))
        path = os.path.join(os.environ["XDG_RUNTIME_DIR"], SOCKET)
        self.wait(lambda: os.path.exists(path), "the nested compositor", 15)
        time.sleep(1.0)
        subprocess.run(["kscreen-doctor", "output.2.scale.1.5"], capture_output=True, timeout=30)
        time.sleep(1.0)
        import fakeinput
        self.input = fakeinput.FakeInput()

    def start_pattern(self, alternative=False):
        proc = self.spawn("pattern", [os.path.join(self.build, "pindesk_test_pattern")] + (["--alt"] if alternative else []))
        time.sleep(1.0)
        return proc

    def start_app(self, extra=None):
        self.app = self.spawn("app", [self.app_path], extra)
        self.wait(lambda: self.cli("list").returncode == 0, "the program to answer", 10)

    def stop_app(self):
        if self.app and self.app.poll() is None:
            self.cli("quit")
            try:
                self.app.wait(5)
            except subprocess.TimeoutExpired:
                pass
        self.stop(self.app)
        self.app = None

    # --- program under test -----------------------------------------------------------
    def cli(self, *args):
        return subprocess.run([self.app_path, *args], capture_output=True, text=True, timeout=30)

    def state(self):
        result = self.cli("list", "--json")
        if result.returncode != 0:
            raise Failure("list --json failed: %s" % result.stderr)
        return json.loads(result.stdout)

    def doctor(self):
        return json.loads(self.cli("doctor", "--json").stdout)

    def shortcuts_settled(self, timeout=15.0):
        """The doctor report once the desktop has answered about the global shortcuts."""
        return self.wait(lambda: self.doctor()["shortcutState"] != "starting" and self.doctor(),
                         "the shortcut registration to settle", timeout)

    # --- the stand-in portal: the test plays the desktop's part -------------------------
    def mock(self):
        import dbus
        return dbus.Interface(dbus.SessionBus().get_object("org.freedesktop.portal.Desktop",
                                                           "/org/freedesktop/portal/desktop"), "pindesk.test.Mock")

    def mock_state(self):
        return json.loads(str(self.mock().State()))

    def press(self, shortcut, hold=0.05):
        """The desktop reports the key bound to this shortcut going down and up again."""
        told = int(self.mock().Key(shortcut, True))
        time.sleep(hold)
        self.mock().Key(shortcut, False)
        time.sleep(0.05)
        return told

    def wait(self, predicate, what, timeout=8.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                value = predicate()
                if value:
                    return value
            except (Failure, json.JSONDecodeError, subprocess.TimeoutExpired):
                pass
            time.sleep(0.1)
        raise Failure("timed out waiting for %s" % what)

    def wait_stage(self, stage, timeout=10.0):
        return self.wait(lambda: self.state()["stage"] == stage and self.state(), "stage %s" % stage, timeout)

    def begin_capture(self, *options):
        self.input.move(1180, 700)  # park the pointer: its magnifier then stays in a known corner
        time.sleep(0.1)
        result = self.cli("capture", *options)
        if result.returncode != 0:
            raise Failure("capture refused: %s %s" % (result.stdout, result.stderr))
        state = self.wait_stage("selecting")
        time.sleep(0.4)  # let the overlays reach the screen
        return state

    def pins(self):
        return self.state()["pins"]

    def wait_pins(self, count):
        self.wait(lambda: self.state()["stage"] == "idle" and len(self.state()["pins"]) == count, "%d pins" % count)
        time.sleep(0.3)
        return self.pins()

    def saved(self, number):
        path = os.path.join(self.home, "pin-%s-%d.ppm" % (number, int(time.time() * 1000)))
        result = self.cli("save", str(number), path)
        if result.returncode != 0:
            raise Failure("save failed: %s" % result.stderr)
        return read_ppm(path)

    # --- the compositor's own view ----------------------------------------------------------
    def windows(self, action=""):
        """The program's windows as KWin knows them, through a KWin script. `action` is run for
        each window `w`; `full` tells whether it covers its whole screen (a selection window)."""
        import dbus
        self.scripts = getattr(self, "scripts", 0) + 1
        marker = "PINDESK-TEST-%d-%d" % (os.getpid(), self.scripts)
        path = os.path.join(self.home, marker + ".js")
        with open(path, "w") as f:
            f.write("""const found = [];
for (const w of workspace.windowList()) {
    if (w.pid !== %d) continue;
    const g = w.frameGeometry, c = w.clientGeometry, o = w.output.geometry;
    const full = g.width >= o.width - 2 && g.height >= o.height - 2;
    found.push({x: g.x, y: g.y, width: g.width, height: g.height, screen: w.output.name, full: full,
                popup: w.popupWindow, active: w.active, caption: String(w.caption), clientX: c.x, clientY: c.y});
    %s
}
console.warn("%s " + JSON.stringify(found));
""" % (self.app.pid, action, marker))
        bus = dbus.SessionBus()
        # loadScript has two overloads: name the one that is meant.
        number = int(bus.call_blocking("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "loadScript", "ss", (path, marker)))
        bus.call_blocking("org.kde.KWin", "/Scripting/Script%d" % number, "org.kde.kwin.Script", "run", "", ())

        def report():
            for line in open(os.path.join(self.home, "kwin.log"), errors="replace"):
                if marker + " " in line:
                    return (json.loads(line.split(marker + " ", 1)[1]),)
            return None
        answer = self.wait(report, "the KWin script")[0]
        bus.call_blocking("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "unloadScript", "s", (marker,))
        return answer

    def layout(self, *settings):
        subprocess.run(["kscreen-doctor", *settings], capture_output=True, timeout=30)
        time.sleep(1.5)

    # --- checks -----------------------------------------------------------------------
    def check(self, condition, message):
        if condition:
            self.passed += 1
            print("  ok    %s" % message, flush=True)
        else:
            self.failed.append("%s: %s" % (self.scenario, message))
            print("  FAIL  %s" % message, flush=True)
        return bool(condition)

    def equal(self, actual, wanted, message):
        return self.check(actual == wanted, "%s (%r)" % (message, actual) if actual == wanted
                          else "%s: got %r, wanted %r" % (message, actual, wanted))

    def pattern(self, label, pixel, width, height, origin, index, palette, *, scale=1.0, veil=False, tolerance=3,
                step=5, margin=3, skip=None):
        """Every sampled pixel must be the pattern colour of the screen pixel it stands for."""
        samples = wrong = worst = 0
        first = None
        for y in range(0, height, step):
            for x in range(0, width, step):
                fx, fy = (origin[0] + x) / scale, (origin[1] + y) / scale
                if not (margin <= fx % 80 <= 80 - margin and margin <= fy % 80 <= 80 - margin):
                    continue
                if skip and skip(x, y):
                    continue
                want = palette(int(fx // 80), int(fy // 80), index)
                if veil:
                    want = dimmed(want)
                got = pixel(x, y)
                deviation = max(abs(a - b) for a, b in zip(want, got))
                samples += 1
                worst = max(worst, deviation)
                if deviation > tolerance:
                    wrong += 1
                    first = first or "at (%d,%d) got %r wanted %r" % (x, y, got, want)
        return self.check(samples > 0 and wrong == 0, "%s: %d samples, %d wrong, largest deviation %d%s"
                          % (label, samples, wrong, worst, (" - " + first) if first else ""))

    def screen_shows(self, label, name, index, palette, rect=None, **kw):
        import kwinshot
        shot = kwinshot.screen(name)
        x, y, w, h = rect or (0, 0, shot.width, shot.height)
        return self.pattern(label, lambda px, py: shot.rgb(x + px, y + py), w, h, (x, y), index, palette, **kw)


# ---------------------------------------------------------------------------------------
# Scenarios. Each starts from: compositor running, the normal pattern on both screens,
# the program freshly started with no pins.

def scenario_environment(t):
    d = t.doctor()
    screens = {s["name"]: s for s in d["screens"]}
    t.equal(sorted(screens), [S0, S1], "two screens")
    t.equal(screens[S0]["scale"], 1.0, "first screen scale")
    t.check(screens[S1]["scale"] in (1.5, 2.0), "second screen scale as Qt reports it (%s)" % screens[S1]["scale"])
    t.begin_capture()
    t.cli("cancel")
    t.wait_stage("idle")
    screens = {s["name"]: s for s in t.doctor()["screens"]}
    t.check(screens[S1]["scale"] == 1.5 and screens[S1]["scaleMeasured"], "after one capture the real scale 1.5 is known")
    t.equal(screens[S1]["x"], S1_X, "second screen is to the right of the first")
    t.equal(d["captureBackends"][0]["id"], "kwin", "first capture method")
    t.check(d["pinWindows"]["layerShell"] and d["pinWindows"]["canPosition"], "pins are layer surfaces that can be positioned")
    t.screen_shows("test bed: first screen shows its pattern", S0, 0, normal)
    t.screen_shows("test bed: second screen shows its pattern", S1, 1, normal)


def scenario_second_screen(t):
    """The two classic multi-monitor defects: capture must work on the non-primary
    screen, and no screen may show another screen's content (or a scaled-down desktop)."""
    state = t.begin_capture()
    overlays = {o["screen"]: o for o in state["overlays"]}
    t.equal(sorted(overlays), [S0, S1], "one selection overlay per screen")
    for name in (S0, S1):
        o = overlays[name]
        t.equal((o["frameWidth"], o["frameHeight"]), (1280, 800), "%s frame is that screen's native pixels" % name)
        t.check(o["exact"] and o["visible"], "%s frame is exact and visible" % name)
    t.equal((overlays[S0]["width"], overlays[S0]["height"]), (1280, 800), "overlay covers the first screen")
    t.check(853 <= overlays[S1]["width"] <= 854 and 533 <= overlays[S1]["height"] <= 534, "overlay covers the second screen")
    # What is really on each screen now: its own content, unscaled, under the veil.
    t.screen_shows("first screen shows only itself while selecting", S0, 0, normal, veil=True, skip=chrome_s0)
    t.screen_shows("second screen shows only itself while selecting", S1, 1, normal, veil=True, skip=chrome_s1)

    # Select on the second (scale 1.5) screen, keeping the selection open with Shift.
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300, hold_shift_on_release=True)
    time.sleep(0.4)
    overlays = {o["screen"]: o for o in t.state()["overlays"]}
    t.equal(overlays[S1]["selection"], [150, 150, 450, 300], "selection in the second screen's own pixels")
    t.check(overlays[S1]["adjusting"], "Shift on release keeps the selection adjustable")
    t.equal(overlays[S0]["selection"][2:], [0, 0], "nothing selected on the other screen")
    t.screen_shows("selected area is shown clear and unscaled", S1, 1, normal, rect=(158, 158, 434, 284))

    import fakeinput
    t.input.tap(fakeinput.KEY_RIGHT)
    t.input.tap(fakeinput.KEY_DOWN)
    time.sleep(0.2)
    overlays = {o["screen"]: o for o in t.state()["overlays"]}
    t.equal(overlays[S1]["selection"], [151, 151, 450, 300], "arrow keys move by one source pixel")
    t.input.tap(fakeinput.KEY_LEFT)
    t.input.tap(fakeinput.KEY_UP)
    t.input.tap(fakeinput.KEY_ENTER)

    pin = t.wait_pins(1)[0]
    t.equal(pin["screen"], S1, "the pin is on the screen it was taken from")
    t.equal((pin["x"], pin["y"], pin["width"], pin["height"]), (100, 100, 300, 200), "the pin sits where the selection was")
    t.equal((pin["imageWidth"], pin["imageHeight"]), (450, 300), "the pin keeps the native pixels")
    t.check(pin["shown"], "the pin is visible")
    width, height, pixel = t.saved(1)
    t.pattern("pin image is exactly the selected screen area", pixel, width, height, (150, 150), 1, normal, tolerance=1, step=3)

    # Replace the background: the pin must still show the old picture, in place, pixel for pixel.
    t.start_pattern(alternative=True)
    t.screen_shows("pin content on screen, in place", S1, 1, normal, rect=(153, 153, 444, 294))
    inside = lambda x, y: 146 <= x <= 604 and 146 <= y <= 454  # noqa: E731
    t.screen_shows("nothing else of the old picture is left", S1, 1, alt, skip=inside)
    t.screen_shows("the other screen has no pin", S0, 0, alt)


def scenario_first_screen(t):
    t.begin_capture()
    t.input.drag(200, 150, 500, 350)  # quick mode: releasing pins at once
    pin = t.wait_pins(1)[0]
    t.equal(pin["screen"], S0, "the pin is on the first screen")
    t.equal((pin["x"], pin["y"], pin["width"], pin["height"]), (200, 150, 300, 200), "position and size")
    t.equal((pin["imageWidth"], pin["imageHeight"]), (300, 200), "native pixels at scale 1")
    width, height, pixel = t.saved(1)
    t.pattern("pin image is the selected area", pixel, width, height, (200, 150), 0, normal, tolerance=1, step=3)

    # A click without a drag creates nothing and the selection stays open.
    t.begin_capture()
    t.input.click(600, 600)
    time.sleep(0.3)
    t.equal(t.state()["stage"], "selecting", "a click does not end the selection")
    import fakeinput
    t.input.tap(fakeinput.KEY_ESC)
    t.wait_stage("idle")
    t.equal(len(t.pins()), 1, "Esc cancels without a new pin")
    t.begin_capture()
    t.input.click(600, 600, fakeinput.BTN_RIGHT)
    t.wait_stage("idle")
    t.equal(len(t.pins()), 1, "right click cancels without a new pin")


def scenario_pins_step_aside(t):
    # Pin 1 on the second screen with the normal palette, then the alternative background.
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    t.wait_pins(1)
    t.start_pattern(alternative=True)
    t.screen_shows("pin 1 shows the old picture", S1, 1, normal, rect=(153, 153, 444, 294))

    # Default: old pins leave the picture. Selection overlaps pin 1.
    t.begin_capture()
    t.screen_shows("while selecting, the frame has no pin in it", S1, 1, alt, veil=True, skip=chrome_s1)
    t.input.drag(S1_X + 200, 150, S1_X + 500, 350)
    pins = t.wait_pins(2)
    width, height, pixel = t.saved(2)
    t.equal((width, height), (450, 300), "second pin size in pixels")
    t.pattern("second pin does not contain the first one", pixel, width, height, (300, 225), 1, alt, tolerance=1, step=3)
    t.equal((pins[1]["x"], pins[1]["y"]), (508, 150), "a pin that would cover another goes beside the selection")
    t.check(all(p["shown"] for p in pins), "all pins are back after the capture")
    t.screen_shows("pin 1 is back on screen", S1, 1, normal, rect=(153, 153, 444, 294))

    # With --include-pins the frozen picture contains pin 1.
    t.begin_capture("--include-pins")
    t.input.drag(S1_X + 200, 150, S1_X + 500, 350)
    t.wait_pins(3)
    width, height, pixel = t.saved(3)
    # Selection starts at pixel (300, 225); pin 1 covers pixels up to (600, 450).
    t.pattern("with --include-pins the old pin is in the picture", lambda x, y: pixel(x, y), 296, 221, (300, 225), 1, normal,
              tolerance=1, step=3)
    t.pattern("and the area beside it is the current background", lambda x, y: pixel(x, 230 + y), 450, 70, (300, 455), 1, alt,
              tolerance=1, step=3)

    # A second trigger while selecting is refused, not queued.
    t.begin_capture()
    again = t.cli("capture")
    t.equal(again.returncode, 4, "a second capture while selecting reports busy")
    t.equal(t.cli("cancel").returncode, 0, "cancel command")
    t.wait_stage("idle")
    t.equal(len(t.pins()), 3, "cancelling creates nothing")
    t.check(all(p["shown"] for p in t.pins()), "pins are back after cancelling")


def scenario_toggle_and_undo(t):
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    t.wait_pins(1)
    t.begin_capture()
    t.input.drag(100, 100, 300, 250)
    t.wait_pins(2)
    t.start_pattern(alternative=True)

    t.cli("toggle")
    time.sleep(0.5)
    t.check(all(p["hidden"] and not p["shown"] for p in t.pins()), "toggle hides every pin")
    t.screen_shows("hidden pins are really gone from the second screen", S1, 1, alt)
    t.screen_shows("hidden pins are really gone from the first screen", S0, 0, alt)

    # A pin made while the others are hidden is visible and does not join the hidden group.
    t.begin_capture()
    t.input.drag(700, 500, 900, 650)
    pins = t.wait_pins(3)
    t.equal([p["shown"] for p in pins], [False, False, True], "new pin is visible, hidden ones stay hidden")
    t.cli("toggle")
    time.sleep(0.5)
    pins = t.pins()
    t.check(all(p["shown"] and not p["hidden"] for p in pins), "next toggle restores the hidden pins and hides nothing")
    t.screen_shows("restored pin is on screen again", S1, 1, normal, rect=(153, 153, 444, 294))

    before = t.pins()[0]
    t.equal(t.cli("close", "1").returncode, 0, "close command")
    t.equal(len(t.wait_pins(2)), 2, "one pin fewer")
    t.equal(t.state()["closed"], 1, "the closed pin can be brought back")
    t.equal(t.cli("undo-close").returncode, 0, "undo-close command")
    pins = t.wait_pins(3)
    back = [p for p in pins if p["id"] == before["id"]]
    t.check(len(back) == 1 and all(back[0][k] == before[k] for k in ("screen", "x", "y", "width", "height", "imageWidth")),
            "the pin returns with its image, screen, position and size")
    t.equal(t.cli("undo-close").returncode, 1, "nothing more to bring back")


def scenario_pin_interaction(t):
    import fakeinput
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pin = t.wait_pins(1)[0]
    t.start_pattern(alternative=True)

    # Drag by (+120, +60) logical units.
    t.input.drag(S1_X + 250, 200, S1_X + 370, 260, steps=12, pause=0.03)
    time.sleep(0.4)
    moved = t.pins()[0]
    t.check(abs(moved["x"] - 220) <= 1 and abs(moved["y"] - 160) <= 1, "dragging moves the pin (%d,%d)" % (moved["x"], moved["y"]))
    t.screen_shows("the pin is drawn at its new place", S1, 1, alt, rect=(153, 153, 170, 80))
    px, py = round(moved["x"] * 1.5), round(moved["y"] * 1.5)
    import kwinshot
    shot = kwinshot.screen(S1)
    # The picture travelled with the pin: pixel (i, j) of the pin still shows source pixel (150 + i, 150 + j).
    buttons = lambda x, y: x > 350 and y < 40  # noqa: E731 - the hover buttons in the pin's corner
    t.pattern("the picture moved with the pin", lambda x, y: shot.rgb(px + 6 + x, py + 6 + y), 430, 280, (156, 156), 1, normal,
              skip=buttons)

    # Wheel zoom keeps the point under the pointer in place.
    cx, cy = S1_X + moved["x"] + 150, moved["y"] + 100  # pin centre
    t.input.move(cx, cy)
    time.sleep(0.2)
    t.input.scroll(-1)
    time.sleep(0.4)
    zoomed = t.pins()[0]
    t.check(abs(zoomed["zoom"] - 1.1) < 1e-6, "one wheel notch zooms by about 10%% (%.3f)" % zoomed["zoom"])
    t.equal((zoomed["width"], zoomed["height"]), (330, 220), "window size follows the zoom")
    t.equal((zoomed["imageWidth"], zoomed["imageHeight"]), (450, 300), "the image itself is untouched")
    t.check(abs(zoomed["x"] + 165 - (moved["x"] + 150)) <= 1 and abs(zoomed["y"] + 110 - (moved["y"] + 100)) <= 1,
            "the point under the pointer stays put (%d,%d -> %d,%d)" % (moved["x"], moved["y"], zoomed["x"], zoomed["y"]))
    t.input.scroll(-1)  # a second notch without moving the pointer
    time.sleep(0.4)
    again = t.pins()[0]
    t.equal((again["width"], again["height"]), (363, 242), "second notch")
    t.check(abs(again["x"] + 181.5 - (moved["x"] + 150)) <= 1.5 and abs(again["y"] + 121 - (moved["y"] + 100)) <= 1.5,
            "the same point is still under the resting pointer (%d,%d)" % (again["x"], again["y"]))
    t.input.click(cx, cy)  # focus
    t.input.tap(fakeinput.KEY_0, modifiers=(fakeinput.KEY_LEFTCTRL,))
    time.sleep(0.4)
    t.check(abs(t.pins()[0]["zoom"] - 1.0) < 1e-6, "Ctrl+0 resets the zoom")

    # Shift + wheel changes the opacity only.
    t.input.key(fakeinput.KEY_LEFTSHIFT, True)
    t.input.scroll(1)
    t.input.scroll(1)
    t.input.key(fakeinput.KEY_LEFTSHIFT, False)
    time.sleep(0.3)
    faded = t.pins()[0]
    t.check(abs(faded["opacity"] - 0.9) < 1e-6 and abs(faded["zoom"] - 1.0) < 1e-6, "Shift+wheel lowers the opacity (%.2f)" % faded["opacity"])

    # Double click collapses around the clicked point, double click again expands.
    current = t.pins()[0]
    t.input.click(S1_X + current["x"] + 200, current["y"] + 90, count=2)
    time.sleep(0.5)
    small = t.pins()[0]
    t.check(small["compact"], "double click collapses the pin")
    t.equal((small["width"], small["height"]), (160, 80), "collapsed size")
    t.equal((small["x"], small["y"]), (current["x"] + 120, current["y"] + 50), "collapses around the clicked point")
    t.input.click(S1_X + small["x"] + 80, small["y"] + 40, count=2)
    time.sleep(0.5)
    big = t.pins()[0]
    t.check(not big["compact"], "double click expands again")
    t.equal((big["x"], big["y"], big["width"], big["height"]), (current["x"], current["y"], 300, 200), "expands to where it was")

    # Dragging onto the other screen moves the pin there.
    t.input.drag(S1_X + big["x"] + 30, big["y"] + 100, S1_X - 300, big["y"] + 100, steps=20, pause=0.03)
    time.sleep(0.8)
    other = t.pins()[0]
    t.equal(other["screen"], S0, "dragged onto the first screen")
    t.check(other["shown"], "and is visible there")
    t.equal((other["imageWidth"], other["imageHeight"]), (450, 300), "same image after changing screens")

    # Esc closes the focused pin.
    t.input.click(other["x"] + 20, other["y"] + 20)
    t.input.tap(fakeinput.KEY_ESC)
    t.equal(len(t.wait_pins(0)), 0, "Esc closes the focused pin")
    t.equal(t.state()["closed"], 1, "and it can still be brought back")


def scenario_drag_far(t):
    """A pin follows the pointer however fast it moves, to every edge and across screens in one go."""
    import fakeinput
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    t.wait_pins(1)
    t.start_pattern(alternative=True)
    release = lambda: (t.input.button(fakeinput.BTN_LEFT, False), time.sleep(0.5))  # noqa: E731
    grab = (150, 100)

    def pin_drawn_at(label, x, y, width=290, height=190):
        # On the scale-1.0 screen the 450x300 picture is drawn at 300x200: 1.5 source pixels per pixel.
        import kwinshot
        shot = kwinshot.screen(S0)
        t.pattern(label, lambda i, j: shot.rgb(x + 5 + i, y + 5 + j), width, height, (105, 105), 1, normal,
                  scale=1 / 1.5, margin=6, tolerance=4, skip=lambda i, j: i > 230 and j < 35)

    # From the second screen far into the first, in one quick movement.
    t.input.carry(S1_X + 100 + grab[0], 100 + grab[1], 400, 600)
    time.sleep(0.5)
    pin_drawn_at("while the button is down the picture is under the pointer, on the other screen", 250, 500)
    t.screen_shows("and no copy is left on the screen it came from", S1, 1, alt)
    release()
    pin = t.pins()[0]
    t.equal((pin["screen"], pin["x"], pin["y"]), (S0, 250, 500), "dropped where the pointer is, one drag for both screens")
    pin_drawn_at("the pin is drawn there", 250, 500)
    t.screen_shows("the rest of the screen is clean", S0, 0, alt, rect=(560, 0, 720, 800))

    # The wheel right after the drop, without moving the pointer.
    t.input.scroll(-1)
    time.sleep(0.4)
    zoomed = t.pins()[0]
    t.check(abs(zoomed["zoom"] - 1.1) < 1e-6 and abs(zoomed["x"] - 235) <= 1 and abs(zoomed["y"] - 490) <= 1,
            "the wheel works on the pin at once and keeps the point under the pointer (%d,%d)" % (zoomed["x"], zoomed["y"]))
    t.input.scroll(1)
    time.sleep(0.4)

    # Every outer edge, each in one flick from the middle.
    for name, x, y in (("left", 1, 400), ("top", 640, 1), ("bottom", 640, 798), ("bottom left", 1, 798)):
        at = t.pins()[0]
        t.input.carry(at["x"] + grab[0], at["y"] + grab[1], x, y)
        release()
        at = t.pins()[0]
        t.equal((at["screen"], at["x"], at["y"]), (S0, x - grab[0], y - grab[1]), "%s edge reached in one flick" % name)
        t.input.carry(x, y, 640, 400, steps=15, pause=0.01)
        release()
    at = t.pins()[0]
    t.equal((at["x"], at["y"]), (490, 300), "and back to the middle")

    # Across to the other screen and to its far corner.
    t.input.carry(640, 400, S1_X + 850, 530)
    release()
    at = t.pins()[0]
    t.equal((at["screen"], at["x"], at["y"]), (S1, 700, 430), "far corner of the second screen in one flick")
    t.input.carry(S1_X + 850, 530, 640, 400)
    release()

    # Interrupted: hidden, or a capture begins, while the pin is in the hand.
    t.input.carry(640, 400, 500, 350)
    time.sleep(0.2)
    t.cli("toggle")
    time.sleep(0.4)
    t.screen_shows("hiding all pins also hides the one being dragged", S0, 0, alt)
    release()
    t.cli("toggle")
    time.sleep(0.5)
    at = t.pins()[0]
    t.equal((at["screen"], at["x"], at["y"]), (S0, 350, 250), "it was put down where it was")
    pin_drawn_at("and comes back there", 350, 250)
    t.input.carry(500, 350, 600, 400)
    time.sleep(0.2)
    t.equal(t.cli("capture").returncode, 0, "capture while dragging")
    t.wait_stage("selecting")
    time.sleep(0.4)
    t.screen_shows("the pin in the hand is not in the captured picture", S0, 0, alt, rect=(100, 120, 800, 370), veil=True,
                   skip=lambda x, y: abs(x - 500) < 190 and abs(y - 280) < 190)
    t.input.button(fakeinput.BTN_LEFT, False)
    t.cli("cancel")
    t.wait_stage("idle")
    time.sleep(0.3)
    at = t.pins()[0]
    t.check(at["shown"] and (at["x"], at["y"]) == (450, 300), "afterwards it is where it was put down (%d,%d)" % (at["x"], at["y"]))


def scenario_closed_by_desktop(t):
    """Alt+F4, a task bar or a window list closes windows of the program behind its back."""
    index = os.path.join(t.home, ".local/share/pindesk/pindesk/session/v1/index.json")
    saved = lambda: len(json.load(open(index))["pins"])  # noqa: E731
    t.begin_capture()
    t.input.drag(100, 100, 400, 300)
    t.wait_pins(1)
    t.wait(lambda: os.path.exists(index) and saved() == 1, "the session to be saved")

    # The selection windows.
    t.begin_capture()
    t.equal(sum(w["full"] for w in t.windows("if (full) w.closeWindow();")), 2, "two selection windows, both closed by the desktop")
    t.wait_stage("idle", 3)
    time.sleep(0.4)
    t.check(t.pins()[0]["shown"], "the capture ended and the pin hidden for it is back")
    t.begin_capture()
    t.check(True, "a new capture can start right away")
    t.cli("cancel")
    t.wait_stage("idle")
    time.sleep(0.4)

    # A pin.
    t.windows("if (!full) w.closeWindow();")
    t.wait(lambda: not t.pins(), "the pin to be closed", 4)
    t.equal(t.state()["closed"], 1, "a pin closed by the desktop can be brought back like any other")
    time.sleep(1.2)
    t.equal(saved(), 1, "the saved session still has it: the desktop closes windows like this at logout, too")
    t.equal(t.cli("undo-close").returncode, 0, "undo-close")
    pin = t.wait_pins(1)[0]
    t.check(pin["shown"], "it is shown again")
    time.sleep(0.8)
    if t.doctor()["pinWindows"]["canPosition"]:
        t.input.move(250, 200)
        time.sleep(0.2)
        t.input.scroll(-1)
        time.sleep(0.5)
        pin = t.pins()[0]
        shown = [w for w in t.windows() if not w["full"]][0]
        t.check(abs(shown["x"] - pin["x"]) <= 1 and abs(shown["y"] - pin["y"]) <= 1 and pin["x"] < 100,
                "and it is where the program thinks it is, also after a zoom (%d,%d)" % (pin["x"], pin["y"]))

    # A command closes the pin while its menu is open.
    import fakeinput
    where = [w for w in t.windows() if not w["full"]][0]
    t.input.click(where["x"] + 60, where["y"] + 60, fakeinput.BTN_RIGHT)
    time.sleep(0.6)
    t.equal(sum(w["popup"] for w in t.windows()), 1, "the menu is open")
    t.equal(t.cli("close", "1").returncode, 0, "the pin is closed by a command meanwhile")
    time.sleep(0.6)
    t.equal((len(t.pins()), len(t.windows())), (0, 0), "pin and menu are gone, the program is not")
    t.stop_app()
    t.equal(saved(), 0, "ending the program saves the present state")


def scenario_screens_change(t):
    """Screens change size, disappear and come back. A pin returns to where the user left it."""
    import kwinshot

    def visible_part(screen):
        with_pins = kwinshot.screen(screen)
        t.cli("toggle")
        time.sleep(0.6)
        without = kwinshot.screen(screen)
        t.cli("toggle")
        time.sleep(0.6)
        rows = [y for y in range(with_pins.height)
                if with_pins.data[y * with_pins.stride:(y + 1) * with_pins.stride] != without.data[y * without.stride:(y + 1) * without.stride]]
        if not rows:
            return (0, 0)
        columns = [x for x in range(with_pins.width) if any(with_pins.rgb(x, y) != without.rgb(x, y) for y in rows[::7])]
        return (max(columns) - min(columns) + 1 if columns else 0, rows[-1] - rows[0] + 1)

    place = lambda p: (p["screen"], p["x"], p["y"])  # noqa: E731
    index = os.path.join(t.home, ".local/share/pindesk/pindesk/session/v1/index.json")
    try:
        # A pin near the far corner of each screen.
        t.begin_capture()
        t.input.drag(S1_X + 600, 350, S1_X + 820, 500)
        t.wait_pins(1)
        t.input.move(640, 300)  # the lower part of the first screen cannot be entered from the lower second one
        t.begin_capture()
        t.input.drag(1000, 620, 1240, 780)
        before = [place(p) for p in t.wait_pins(2)]
        t.equal(before[1], (S0, 1000, 620), "second pin")

        t.layout("output.1.scale.2")
        first = t.pins()[1]
        t.check(first["screen"] == S0 and first["x"] + first["width"] <= 640 and first["y"] + first["height"] <= 400
                and first["x"] > 300 and first["y"] > 150,
                "the first screen now has 640x400 units: the pin moved along and is entirely on it (%d,%d)" % (first["x"], first["y"]))
        t.equal(visible_part(S0), (480, 320), "and it can be seen in full (device pixels)")
        picture = os.path.join(t.home, "probe.ppm")
        with open(picture, "wb") as f:
            f.write(b"P6\n200 100\n255\n" + bytes([200, 60, 60]) * 20000)
        t.cli("pin", picture)
        opened = t.wait_pins(3)[2]
        t.equal((opened["screen"], opened["width"]), (S0, 100), "a picture opened there now uses the present scale")
        t.cli("close", "3")
        t.wait_pins(2)
        t.layout("output.1.scale.1")
        t.equal(place(t.pins()[1]), before[1], "the old scale brings the pin back to its old place")

        t.layout("output.2.disable")
        pins = t.pins()
        t.equal([p["screen"] for p in pins], [S0, S0], "a screen is gone: its pin moved to the other one")
        t.check(all(p["shown"] for p in pins) and visible_part(S0)[0] > 0, "and is shown there")
        time.sleep(0.8)
        t.equal([p["screen"] for p in json.load(open(index))["pins"]], [S1, S0], "the saved session remembers where it belongs")
        t.layout("output.2.enable", "output.2.scale.1.5", "output.2.position.%d,0" % S1_X)
        t.equal([place(p) for p in t.pins()], before, "the screen is back and so is its pin")
        t.check(visible_part(S1)[0] > 200, "it is shown there again")

        # Moved by hand while its screen is away: that is its place from then on.
        t.layout("output.2.disable")
        pin = t.pins()[0]
        t.input.drag(pin["x"] + 30, pin["y"] + 60, 200, 200, steps=10)
        time.sleep(0.4)
        t.layout("output.2.enable", "output.2.scale.1.5", "output.2.position.%d,0" % S1_X)
        t.equal(place(t.pins()[0]), (S0, 170, 140), "a pin moved by hand in the meantime stays where it was put")

        # In the middle of a selection.
        t.begin_capture()
        t.layout("output.1.scale.1.25")
        t.equal(t.state()["stage"], "idle", "a change of the screens ends a running selection")
        t.check(all(p["shown"] for p in t.pins()), "and the pins are back")
    finally:
        t.layout("output.1.enable", "output.1.scale.1", "output.2.enable", "output.2.scale.1.5", "output.2.position.%d,0" % S1_X)


def scenario_manage_window(t):
    """The manage window: one hidden pin is shown again, and dialogs are not covered by pins."""
    import fakeinput
    for x in (100, 700):
        t.begin_capture()
        t.input.drag(x, 100, x + 300, 300)
        t.wait_pins(1 if x == 100 else 2)
    t.cli("toggle")
    t.wait(lambda: all(p["hidden"] for p in t.pins()), "the pins to be hidden")
    t.cli("manage")
    time.sleep(1.2)
    panel = [w for w in t.windows() if "贴图管理" in w["caption"]][0]
    item = (panel["clientX"] + 85, panel["clientY"] + 105)
    t.input.click(*item, count=2)
    time.sleep(0.6)
    t.equal([p["hidden"] for p in t.pins()], [False, True], "a double click on a hidden pin shows this one and no other")
    t.check(t.pins()[0]["shown"], "it is on the screen")

    # Save the pin with the keyboard, with the pin right where the dialog appears.
    t.cli("toggle")
    time.sleep(0.4)
    t.input.drag(250, 200, 640, 400, steps=10)
    t.input.click(640, 400)
    time.sleep(0.3)
    t.input.tap(fakeinput.KEY_S, modifiers=(fakeinput.KEY_LEFTCTRL,))
    dialog = t.wait(lambda: [w for w in t.windows() if w["caption"] and "贴图管理" not in w["caption"]], "the save dialog", 10)[0]
    time.sleep(1.0)
    t.check(not any(p["shown"] for p in t.pins()), "while the save dialog is open the pins step aside")
    refused = t.cli("capture")
    t.check(refused.returncode != 0 and "对话框" in refused.stderr, "no capture can start behind it: %s" % refused.stderr.strip())
    # A click where the pin was belongs to the dialog; the invisible pin must not catch it.
    t.input.click(640, 400)
    t.input.tap(fakeinput.KEY_ESC)
    t.wait(lambda: not [w for w in t.windows() if w["caption"] == dialog["caption"]], "Esc to reach the dialog", 5)
    t.check(all(p["shown"] for p in t.pins()), "the pins are back when it is closed")
    t.equal(t.cli("capture").returncode, 0, "after the dialog a capture can start again")
    t.wait_stage("selecting")
    t.cli("cancel")


def scenario_manage_window_front(t):
    """While the manage window is used, the pins on its screen do not cover it."""
    import fakeinput
    photo = os.path.join(t.home, "large.ppm")
    with open(photo, "wb") as f:
        f.write(b"P6\n1280 800\n255\n" + bytes((25, 177, 71)) * (1280 * 800))
    t.input.move(550, 300)
    t.cli("pin", photo)
    t.wait_pins(1)
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    t.wait_pins(2)
    large, other = [p["id"] for p in sorted(t.pins(), key=lambda p: p["screen"])]
    shown = lambda: {p["id"] for p in t.pins() if p["shown"]}  # noqa: E731
    both = {large, other}
    t.equal(sorted(p["screen"] for p in t.pins()), [S0, S1], "a large pin on the first screen, another one on the second")
    t.check(shown() == both, "both are shown")
    panels = lambda: [w for w in t.windows() if "贴图管理" in w["caption"]]  # noqa: E731

    t.input.move(300, 700)
    t.cli("manage")
    t.wait(lambda: shown() == {other}, "the pin on the screen of the manage window to step aside", 4)
    panel = panels()[0]
    t.equal(panel["screen"], S0, "only the pin on the screen of the manage window steps aside")
    t.check(not any(p["hidden"] for p in t.pins()), "it is not marked as hidden by the user")
    capture = (panel["clientX"] + 48, panel["clientY"] + 24)
    item = (panel["clientX"] + 85, panel["clientY"] + 105)
    t.check(kwinshot_rgb(S0, *capture) != (25, 177, 71), "the manage window is what one sees there")

    # A double click shows the one that was asked for; working on in the window puts it aside again.
    t.input.click(*item, count=2)
    t.wait(lambda: shown() == both, "the pin asked for by a double click", 3)
    t.equal(kwinshot_rgb(S0, *capture), (25, 177, 71), "a double click in the list shows the pin")
    t.cli("manage")
    t.wait(lambda: shown() == {other}, "the pin to step aside again", 3)

    # Its buttons work, and after the capture everything is as before.
    t.input.click(*capture)
    t.wait_stage("selecting", 5)
    t.check(True, "the capture button can be clicked")
    t.cli("cancel")
    t.wait_stage("idle")
    time.sleep(1.2)
    t.check(shown() == both, "after a capture all pins are back, although the manage window is open again")
    # KWin chooses the screen of a window that appears anew. Put it back to where it was.
    move = lambda x, y: t.windows('if (String(w.caption).includes("贴图管理")) w.frameGeometry = '  # noqa: E731
                                  '{x: %d, y: %d, width: w.frameGeometry.width, height: w.frameGeometry.height};' % (x, y))
    move(panel["x"], panel["y"])
    time.sleep(0.5)
    t.cli("manage")
    t.wait(lambda: shown() == {other}, "stepping aside once more", 3)

    # A pin on the other screen is closed: the desktop may hand the focus to the manage window.
    # The user has not turned to it, so nothing else moves.
    t.input.click(S1_X + 250, 200)
    t.wait(lambda: shown() == both, "all pins, the manage window was left", 3)
    t.input.tap(fakeinput.KEY_ESC)
    t.wait(lambda: len(t.pins()) == 1, "the pin to be closed", 3)
    time.sleep(0.8)
    t.check(shown() == {large}, "closing a pin does not take the others away")
    t.cli("undo-close")
    t.wait_pins(2)
    t.check(shown() == both, "and it can be brought back")
    t.cli("manage")
    if not [w for w in panels() if w["active"]]:
        t.input.click(S1_X + 700, 500)
        t.cli("manage")
    t.wait(lambda: shown() == {other}, "stepping aside again", 3)

    # Its own dialogs: everything steps aside, and afterwards only the pins it would cover.
    before = len(t.windows())
    t.input.click(*item)
    t.input.click(panel["clientX"] + 141, panel["y"] + panel["height"] - 119)
    t.wait(lambda: len(t.windows()) > before, "the save dialog", 6)
    t.wait(lambda: shown() == set(), "all pins to step aside", 3)
    t.check(True, "no pin is above the dialog")
    t.input.tap(fakeinput.KEY_ESC)
    t.wait(lambda: len(t.windows()) == before, "the dialog to close", 5)
    time.sleep(0.8)
    t.check(shown() == {other}, "after it the manage window is still free")

    # On the other screen it frees the other screen.
    move(S1_X + 20, 60)
    t.wait(lambda: shown() == {large}, "the pins to change over with the window", 4)
    t.check(True, "moved to the other screen it frees that one instead")

    # A pin carried onto its screen stays visible.
    pin = [p for p in t.pins() if p["id"] == large][0]
    t.input.carry(900, 600, S1_X + 500, 300, steps=20, pause=0.01)
    t.input.button(fakeinput.BTN_LEFT, False)
    t.wait(lambda: all(p["screen"] == S1 for p in t.pins()), "the pin to arrive on the other screen", 4)
    time.sleep(0.6)
    t.check(large in shown(), "a pin that was just carried there is not taken away")

    # Leaving the window, whichever way, brings everything back.
    t.cli("manage")
    t.wait(lambda: shown() == set(), "both pins to step aside, they are on one screen now", 4)
    t.input.tap(fakeinput.KEY_ESC)
    t.wait(lambda: shown() == both, "all pins to come back", 3)
    t.check(not panels(), "Esc closes the window and all pins are back")
    t.check(not any(p["hidden"] for p in t.pins()), "still none is marked as hidden")


def kwinshot_rgb(screen, x, y):
    import kwinshot
    return kwinshot.screen(screen).rgb(int(x), int(y))


def scenario_manage_window_front_plain(t):
    """The same with ordinary windows, which the desktop puts where it likes."""
    import fakeinput
    t.begin_capture()
    t.input.drag(100, 100, 400, 300)
    t.wait_pins(1)
    place = [(w["x"], w["y"]) for w in t.windows()]
    t.cli("manage")
    t.wait(lambda: not t.pins()[0]["shown"], "the pin to step aside", 4)
    t.input.tap(fakeinput.KEY_ESC)
    t.wait(lambda: t.pins()[0]["shown"], "the pin to come back", 4)
    t.equal([(w["x"], w["y"]) for w in t.windows()], place, "the pin steps aside and comes back without moving")


def scenario_translucent_drop(t):
    """Dropped on another screen, a half transparent pin never looks darker than it is, nor vanishes."""
    import fakeinput
    import kwinshot
    photo = os.path.join(t.home, "solid.ppm")
    with open(photo, "wb") as f:
        f.write(b"P6\n300 200\n255\n" + bytes((200, 200, 200)) * (300 * 200))
    t.input.move(550, 300)
    t.cli("pin", photo)
    pin = t.wait_pins(1)[0]
    t.input.move(pin["x"] + 150, pin["y"] + 100)
    time.sleep(0.2)
    t.input.key(fakeinput.KEY_LEFTSHIFT, True)
    for _ in range(10):
        t.input.scroll(1)
        time.sleep(0.03)
    t.input.key(fakeinput.KEY_LEFTSHIFT, False)
    time.sleep(0.4)
    t.check(abs(t.pins()[0]["opacity"] - 0.5) < 1e-6, "the pin is half transparent")
    for target, start, end in ((S1, (pin["x"] + 150, pin["y"] + 100), (400, 260)), (S0, (400, 260), (500, 260))):
        from_x, to_x = (0, S1_X) if target == S1 else (S1_X, 0)
        t.input.carry(from_x + start[0], start[1], to_x + end[0], end[1], steps=15, pause=0.01)
        time.sleep(0.5)
        held = kwinshot.screen(target).rgb(*end)
        t.input.button(fakeinput.BTN_LEFT, False)
        seen = set()
        until = time.time() + 0.6
        while time.time() < until:
            seen.add(kwinshot.screen(target).rgb(*end))
        t.check(all(abs(a - b) <= 2 for colour in seen for a, b in zip(colour, held)),
                "dropped on %s it looks the same all the time: %s, held %s" % (target, sorted(seen), held))
        t.equal(t.pins()[0]["screen"], target, "it is there")

    # The wheel right after a drop works on the new view at once.
    t.input.carry(500, 260, S1_X + 400, 260, steps=15, pause=0.01)
    time.sleep(0.3)
    t.input.button(fakeinput.BTN_LEFT, False)
    t.wait(lambda: t.pins()[0]["screen"] == S1, "the pin on the other screen", 3)
    t.input.scroll(-1)
    t.wait(lambda: abs(t.pins()[0]["zoom"] - 1.1) < 1e-6, "the wheel to zoom", 3)
    time.sleep(0.4)
    after = kwinshot.screen(S1).rgb(400, 260)
    t.check(abs(after[0] - 141) <= 4, "and it is drawn, once: %s" % (after,))


def scenario_layer_refused(t):
    """The trial at the start succeeds, but no window becomes a layer surface after that."""
    folder = os.path.join(t.home, "refused")
    os.makedirs(folder)
    shutil.copy2(t.app_path, os.path.join(folder, "pindesk"))
    shutil.copy2(os.path.join(t.build, "libpindesk_test_refusing.so"), os.path.join(folder, "libpindesk_layershell.so"))
    t.stop_app()
    usual, t.app_path = t.app_path, os.path.join(folder, "pindesk")
    try:
        t.start_app()
        d = t.doctor()
        t.check(d["pinWindows"]["layerShell"] and not d["notes"], "it starts as usual")
        state = t.begin_capture()
        t.equal(sorted(o["screen"] for o in state["overlays"]), [S0, S1], "one selection window per screen")
        t.check(sum(w["full"] for w in t.windows()) == 2, "each covers its screen")
        t.input.drag(100, 100, 400, 300)
        pin = t.wait_pins(1)[0]
        t.equal((pin["imageWidth"], pin["imageHeight"]), (300, 200), "the selection works")
        t.check(pin["shown"], "the pin is on the screen")
        d = t.doctor()
        t.check(any("层窗口" in note for note in d["notes"]), "the report says what did not work: %s" % d["notes"])
        t.check(not d["pinWindows"]["keepsAbove"], "and no longer promises that pins stay on top")
    finally:
        t.stop_app()
        t.app_path = usual


def scenario_plain_windows(t):
    d = t.doctor()
    t.check(not d["pinWindows"]["layerShell"], "ordinary windows in use")
    state = t.begin_capture()
    overlays = {o["screen"]: o for o in state["overlays"]}
    t.equal(sorted(overlays), [S0, S1], "one selection overlay per screen")
    t.screen_shows("first screen shows only itself while selecting", S0, 0, normal, veil=True, skip=chrome_s0)
    t.screen_shows("second screen shows only itself while selecting", S1, 1, normal, veil=True, skip=chrome_s1)
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pin = t.wait_pins(1)[0]
    t.equal(pin["screen"], S1, "pin belongs to the second screen")
    t.equal((pin["imageWidth"], pin["imageHeight"]), (450, 300), "native pixels")
    width, height, pixel = t.saved(1)
    t.pattern("pin image is the selected area", pixel, width, height, (150, 150), 1, normal, tolerance=1, step=3)

    # The shipped KWin rule keeps such pins above other windows. Ask KWin itself.
    import dbus
    script = os.path.join(t.home, "query.js")
    open(script, "w").write('for (const w of workspace.windowList()) {'
                            ' if (w.caption.indexOf("PinDesk-Pin") === 0)'
                            ' console.info("PINQUERY keepAbove=" + w.keepAbove + " skipTaskbar=" + w.skipTaskbar); }')
    bus = dbus.SessionBus()
    scripting = dbus.Interface(bus.get_object("org.kde.KWin", "/Scripting"), "org.kde.kwin.Scripting")
    number = scripting.loadScript(script)
    dbus.Interface(bus.get_object("org.kde.KWin", "/Scripting/Script%d" % number), "org.kde.kwin.Script").run()
    time.sleep(0.5)
    log = open(os.path.join(t.home, "kwin.log"), errors="replace").read()
    t.check("PINQUERY keepAbove=true skipTaskbar=true" in log, "KWin applied the shipped rule to the pin: %s"
            % ([line for line in log.splitlines() if "PINQUERY" in line] or "no answer"))


def scenario_portal_split(t):
    """The system returns one picture of the whole desktop: it is cut per screen, never shown whole."""
    state = t.begin_capture()
    overlays = {o["screen"]: o for o in state["overlays"]}
    t.equal(sorted(overlays), [S0, S1], "one selection overlay per screen")
    t.equal((overlays[S0]["frameWidth"], overlays[S0]["frameHeight"]), (1920, 1200), "first screen's part of the picture")
    t.check(abs(overlays[S1]["frameWidth"] - 1280) <= 1 and abs(overlays[S1]["frameHeight"] - 800) <= 1,
            "second screen's part of the picture (%dx%d)" % (overlays[S1]["frameWidth"], overlays[S1]["frameHeight"]))
    t.screen_shows("first screen shows only itself while selecting", S0, 0, normal, veil=True, margin=5, skip=chrome_s0)
    t.screen_shows("second screen shows only itself while selecting", S1, 1, normal, veil=True, margin=5, skip=chrome_s1)
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pin = t.wait_pins(1)[0]
    t.equal(pin["screen"], S1, "pin on the second screen")
    t.check(abs(pin["x"] - 100) <= 1 and abs(pin["y"] - 100) <= 1, "at the selected place (%d,%d)" % (pin["x"], pin["y"]))
    t.check(abs(pin["imageWidth"] - 450) <= 1 and abs(pin["imageHeight"] - 300) <= 1, "about native pixels")
    width, height, pixel = t.saved(1)
    t.pattern("pin image is the selected area", pixel, width, height, (150, 150), 1, normal, margin=5)

    t.begin_capture()
    t.input.drag(200, 150, 500, 350)
    pins = t.wait_pins(2)
    t.equal(pins[1]["screen"], S0, "pin on the first screen")
    t.equal((pins[1]["x"], pins[1]["y"], pins[1]["width"], pins[1]["height"]), (200, 150, 300, 200), "position and size")
    width, height, pixel = t.saved(2)
    t.equal((width, height), (450, 300), "this picture was rendered at the larger scale")
    t.pattern("pin image is the selected area", pixel, width, height, (300, 225), 0, normal, scale=1.5, margin=5)
    t.check("portal" in t.doctor()["lastCaptureBackend"].lower() or "门户" in t.doctor()["lastCaptureBackend"],
            "reports the portal as the method used (%s)" % t.doctor()["lastCaptureBackend"])
    pictures = os.path.join(t.home, "Pictures")
    left = os.listdir(pictures) if os.path.isdir(pictures) else []
    t.equal(left, [], "the system's temporary screenshot files were removed")


def scenario_portal_ambiguous(t):
    """The system returns a picture of one screen, and both screens have that pixel size: the
    program must not guess which screen it is. No overlay; the system's own selection is used."""
    t.equal(t.cli("capture").returncode, 0, "capture accepted")
    seen = set()
    deadline = time.time() + 10
    while time.time() < deadline:
        state = t.state()
        seen.add((state["stage"], len(state["overlays"])))
        if state["stage"] == "idle" and state["pins"]:
            break
        time.sleep(0.05)
    t.check(all(count == 0 for _, count in seen), "no overlay was shown on a guessed screen (%s)" % sorted(seen))
    pins = t.wait_pins(1)
    t.equal((pins[0]["imageWidth"], pins[0]["imageHeight"]), (1280, 800), "what the system returned is pinned as it is")
    t.screen_shows("nothing was drawn over the first screen meanwhile", S0, 0, normal,
                   skip=lambda x, y: not (x < 100 and y < 100)) if pins[0]["screen"] != S0 else None


def scenario_portal_unknown(t):
    """A picture that fits no screen: no guessing and no squeezed preview; the system's own
    region selection is used and its result pinned."""
    result = t.cli("capture")
    t.equal(result.returncode, 0, "capture accepted")
    seen = set()
    deadline = time.time() + 10
    while time.time() < deadline:
        state = t.state()
        seen.add((state["stage"], len(state["overlays"])))
        if state["stage"] == "idle" and state["pins"]:
            break
        time.sleep(0.05)
    t.check(all(count == 0 for _, count in seen), "no overlay was ever shown (%s)" % sorted(seen))
    pins = t.wait_pins(1)
    t.equal((pins[0]["imageWidth"], pins[0]["imageHeight"]), (300, 200), "the region the system returned is pinned")
    t.check(pins[0]["shown"], "and it is visible")


def scenario_portal_files(t):
    """The portal hands over its picture as a file. Only one it made for this request is removed."""
    import kwinshot
    pictures = os.path.join(t.home, "Pictures")
    mode = os.path.join(t.home, "mock-portal-mode")
    os.makedirs(pictures, exist_ok=True)
    own = os.path.join(pictures, "my-own-picture.png")
    with open(own, "wb") as f:
        f.write(kwinshot.workspace().png())
    time.sleep(0.1)
    content = open(own, "rb").read()

    t.begin_capture()
    t.equal(os.listdir(pictures), ["my-own-picture.png"], "the picture made for the request is removed")
    t.cli("cancel")
    t.wait_stage("idle")
    for kind, what in (("old", "a picture from before the request"), ("link", "a link to such a picture")):
        open(mode, "w").write(kind)
        t.begin_capture()
        t.equal(len(t.state()["overlays"]), 2, "%s can be captured from" % what)
        t.check(os.path.exists(own) and open(own, "rb").read() == content, "and stays where it is")
        t.cli("cancel")
        t.wait_stage("idle")
    t.equal(len(os.listdir(pictures)), 2, "the link was not removed either")

    open(mode, "w").write("garbage")
    before = set(os.listdir(pictures))
    t.cli("capture")
    left = t.wait(lambda: set(os.listdir(pictures)) - before, "the portal to answer")
    t.wait_stage("idle")
    time.sleep(0.5)
    t.check(all(os.path.exists(os.path.join(pictures, name)) for name in left), "a file that cannot be read is not removed")
    t.equal(len(t.pins()), 0, "and nothing was pinned")


def scenario_session_restore(t):
    t.begin_capture()
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    t.wait_pins(1)
    t.begin_capture()
    t.input.drag(200, 150, 500, 350)
    before = t.wait_pins(2)
    t.cli("toggle")
    t.stop_app()
    index = os.path.join(t.home, ".local/share/pindesk/pindesk/session/v1/index.json")
    t.check(os.path.exists(index), "session written on quit")
    t.start_app()
    after = t.pins()
    t.equal(len(after), 2, "pins restored")
    same = all(a[k] == b[k] for a, b in zip(after, before)
               for k in ("id", "screen", "x", "y", "width", "height", "imageWidth", "imageHeight"))
    t.check(same, "same images, screens, positions and sizes")
    t.check(all(p["hidden"] for p in after), "hidden pins stay hidden after a restart")
    width, height, pixel = t.saved(1)
    t.pattern("restored image is intact", pixel, width, height, (150, 150), 1, normal, tolerance=1, step=3)
    t.equal(t.cli("clear-session").returncode, 0, "clear-session command")
    t.check(not os.path.exists(index), "session files removed")
    t.equal(len(t.pins()), 2, "pins on the desktop are not affected by clearing")
    t.cli("toggle")  # a change that would normally be saved
    time.sleep(1.0)
    t.stop_app()
    t.check(not os.path.exists(index), "and they are not written back by later changes or by quitting")


def scenario_files(t):
    t.begin_capture()
    t.input.drag(200, 150, 500, 350)
    t.wait_pins(1)
    path = os.path.join(t.home, "exported.png")
    t.equal(t.cli("save", "1", path).returncode, 0, "save as PNG")
    t.check(os.path.getsize(path) > 100 and open(path, "rb").read(4) == b"\x89PNG", "a PNG file was written")
    t.equal(t.cli("pin", path).returncode, 0, "pin an image file")
    pins = t.wait_pins(2)
    t.equal((pins[1]["imageWidth"], pins[1]["imageHeight"]), (300, 200), "the file's pixels")
    t.check(pins[1]["shown"], "the pin from the file is visible")
    width, height, pixel = t.saved(2)
    t.pattern("the picture survived the round trip through the file", pixel, width, height, (200, 150), 0, normal,
              tolerance=1, step=3)
    bad = t.cli("pin", os.path.join(t.home, "no-such-file.png"))
    t.equal(bad.returncode, 1, "a missing file is reported")
    t.equal(t.cli("save", "9", path).returncode, 1, "saving a pin that does not exist is reported")
    t.check("300×200" in t.cli("list").stdout, "plain list output: %s" % t.cli("list").stdout.splitlines()[0])
    t.equal(t.cli("manage").returncode, 0, "manage command")
    time.sleep(0.5)
    t.equal(t.cli("close", "all").returncode, 0, "close all")
    t.equal(len(t.wait_pins(0)), 0, "no pins left")
    t.equal(t.state()["closed"], 2, "both can be brought back")
    second = subprocess.run([t.app_path], capture_output=True, text=True, timeout=20)
    t.equal(second.returncode, 0, "a second start hands over to the running one: %s" % second.stdout.strip())
    t.equal(t.cli("bogus").returncode, 2, "unknown command is a usage error")


def scenario_not_authorised(t):
    """KWin's permission check is on and the program has no launcher entry yet."""
    t.begin_capture()
    d = t.doctor()
    t.equal(d["kwinAuthorized"], "no", "KWin refused the direct capture")
    t.check("portal" in d["lastCaptureBackend"].lower() or "门户" in d["lastCaptureBackend"],
            "fell back to the portal (%s)" % d["lastCaptureBackend"])
    t.equal(len(t.state()["overlays"]), 2, "still one overlay per screen")
    t.cli("cancel")
    t.wait_stage("idle")

    result = t.cli("install-desktop")
    t.equal(result.returncode, 0, "install-desktop: %s" % (result.stdout.strip() or result.stderr.strip()))
    t.stop_app()
    t.start_app()
    state = t.begin_capture()
    d = t.doctor()
    t.equal(d["kwinAuthorized"], "yes", "after install-desktop KWin allows the direct capture")
    t.check(all(o["exact"] for o in state["overlays"]) and len(state["overlays"]) == 2, "exact frames for both screens")
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pin = t.wait_pins(1)[0]
    t.equal((pin["screen"], pin["imageWidth"], pin["imageHeight"]), (S1, 450, 300), "pin from the second screen")
    result = t.cli("uninstall-desktop")
    t.equal(result.returncode, 0, "uninstall-desktop")


ENTRY = ".local/share/applications/io.github.pindesk.desktop"
AUTOSTART = ".config/autostart/io.github.pindesk.desktop"
DEFAULT_KEYS = {"capture": "Ctrl+Alt+1", "toggle": "Ctrl+Alt+2", "paste": "Ctrl+Alt+V",
                "capture_copy": "", "undo_close": "", "manage": ""}


def scenario_shortcuts(t):
    """Global shortcuts registered with the desktop, and the one-step install."""
    entry, autostart = os.path.join(t.home, ENTRY), os.path.join(t.home, AUTOSTART)
    d = t.shortcuts_settled()
    t.equal(d["shortcutState"], "unavailable", "without a launcher entry no shortcut is registered")
    t.check("install" in d["shortcuts"], "and the report says what to do")
    m = t.mock_state()
    t.equal((m["sessions"], m["binds"]), ([], []), "the desktop was not asked to bind anything under another name")

    t.begin_capture()
    t.input.drag(200, 150, 500, 350)
    t.wait_pins(1)

    result = t.cli("install")
    t.equal(result.returncode, 0, "install: %s" % (result.stderr.strip() or "ok"))
    t.check(os.path.exists(entry), "launcher entry written")
    t.check(os.path.exists(autostart) and " background" in open(autostart).read(), "start at login set up")
    t.check("Ctrl+Alt+1" in result.stdout and "Ctrl+Alt+2" in result.stdout, "install prints the keys now in effect")
    for line in result.stdout.splitlines():
        print("        | " + line, flush=True)
    t.equal(len(t.pins()), 1, "the running program kept its pin through install")
    d = t.doctor()
    t.equal(d["shortcutState"], "active", "shortcuts registered after install")
    t.equal({b["id"]: b["trigger"] for b in d["shortcutBindings"]}, DEFAULT_KEYS, "default keys")
    t.check(d["autostart"] and d["desktopEntry"] == entry, "the report shows the entry and start at login")
    m = t.mock_state()
    t.equal(m["appIds"], ["io.github.pindesk"], "the desktop knows the program under its own name")
    t.equal(len(m["binds"]), 1, "the desktop was asked to bind once")
    t.equal({b[0]: b[2] for b in m["binds"][0]},
            {"capture": "CTRL+ALT+1", "toggle": "CTRL+ALT+2", "paste": "CTRL+ALT+v", "capture_copy": "", "undo_close": "",
             "manage": ""}, "preferred keys in the portal's notation")
    t.check(all(b[1] for b in m["binds"][0]), "every shortcut has a description")

    # The capture key.
    t.input.move(1180, 700)
    t.equal(t.press("capture"), 1, "the desktop delivers the capture key to one session")
    state = t.wait_stage("selecting")
    time.sleep(0.4)
    t.equal(sorted(o["screen"] for o in state["overlays"]), [S0, S1], "the key starts a capture with one overlay per screen")
    t.press("capture")  # again while selecting: ignored
    t.equal(t.state()["stage"], "selecting", "pressing the key again during a capture changes nothing")
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pins = t.wait_pins(2)
    t.equal((pins[1]["screen"], pins[1]["imageWidth"], pins[1]["imageHeight"]), (S1, 450, 300), "pin from the second screen")

    # A held key repeats on the desktop's side; it must act once.
    for _ in range(8):
        t.mock().Key("toggle", True)
        time.sleep(0.04)
    time.sleep(0.3)
    t.check(all(p["hidden"] for p in t.pins()), "a held show/hide key hides the pins once, however often it repeats")
    t.mock().Key("toggle", False)
    t.press("toggle")
    t.wait(lambda: not any(p["hidden"] for p in t.pins()), "pins to come back")
    t.check(all(p["shown"] for p in t.pins()), "the next press shows them again")

    t.cli("close", "1")
    t.wait_pins(1)
    t.press("undo_close")
    t.equal(len(t.wait_pins(2)), 2, "the undo-close key brings the pin back")

    t.input.move(1180, 700)
    t.press("capture_copy")
    t.wait_stage("selecting")
    time.sleep(0.4)
    t.input.drag(200, 400, 400, 500)
    t.wait_stage("idle")
    time.sleep(0.3)
    t.equal(len(t.pins()), 2, "the copy-only key makes no pin")
    t.press("manage")
    time.sleep(0.5)
    t.equal(t.cli("list").returncode, 0, "the manage key opens the window and the program carries on")

    # The user changes a key in the desktop's settings.
    t.mock().Rebind("capture", "Meta+F9")
    t.wait(lambda: {b["id"]: b["trigger"] for b in t.doctor()["shortcutBindings"]}.get("capture") == "Meta+F9",
           "the changed key to show up")
    t.check("Meta+F9" in t.cli("doctor").stdout, "the report follows a key changed on the desktop's side")

    # Next start: the desktop still has the bindings and must not be asked again.
    t.stop_app()
    t.start_app()
    d = t.shortcuts_settled()
    t.equal(d["shortcutState"], "active", "registered again after a restart")
    t.equal({b["id"]: b["trigger"] for b in d["shortcutBindings"]}, dict(DEFAULT_KEYS, capture="Meta+F9"),
            "with the keys the desktop kept, the user's change included")
    t.equal(len(t.mock_state()["binds"]), 1, "the desktop was not asked to bind a second time")
    t.check(not d["shortcutsJustBound"], "and the report does not claim a first registration")
    t.input.move(1180, 700)
    t.press("capture")
    t.wait_stage("selecting")
    t.cli("cancel")
    t.wait_stage("idle")

    # Uninstall takes everything away again.
    result = t.cli("uninstall")
    t.equal(result.returncode, 0, "uninstall: %s" % (result.stderr.strip() or "ok"))
    t.check(not os.path.exists(entry) and not os.path.exists(autostart), "launcher entry and start at login removed")
    t.wait(lambda: t.app.poll() is not None, "the main process to exit")
    t.equal(t.cli("list").returncode, 3, "no main process is left")
    icon = os.path.join(t.home, ".local/share/icons/hicolor/scalable/apps/pindesk.svg")
    t.check(not os.path.exists(icon), "icon removed")

    # Install with nothing running: it starts the main process itself.
    settings = os.path.join(t.home, ".config/pindesk/pindesk.conf")
    os.makedirs(os.path.dirname(settings), exist_ok=True)
    open(settings, "w").write("[session]\nrestore=true\n")
    try:
        result = t.cli("install", "--no-autostart")
        t.equal(result.returncode, 0, "install with nothing running: %s" % (result.stderr.strip() or "ok"))
        t.check(os.path.exists(entry) and not os.path.exists(autostart), "--no-autostart leaves start at login alone")
        t.equal(t.cli("list").returncode, 0, "install started the main process")
        t.equal(t.doctor()["shortcutState"], "active", "and it registered its shortcuts")
        t.equal(len(t.mock_state()["binds"]), 1, "the desktop restored what it had; it was not asked again")
        t.begin_capture()
        t.input.drag(200, 150, 500, 350)
        t.wait_pins(1)
        result = t.cli("uninstall", "--purge")
        t.equal(result.returncode, 0, "uninstall --purge: %s" % (result.stderr.strip() or "ok"))
        t.equal(t.cli("list").returncode, 3, "the main process it started is gone")
        t.check(not os.path.exists(settings), "settings deleted")
        t.check(not os.path.exists(os.path.join(t.home, ".local/share/pindesk/pindesk")), "saved session deleted")
        t.check(not os.path.exists(entry), "launcher entry removed")
    finally:
        t.cli("quit")


def scenario_shortcuts_configured(t):
    """Default keys can be replaced or dropped in the settings file before the first registration."""
    os.makedirs(os.path.dirname(os.path.join(t.home, ENTRY)), exist_ok=True)
    t.equal(t.cli("install-desktop").returncode, 0, "launcher entry only")
    t.equal(t.cli("reload").returncode, 0, "the running program looks again")
    d = t.shortcuts_settled()
    t.equal({b["id"]: b["trigger"] for b in d["shortcutBindings"]},
            dict(DEFAULT_KEYS, capture="Meta+Shift+F5", toggle="", undo_close="Ctrl+Alt+Z"), "keys from the settings file")
    t.check(not os.path.exists(os.path.join(t.home, AUTOSTART)), "install-desktop does not set up start at login")
    t.equal(t.cli("uninstall").returncode, 0, "uninstall")


def scenario_shortcuts_off(t):
    os.makedirs(os.path.dirname(os.path.join(t.home, ENTRY)), exist_ok=True)
    t.equal(t.cli("install", "--no-autostart").returncode, 0, "install")
    d = t.doctor()
    t.equal(d["shortcutState"], "off", "shortcuts/enabled=false: nothing is registered")
    t.equal(t.mock_state()["sessions"], [], "the desktop was not asked")
    t.equal(t.cli("uninstall").returncode, 0, "uninstall")


def scenario_real_shortcuts(t):
    """The same against the system's own portal and KDE's shortcut service, keys typed for real."""
    import dbus
    import fakeinput
    entry = os.path.join(t.home, ENTRY)
    d = t.shortcuts_settled(30)
    t.equal(d["shortcutState"], "unavailable", "without a launcher entry: %s" % d["shortcuts"])

    result = t.cli("install")
    t.equal(result.returncode, 0, "install: %s" % (result.stderr.strip() or result.stdout.strip()))
    d = t.shortcuts_settled(30)
    t.equal(d["shortcutState"], "active", "registered with the real portal: %s" % d["shortcuts"])
    t.equal({b["id"]: b["trigger"] for b in d["shortcutBindings"]}, DEFAULT_KEYS, "default keys as KDE reports them")
    t.check(d["shortcutsJustBound"], "first registration")

    bus = dbus.SessionBus()
    accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/kglobalaccel"), "org.kde.KGlobalAccel")

    def component_shortcuts():
        try:
            path = accel.getComponent("io.github.pindesk")
        except dbus.DBusException:
            return None
        component = dbus.Interface(bus.get_object("org.kde.kglobalaccel", path), "org.kde.kglobalaccel.Component")
        return sorted(str(name) for name in component.shortcutNames())

    t.equal(component_shortcuts(), sorted(DEFAULT_KEYS), "KDE files the shortcuts under the program's own name")

    # Keys typed into the compositor.
    t.input.move(1180, 700)
    t.input.tap(fakeinput.KEY_1, modifiers=(fakeinput.KEY_LEFTCTRL, fakeinput.KEY_LEFTALT))
    state = t.wait_stage("selecting")
    time.sleep(0.4)
    t.equal(sorted(o["screen"] for o in state["overlays"]), [S0, S1], "Ctrl+Alt+1 starts a capture on both screens")
    t.input.drag(S1_X + 100, 100, S1_X + 400, 300)
    pins = t.wait_pins(1)
    t.equal((pins[0]["screen"], pins[0]["imageWidth"], pins[0]["imageHeight"]), (S1, 450, 300), "pin from the second screen")

    t.input.tap(fakeinput.KEY_2, hold=2.0, modifiers=(fakeinput.KEY_LEFTCTRL, fakeinput.KEY_LEFTALT))
    time.sleep(0.3)
    t.check(all(p["hidden"] for p in t.pins()), "Ctrl+Alt+2 held for two seconds hides the pins once")
    t.input.tap(fakeinput.KEY_2, modifiers=(fakeinput.KEY_LEFTCTRL, fakeinput.KEY_LEFTALT))
    t.wait(lambda: not any(p["hidden"] for p in t.pins()), "pins to come back")
    t.check(True, "the next Ctrl+Alt+2 shows them again")

    # Restart: KDE restores the bindings; nothing is bound again.
    t.stop_app()
    t.start_app()
    d = t.shortcuts_settled(30)
    t.equal(d["shortcutState"], "active", "registered again after a restart")
    t.equal({b["id"]: b["trigger"] for b in d["shortcutBindings"]}, DEFAULT_KEYS, "same keys")
    t.check(not d["shortcutsJustBound"], "KDE was not asked to bind again (its settings page is not opened a second time)")
    t.input.move(1180, 700)
    t.input.tap(fakeinput.KEY_1, modifiers=(fakeinput.KEY_LEFTCTRL, fakeinput.KEY_LEFTALT))
    t.wait_stage("selecting")
    t.cli("cancel")
    t.wait_stage("idle")

    result = t.cli("uninstall")
    t.equal(result.returncode, 0, "uninstall: %s" % (result.stderr.strip() or result.stdout.strip()))
    t.check(not os.path.exists(entry), "launcher entry removed")
    t.check(not component_shortcuts(), "KDE no longer has any binding of the program (%s)" % component_shortcuts())
    t.input.tap(fakeinput.KEY_1, modifiers=(fakeinput.KEY_LEFTCTRL, fakeinput.KEY_LEFTALT))
    time.sleep(0.5)
    t.equal(t.cli("list").returncode, 3, "and the key starts nothing any more")


def scenario_real_alt_f4(t):
    """The real key, handled by KWin itself."""
    import fakeinput
    t.begin_capture()
    t.input.drag(100, 100, 400, 300)
    t.wait_pins(1)
    t.begin_capture()
    t.input.tap(fakeinput.KEY_F4, modifiers=(fakeinput.KEY_LEFTALT,))
    t.wait_stage("idle", 4)
    t.check(True, "Alt+F4 while selecting cancels the capture")
    time.sleep(0.4)
    t.check(t.pins()[0]["shown"], "and the pin is back")
    t.input.click(250, 200)
    time.sleep(0.3)
    t.input.tap(fakeinput.KEY_F4, modifiers=(fakeinput.KEY_LEFTALT,))
    t.wait(lambda: not t.pins(), "the pin to be closed", 4)
    t.equal(t.state()["closed"], 1, "Alt+F4 on a pin closes it, and it can be brought back")
    t.equal(len(t.windows()), 0, "nothing of it is left on the screen")


PORTAL = {"PINDESK_CAPTURE_BACKEND": "portal"}
NORMAL_SET = [
    # name, function, program environment, mock portal mode, settings
    ("environment", scenario_environment, None, None, None),
    ("second-screen", scenario_second_screen, None, None, None),
    ("first-screen", scenario_first_screen, None, None, None),
    ("pins-step-aside", scenario_pins_step_aside, None, None, None),
    ("toggle-and-undo", scenario_toggle_and_undo, None, None, None),
    ("pin-interaction", scenario_pin_interaction, None, None, None),
    ("drag-far", scenario_drag_far, None, None, None),
    ("closed-by-desktop", scenario_closed_by_desktop, None, None, "[session]\nrestore=true\n"),
    ("closed-by-desktop-plain", scenario_closed_by_desktop, {"PINDESK_LAYER_SHELL": "0"}, None, "[session]\nrestore=true\n"),
    ("screens-change", scenario_screens_change, None, None, "[session]\nrestore=true\n"),
    ("manage-window", scenario_manage_window, None, None, None),
    ("manage-window-front", scenario_manage_window_front, None, None, None),
    ("manage-window-front-plain", scenario_manage_window_front_plain, {"PINDESK_LAYER_SHELL": "0"}, None, None),
    ("translucent-drop", scenario_translucent_drop, None, None, None),
    ("layer-refused", scenario_layer_refused, None, None, None),
    ("plain-windows", scenario_plain_windows, {"PINDESK_LAYER_SHELL": "0"}, None, None),
    ("portal-split", scenario_portal_split, PORTAL, "workspace", None),
    ("portal-ambiguous", scenario_portal_ambiguous, PORTAL, "single", None),
    ("portal-unknown", scenario_portal_unknown, PORTAL, "odd", None),
    ("portal-files", scenario_portal_files, PORTAL, "workspace", None),
    ("session-restore", scenario_session_restore, None, None, "[session]\nrestore=true\n"),
    ("files", scenario_files, None, None, None),
    ("shortcuts", scenario_shortcuts, None, None, None),
    ("shortcuts-configured", scenario_shortcuts_configured, None, None,
     "[shortcuts]\ncapture=Meta+Shift+F5\ntoggle=none\nundo_close=Ctrl+Alt+Z\n"),
    ("shortcuts-off", scenario_shortcuts_off, None, None, "[shortcuts]\nenabled=false\n"),
]
RESTRICTED_SET = [
    ("not-authorised", scenario_not_authorised, None, "workspace", None),
]
REAL_PORTAL_SET = [
    ("real-shortcuts", scenario_real_shortcuts, None, None, None),
    ("real-alt-f4", scenario_real_alt_f4, None, None, None),
]


def authorise_python(home):
    """Lets this script and the mock portal use KWin's screenshot and fake-input interfaces
    while its permission checks are on, the same way a real program is authorised."""
    folder = os.path.join(home, ".local/share/applications")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "pindesk-test-python.desktop"), "w") as f:
        f.write("[Desktop Entry]\nType=Application\nName=pindesk test\nExec=%s\nNoDisplay=true\n"
                "X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2\n"
                "X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input\n" % os.path.realpath(sys.executable))
    subprocess.run(["kbuildsycoca6", "--noincremental"], capture_output=True, timeout=60)


def inner(args):
    sys.path.insert(0, HERE)
    bed = Bed(args.build, args.restricted, args.real_portal)
    scenarios = RESTRICTED_SET if args.restricted else REAL_PORTAL_SET if args.real_portal else NORMAL_SET
    if args.only:
        wanted = args.only.split(",")
        scenarios = [s for s in scenarios if s[0] in wanted]
    settings = os.path.join(bed.home, ".config/pindesk/pindesk.conf")
    try:
        if args.restricted:
            authorise_python(bed.home)
        # Before anything else: the first Qt program in the session would start the real portal.
        # The rule file shipped for ordinary-window mode, imported the way System Settings does it.
        rule = open(os.path.join(REPO, "packaging", "linux", "PinDesk.kwinrule")).read()
        body = rule.split("]", 1)[1]
        os.makedirs(os.path.join(bed.home, ".config"), exist_ok=True)
        open(os.path.join(bed.home, ".config", "kwinrulesrc"), "w").write(
            "[General]\ncount=1\nrules=pindesk\n\n[pindesk]" + body)
        if args.real_portal:
            bed.start_compositor()
            # The session bus starts the real portal on demand, with this environment.
        else:
            bed.spawn("portal", [sys.executable, os.path.join(HERE, "mock_portal.py")])
            time.sleep(0.8)
            bed.start_compositor()
        fixed = len(bed.procs)  # these outlive the scenarios
        for name, function, extra, portal, config in scenarios:
            bed.scenario = name
            print("== %s" % name, flush=True)
            started = []
            try:
                if os.path.exists(settings):
                    os.remove(settings)
                if config:
                    os.makedirs(os.path.dirname(settings), exist_ok=True)
                    open(settings, "w").write(config)
                started.append(bed.start_pattern())
                open(os.path.join(bed.home, "mock-portal-mode"), "w").write(portal or "workspace")
                if not args.real_portal:
                    bed.mock().Forget()
                before = set(bed.procs)
                bed.start_app(extra)
                function(bed)
                started += [p for p in bed.procs if p not in before and p is not bed.app]
            except Exception as error:  # a broken scenario must not hide the others
                bed.failed.append("%s: %s" % (name, error))
                print("  FAIL  %s" % error, flush=True)
                if not isinstance(error, Failure):
                    traceback.print_exc()
            finally:
                bed.stop_app()
                bed.cli("quit")  # a main process that `install` started itself
                for proc in list(bed.procs)[fixed:]:  # everything but the portal stand-in and the compositor
                    bed.stop(proc)
                shutil.rmtree(os.path.join(bed.home, ".local/share/pindesk"), ignore_errors=True)
                if not args.restricted:
                    for leftover in (ENTRY, AUTOSTART):
                        if os.path.exists(os.path.join(bed.home, leftover)):
                            os.remove(os.path.join(bed.home, leftover))
    finally:
        bed.stop_all()
    print("\n%d checks passed, %d failed" % (bed.passed, len(bed.failed)))
    for line in bed.failed:
        print("  failed: %s" % line)
    return 1 if bed.failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", default=os.path.join(REPO, "build", "linux-release"))
    parser.add_argument("--only", help="comma separated scenario names")
    parser.add_argument("--keep", action="store_true", help="keep the temporary session directory")
    parser.add_argument("--restricted", action="store_true", help="leave KWin's screenshot permission check on")
    parser.add_argument("--real-portal", action="store_true",
                        help="global shortcuts against the system's own portal instead of the stand-in")
    parser.add_argument("--timeout", type=int, default=420)
    parser.add_argument("--inner", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    sys.exit(inner(args) if args.inner else outer(args))


if __name__ == "__main__":
    main()
