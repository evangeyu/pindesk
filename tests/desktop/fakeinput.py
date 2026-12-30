# SPDX-FileCopyrightText: 2026 EvangeYu
# SPDX-License-Identifier: MIT
"""Synthetic pointer and keyboard input for a KWin test session.

A minimal Wayland client written against the wire format: it binds KWin's
org_kde_kwin_fake_input global and nothing else. Only for the isolated, nested
compositor started by run_nested.py; never point it at a real session.
"""
import os
import socket
import struct
import time

BTN_LEFT, BTN_RIGHT = 0x110, 0x111
KEY_ESC, KEY_ENTER, KEY_LEFTCTRL, KEY_LEFTSHIFT, KEY_C, KEY_S, KEY_0 = 1, 28, 29, 42, 46, 31, 11
KEY_UP, KEY_LEFT, KEY_RIGHT, KEY_DOWN = 103, 105, 106, 108
KEY_LEFTALT, KEY_1, KEY_2, KEY_V, KEY_F4, KEY_F9 = 56, 2, 3, 47, 62, 67
KEY_T, KEY_R, KEY_H, KEY_B, KEY_Z, KEY_DELETE = 20, 19, 35, 48, 44, 111


def _string(text):
    data = text.encode() + b"\0"
    return struct.pack("<I", len(data)) + data + b"\0" * (-len(data) % 4)


class FakeInput:
    DISPLAY, REGISTRY = 1, 2

    def __init__(self, socket_name=None):
        name = socket_name or os.environ["WAYLAND_DISPLAY"]
        path = name if name.startswith("/") else os.path.join(os.environ["XDG_RUNTIME_DIR"], name)
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.buffer = b""
        self.next_id = 3
        self.globals = {}
        self._send(self.DISPLAY, 1, struct.pack("<I", self.REGISTRY))  # wl_display.get_registry
        self.sync()
        if "org_kde_kwin_fake_input" not in self.globals:
            raise RuntimeError("the compositor does not offer org_kde_kwin_fake_input")
        number, version = self.globals["org_kde_kwin_fake_input"]
        self.fake = self._new_id()
        version = min(version, 4)
        # wl_registry.bind(name, interface, version, new_id)
        self._send(self.REGISTRY, 0, struct.pack("<I", number) + _string("org_kde_kwin_fake_input")
                   + struct.pack("<II", version, self.fake))
        self._send(self.fake, 0, _string("pindesk-test") + _string("automated test"))  # authenticate
        self.sync()

    def _new_id(self):
        self.next_id += 1
        return self.next_id - 1

    def _send(self, obj, opcode, payload=b""):
        self.sock.sendall(struct.pack("<IHH", obj, opcode, 8 + len(payload)) + payload)

    def _read_message(self):
        while True:
            if len(self.buffer) >= 8:
                obj, opcode, size = struct.unpack_from("<IHH", self.buffer)
                if len(self.buffer) >= size:
                    body, self.buffer = self.buffer[8:size], self.buffer[size:]
                    return obj, opcode, body
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("the compositor closed the connection")
            self.buffer += chunk

    def sync(self):
        """Round trip: returns when the compositor has processed everything sent so far."""
        callback = self._new_id()
        self._send(self.DISPLAY, 0, struct.pack("<I", callback))
        while True:
            obj, opcode, body = self._read_message()
            if obj == callback:
                return
            if obj == self.REGISTRY and opcode == 0:  # global(name, interface, version)
                number, length = struct.unpack_from("<II", body)
                interface = body[8:8 + length - 1].decode()
                version = struct.unpack_from("<I", body, 8 + length + (-length % 4))[0]
                self.globals[interface] = (number, version)
            elif obj == self.DISPLAY and opcode == 0:  # error(object, code, message)
                length = struct.unpack_from("<I", body, 8)[0]
                raise RuntimeError("wayland error: " + body[12:12 + length - 1].decode())

    # --- input, in the compositor's logical desktop coordinates -------------------------
    def move(self, x, y):
        # Sent three times: KWin holds the pointer at a screen edge until the motion beyond it
        # adds up to its "edge barrier", so a single jump onto another screen stops at the edge.
        for _ in range(3):
            self._send(self.fake, 9, struct.pack("<ii", int(round(x * 256)), int(round(y * 256))))
        self.sync()

    def button(self, code, pressed):
        self._send(self.fake, 2, struct.pack("<II", code, 1 if pressed else 0))
        self.sync()

    def key(self, code, pressed):
        self._send(self.fake, 10, struct.pack("<II", code, 1 if pressed else 0))
        self.sync()

    def scroll(self, steps):
        """Vertical wheel; positive scrolls down. Without the discrete wheel events a real mouse
        sends, Qt takes 10 units for one notch."""
        self._send(self.fake, 3, struct.pack("<Ii", 0, int(steps * 10 * 256)))
        self.sync()

    # --- gestures -----------------------------------------------------------------------
    def tap(self, code, hold=0.03, modifiers=()):
        for m in modifiers:
            self.key(m, True)
        self.key(code, True)
        time.sleep(hold)
        self.key(code, False)
        for m in reversed(modifiers):
            self.key(m, False)
        time.sleep(0.05)

    def click(self, x, y, code=BTN_LEFT, count=1):
        self.move(x, y)
        time.sleep(0.05)
        for _ in range(count):
            self.button(code, True)
            time.sleep(0.03)
            self.button(code, False)
            time.sleep(0.05)

    def carry(self, x0, y0, x1, y1, steps=40, pause=0.0):
        """Press at the first point and move to the second, leaving the button down. Without a pause
        the motions arrive faster than a program can redraw, like a quick flick of a real mouse."""
        self.move(x0, y0)
        time.sleep(0.12)
        self.button(BTN_LEFT, True)
        time.sleep(0.05)
        for i in range(1, steps + 1):
            x, y = x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps
            self._send(self.fake, 9, struct.pack("<ii", int(round(x * 256)), int(round(y * 256))))
            if pause:
                time.sleep(pause)
        self.move(x1, y1)

    def drag(self, x0, y0, x1, y1, steps=8, hold_shift_on_release=False, pause=0.02):
        self.move(x0, y0)
        time.sleep(0.08)
        self.button(BTN_LEFT, True)
        time.sleep(0.05)
        for i in range(1, steps + 1):
            self.move(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps)
            time.sleep(pause)
        time.sleep(0.05)
        if hold_shift_on_release:
            self.key(KEY_LEFTSHIFT, True)
            time.sleep(0.05)
        self.button(BTN_LEFT, False)
        if hold_shift_on_release:
            time.sleep(0.05)
            self.key(KEY_LEFTSHIFT, False)
        time.sleep(0.08)
