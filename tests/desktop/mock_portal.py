#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 EvangeYu
# SPDX-License-Identifier: MIT
"""Stand-in for xdg-desktop-portal, for the nested test session only.

It has to own the bus name before anything starts the real portal, so run_nested.py starts it
first and selects the behaviour per scenario through the file $HOME/mock-portal-mode. With
--queue it waits in line for the name instead of giving up when another process has it, and
gets it in one step when that one ends.

Screenshot: it answers like the system would, with images taken from the nested KWin:
  workspace  one image of the whole desktop (what KDE returns for a full-screen request)
  single     an image of only the second screen
  odd        an image that matches no screen layout; an interactive request then returns
             a 300 x 200 region, as if the user had selected it in the system's own UI
  old        like workspace, but the reply names a picture that was there before the request
  link       like workspace, but the reply names a symbolic link to such a picture
  locked     like workspace, but the folder of the new picture does not let anybody remove it
  garbage    a fresh file that is not an image
  refuse     the request fails (code 2), as when a desktop cannot take the picture
  slow       like workspace, but only after a second
  gnome      like GNOME Shell: the first request needs the user's permission, and that question is
             refused at once (code 2) unless the asking program has the focus; here the user says
             yes after a moment, and the answer is remembered
  gnome-deny the same, but the user says no; an interactive request still works

Host registry and GlobalShortcuts: modelled on xdg-desktop-portal 1.20 with the KDE backend.
An application can only register under a desktop id that has a launcher entry; bindings are
kept per application across sessions; a first BindShortcuts takes the preferred triggers.
The test drives key presses and reads what happened through the pindesk.test.Mock interface.
"""
import json
import os
import sys
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kwinshot  # noqa: E402

MODE_FILE = os.path.join(os.environ["HOME"], "mock-portal-mode")
LOG = open(os.path.join(os.environ["HOME"], "mock-portal.log"), "a", buffering=1)


def crop(shot, x, y, w, h):
    data = bytearray()
    for row in range(y, y + h):
        data += shot.data[row * shot.stride + x * 4: row * shot.stride + (x + w) * 4]
    return kwinshot.Shot(w, h, w * 4, bytes(data), shot.scale)


class Request(dbus.service.Object):
    @dbus.service.signal("org.freedesktop.portal.Request", signature="ua{sv}")
    def Response(self, response, results):
        pass

    @dbus.service.method("org.freedesktop.portal.Request")
    def Close(self):
        self.remove_from_connection()


class Session(dbus.service.Object):
    def __init__(self, bus, path, portal):
        super().__init__(bus, path)
        self.path = path
        self.portal = portal

    @dbus.service.method("org.freedesktop.portal.Session")
    def Close(self):
        self.portal.sessions.pop(self.path, None)
        self.remove_from_connection()


def describe(trigger):
    """CTRL+ALT+1 -> Ctrl+Alt+1, the way a desktop words a binding."""
    names = {"CTRL": "Ctrl", "ALT": "Alt", "SHIFT": "Shift", "LOGO": "Meta"}
    parts = trigger.split("+")
    return "+".join([names.get(p, p) for p in parts[:-1]] + [parts[-1].upper() if len(parts[-1]) == 1 else parts[-1]])


class Portal(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, "/org/freedesktop/portal/desktop")
        self.bus = bus
        self.count = 0
        self.app_ids = {}       # bus name -> registered desktop id
        self.spoke = set()      # bus names that made another portal call already
        self.sessions = {}      # session path -> (Session, app id)
        self.saved = {}         # app id -> {shortcut id: {"description", "trigger_description"}}
        self.binds = []         # every BindShortcuts call: [[id, description, preferred_trigger], ...]
        self.refused = []       # registrations that were turned down
        self.blind = 0          # so many registrations still miss a launcher entry that is there
        self.shots = []         # every Screenshot call: interactive or not
        self.unfocused = 0      # permission questions refused because another program had the focus
        self.dialogs = 0        # permission questions shown to the user
        self.permission = None  # the user's remembered answer
        self.scripts = 0
        self.on_active = None

    # --- org.freedesktop.host.portal.Registry -------------------------------------------
    @dbus.service.method("org.freedesktop.host.portal.Registry", in_signature="sa{sv}", out_signature="",
                         sender_keyword="sender")
    def Register(self, app_id, options, sender=None):
        entry = os.path.join(os.environ["HOME"], ".local/share/applications", "%s.desktop" % app_id)
        unseen, self.blind = self.blind > 0, max(0, self.blind - 1)
        if sender in self.spoke or sender in self.app_ids or unseen or not os.path.exists(entry):
            self.refused.append(str(app_id))
            LOG.write("Register %s refused\n" % app_id)
            raise dbus.DBusException("Could not register app ID: App info not found for '%s'" % app_id,
                                     name="org.freedesktop.portal.Error.Failed")
        self.app_ids[sender] = str(app_id)
        LOG.write("Register %s for %s\n" % (app_id, sender))

    # --- org.freedesktop.portal.GlobalShortcuts -------------------------------------------
    def _request(self, sender, options):
        self.spoke.add(sender)
        token = str(options.get("handle_token", "t"))
        path = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender[1:].replace(".", "_"), token)
        return Request(self.bus, path), path

    def _listing(self, app_id):
        entries = [(key, dbus.Dictionary(value, signature="sv")) for key, value in self.saved.get(app_id, {}).items()]
        return dbus.Array(entries, signature="(sa{sv})")

    @dbus.service.method("org.freedesktop.portal.GlobalShortcuts", in_signature="a{sv}", out_signature="o",
                         sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        request, path = self._request(sender, options)
        session_path = "/org/freedesktop/portal/desktop/session/%s/%s" % (
            sender[1:].replace(".", "_"), str(options.get("session_handle_token", "s")))
        app_id = self.app_ids.get(sender, "")
        self.sessions[session_path] = (Session(self.bus, session_path, self), app_id)
        LOG.write("CreateSession %s app=%r\n" % (session_path, app_id))
        GLib.timeout_add(20, lambda: request.Response(
            dbus.UInt32(0), dbus.Dictionary({"session_handle": dbus.String(session_path)}, signature="sv")) and False)
        return dbus.ObjectPath(path)

    @dbus.service.method("org.freedesktop.portal.GlobalShortcuts", in_signature="oa{sv}", out_signature="o",
                         sender_keyword="sender")
    def ListShortcuts(self, session, options, sender=None):
        request, path = self._request(sender, options)
        app_id = self.sessions[str(session)][1]
        GLib.timeout_add(20, lambda: request.Response(
            dbus.UInt32(0), dbus.Dictionary({"shortcuts": self._listing(app_id)}, signature="sv")) and False)
        return dbus.ObjectPath(path)

    @dbus.service.method("org.freedesktop.portal.GlobalShortcuts", in_signature="oa(sa{sv})sa{sv}", out_signature="o",
                         sender_keyword="sender")
    def BindShortcuts(self, session, shortcuts, parent, options, sender=None):
        request, path = self._request(sender, options)
        app_id = self.sessions[str(session)][1]
        saved = self.saved.setdefault(app_id, {})
        call = []
        wanted = set()
        for shortcut_id, values in shortcuts:
            shortcut_id = str(shortcut_id)
            wanted.add(shortcut_id)
            preferred = str(values.get("preferred_trigger", ""))
            call.append([shortcut_id, str(values.get("description", "")), preferred])
            if shortcut_id not in saved:  # what the user already has wins over the preferred trigger
                saved[shortcut_id] = {"description": str(values.get("description", "")),
                                      "trigger_description": describe(preferred) if preferred else ""}
        for stale in [key for key in saved if key not in wanted]:
            del saved[stale]
        self.binds.append(call)
        LOG.write("BindShortcuts app=%r %r\n" % (app_id, call))
        GLib.timeout_add(20, lambda: request.Response(
            dbus.UInt32(0), dbus.Dictionary({"shortcuts": self._listing(app_id)}, signature="sv")) and False)
        return dbus.ObjectPath(path)

    @dbus.service.signal("org.freedesktop.portal.GlobalShortcuts", signature="osta{sv}")
    def Activated(self, session, shortcut_id, timestamp, options):
        pass

    @dbus.service.signal("org.freedesktop.portal.GlobalShortcuts", signature="osta{sv}")
    def Deactivated(self, session, shortcut_id, timestamp, options):
        pass

    @dbus.service.signal("org.freedesktop.portal.GlobalShortcuts", signature="oa(sa{sv})")
    def ShortcutsChanged(self, session, shortcuts):
        pass

    # --- what the test uses to play the desktop's part ------------------------------------
    @dbus.service.method("pindesk.test.Mock", in_signature="i", out_signature="")
    def Blind(self, count):
        """The portal has not noticed a new launcher entry yet, for this many registrations."""
        self.blind = int(count)

    @dbus.service.method("pindesk.test.Mock", in_signature="s", out_signature="")
    def Active(self, app_id):
        """KWin's answer to active_app()."""
        done, self.on_active = self.on_active, None
        if done:
            done(str(app_id))

    def active_app(self, done):
        """Finds out which application has the focus."""
        self.scripts += 1
        self.on_active = done
        name = "mock-portal-%d" % self.scripts
        path = os.path.join(os.environ["HOME"], name + ".js")
        with open(path, "w") as f:
            f.write('const w = workspace.activeWindow;\n'
                    'callDBus("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "pindesk.test.Mock", "Active",'
                    ' w ? String(w.desktopFileName) : "");\n')
        number = int(self.bus.call_blocking("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "loadScript", "ss", (path, name)))
        self.bus.call_blocking("org.kde.KWin", "/Scripting/Script%d" % number, "org.kde.kwin.Script", "run", "", ())

    @dbus.service.method("pindesk.test.Mock", in_signature="sb", out_signature="i")
    def Key(self, shortcut_id, pressed):
        """A bound key went down or up: tell every session that has this shortcut. The desktop
        hands over a token with which the program may take the focus."""
        told = 0
        for path, (_, app_id) in self.sessions.items():
            if shortcut_id in self.saved.get(app_id, {}):
                signal = self.Activated if pressed else self.Deactivated
                signal(dbus.ObjectPath(path), shortcut_id, dbus.UInt64(int(time.time() * 1000)),
                       dbus.Dictionary({"activation_token": "token-of-the-key"} if pressed else {}, signature="sv"))
                told += 1
        return told

    @dbus.service.method("pindesk.test.Mock", in_signature="ss", out_signature="")
    def Rebind(self, shortcut_id, trigger_description):
        """The user changed a key in the desktop's shortcut settings."""
        for path, (_, app_id) in self.sessions.items():
            if shortcut_id in self.saved.get(app_id, {}):
                self.saved[app_id][shortcut_id]["trigger_description"] = str(trigger_description)
                self.ShortcutsChanged(dbus.ObjectPath(path), self._listing(app_id))

    @dbus.service.method("pindesk.test.Mock", in_signature="", out_signature="s")
    def State(self):
        return json.dumps({"appIds": sorted(set(self.app_ids.values())), "refused": self.refused,
                           "sessions": [app for _, app in self.sessions.values()], "binds": self.binds,
                           "saved": self.saved, "shots": self.shots, "unfocused": self.unfocused, "dialogs": self.dialogs})

    @dbus.service.method("pindesk.test.Mock", in_signature="", out_signature="")
    def Forget(self):
        """A clean slate between scenarios."""
        for session, _ in list(self.sessions.values()):
            session.remove_from_connection()
        self.sessions.clear()
        self.saved.clear()
        self.app_ids.clear()
        self.spoke.clear()
        del self.binds[:]
        del self.refused[:]
        del self.shots[:]
        self.blind = self.unfocused = self.dialogs = 0
        self.permission = self.on_active = None

    @dbus.service.method("org.freedesktop.portal.Screenshot", in_signature="sa{sv}", out_signature="o",
                         sender_keyword="sender")
    def Screenshot(self, parent, options, sender=None):
        self.spoke.add(sender)
        token = str(options.get("handle_token", "t"))
        interactive = bool(options.get("interactive", False))
        path = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender[1:].replace(".", "_"), token)
        request = Request(self.bus, path)
        try:
            mode = open(MODE_FILE).read().strip()
        except OSError:
            mode = "workspace"
        LOG.write("Screenshot interactive=%s mode=%s\n" % (interactive, mode))
        self.shots.append(interactive)

        def refuse():
            LOG.write("refused\n")
            request.Response(dbus.UInt32(2), dbus.Dictionary({}, signature="sv"))
            return False

        def answer():
            try:
                if mode == "single":
                    shot = kwinshot.screen("Virtual-1")
                elif mode == "odd" or interactive:
                    whole = kwinshot.workspace()
                    shot = crop(whole, 120, 90, 300, 200) if interactive else crop(whole, 0, 0, 1000, 700)
                else:
                    shot = kwinshot.workspace()
                self.count += 1
                folder = os.path.join(os.environ["HOME"], "Pictures")
                os.makedirs(folder, exist_ok=True)
                name = os.path.join(folder, "Screenshot_mock_%d_%d.png" % (int(time.time()), self.count))
                if mode in ("old", "link"):
                    earlier = os.path.join(folder, "my-own-picture.png")
                    if not os.path.exists(earlier):
                        raise RuntimeError("the test has to put %s there first" % earlier)
                    if mode == "link":
                        os.symlink(earlier, name)
                    else:
                        name = earlier
                else:
                    with open(name, "wb") as f:
                        f.write(b"not an image" if mode == "garbage" else shot.png())
                if mode == "locked":
                    os.chmod(folder, 0o500)
                LOG.write("answer %dx%d %s\n" % (shot.width, shot.height, name))
                request.Response(dbus.UInt32(0), dbus.Dictionary({"uri": "file://" + name}, signature="sv"))
            except Exception as error:  # pragma: no cover - reported to the test log
                LOG.write("failed: %r\n" % (error,))
                request.Response(dbus.UInt32(2), dbus.Dictionary({}, signature="sv"))
            return False

        def decide(active):
            app_id = self.app_ids.get(sender, "")
            if app_id and active != app_id:
                self.unfocused += 1
                LOG.write("the focus is with %r\n" % active)
                refuse()
                return
            self.dialogs += 1

            def said():
                self.permission = mode == "gnome"
                return answer() if self.permission else refuse()
            GLib.timeout_add(700, said)

        def ask():
            self.active_app(decide)
            return False

        if mode == "refuse":
            GLib.timeout_add(30, refuse)
        elif mode.startswith("gnome") and not interactive and not self.permission:
            GLib.timeout_add(10, ask if self.permission is None else refuse)
        else:
            GLib.timeout_add(1000 if mode == "slow" or (mode.startswith("gnome") and interactive) else 30, answer)
        return dbus.ObjectPath(path)

    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        return dbus.UInt32(2)


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
session = dbus.SessionBus()
name = dbus.service.BusName("org.freedesktop.portal.Desktop", session, do_not_queue="--queue" not in sys.argv)
portal = Portal(session)
print("mock portal ready", flush=True)
GLib.MainLoop().run()
