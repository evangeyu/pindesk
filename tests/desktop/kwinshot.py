# SPDX-FileCopyrightText: 2026 EvangeYu
# SPDX-License-Identifier: MIT
"""Ground truth for the desktop tests: what the nested KWin really shows, taken through
org.kde.KWin.ScreenShot2 independently of the program under test."""
import os
import struct
import time
import zlib

import dbus


class Shot:
    def __init__(self, width, height, stride, data, scale):
        self.width, self.height, self.stride, self.data, self.scale = width, height, stride, data, scale

    def rgb(self, x, y):
        b, g, r = self.data[y * self.stride + x * 4: y * self.stride + x * 4 + 3]
        return (r, g, b)

    def png(self):
        """Encode as PNG (used by the mock portal)."""
        rows = bytearray()
        for y in range(self.height):
            row = self.data[y * self.stride: y * self.stride + self.width * 4]
            rgb = bytearray(self.width * 3)
            rgb[0::3], rgb[1::3], rgb[2::3] = row[2::4], row[1::4], row[0::4]
            rows += b"\0" + rgb

        def chunk(kind, body):
            return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", self.width, self.height, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(rows), 1)) + chunk(b"IEND", b""))


def _capture(call):
    # A memfd, not a pipe: KWin writes from a worker thread and the size tells us when it is done.
    fd = os.memfd_create("pindesk-test-shot")
    try:
        meta = call(dbus.types.UnixFd(fd))
        width, height, stride = int(meta["width"]), int(meta["height"]), int(meta["stride"])
        want = stride * height
        deadline = time.time() + 5
        while os.fstat(fd).st_size < want and time.time() < deadline:
            time.sleep(0.002)
        data = os.pread(fd, want, 0)
        if len(data) != want:
            raise RuntimeError("short screenshot: %d of %d bytes" % (len(data), want))
        return Shot(width, height, stride, data, float(meta.get("scale", 1.0)))
    finally:
        os.close(fd)


def _iface():
    bus = dbus.SessionBus()
    return dbus.Interface(bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")


OPTIONS = {"native-resolution": dbus.Boolean(True), "include-cursor": dbus.Boolean(False)}


def screen(name):
    return _capture(lambda fd: _iface().CaptureScreen(name, OPTIONS, fd))


def workspace():
    return _capture(lambda fd: _iface().CaptureWorkspace(OPTIONS, fd))
