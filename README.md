# PinDesk

English | [简体中文](README.zh-CN.md)

Capture a region of the screen and pin it to the desktop, in place and always on top, until you close it.
C++20 + Qt 6 Widgets + CMake, one code base for Linux (mainly KDE Plasma on Wayland) and Windows. The part for macOS 14 and newer
compiles, but it has not been used on a Mac yet.
It can be used next to SETUNA2; neither reads or writes the other's settings or caches.

This project was made by Claude and is released under the [MIT](LICENSE) licence. Six open-source screenshot projects
were consulted for its design, see [Reference projects](#reference-projects).

The menus and messages are English, or Chinese if that is the first language of your system, see [Language](#language).

## How several monitors are handled

Screenshot tools on Wayland tend to have two problems with several monitors. PinDesk is built so that they cannot occur:

| Problem | Cause | What PinDesk does |
| --- | --- | --- |
| Only the primary screen can be captured | One selection window is opened on "the screen with the pointer", but Wayland does not tell a program where the pointer is, so it is always the primary screen | **Every monitor gets its own selection window.** Nobody needs to know where the pointer is: the screen you drag on is the one captured |
| Both screens are squeezed onto one before the capture | The system only returns one picture of the whole desktop, and that picture is shown scaled down on one screen | **Every screen shows only its own content, in place and unscaled.** The picture is cut into one part per monitor first. If that is not possible, the system's own selection takes over; a scaled-down desktop is never shown |

The ways to take the picture are tried in this order; `pindesk doctor` reports which one is really used:

1. **KWin, screen by screen** (KDE Wayland): one picture per screen in its native resolution. With mixed scales
   (such as 1.0 + 1.475) every screen still has its real pixels. KWin has to allow this once, through `pindesk install`.
2. **Portal, cut per screen** (other Wayland desktops, or while KWin has not allowed it yet): the system returns one
   picture of the whole desktop, which is cut along the positions of the monitors. With mixed scales the compositor has
   enlarged the screen with the lower scale, so a pin from there has the right size but not the original pixels.
3. **Qt, screen by screen** (Windows, X11): one `QScreen::grabWindow` per screen.

macOS only uses ScreenCaptureKit: one picture per screen in its own pixels.

## Building

Packages needed on Debian 13:

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev liblayershellqtinterface-dev
```

```bash
cmake --preset linux-release
```

```bash
cmake --build --preset linux-release
```

```bash
ctest --preset linux-release
```

The results are in `build/linux-release/`: `pindesk` and `libpindesk_layershell.so` (an optional module that lets pins
stay on top and keep their place on KDE; both just have to be in the same folder).
On a system without LayerShellQt use the preset `linux-plain-windows`, or simply build: when it is not found, only
ordinary windows are used.

To make a deb package (in `build/linux-release`; `dpkg-shlibdeps` derives the dependencies and minimum versions from the
build, which needs `dpkg-dev`):

```bash
cpack -G DEB
```

> Without root rights to install the development packages, unpack those debs into a folder and build with
> `cmake --preset linux-release -DCMAKE_PREFIX_PATH=<folder>/usr`.

The program only loads Qt from the system folders and does not remember the library paths of the build. (After `install`
the desktop starts it at every login; remembering a path anybody can write to, such as one in `/tmp`, would not be safe.)
If your Qt is somewhere else, add `-DPINDESK_BUILD_RPATH=ON`.

Windows: with Qt 6 (the MSVC version) installed, run `cmake --preset windows-release` and
`cmake --build --preset windows-release`; `cpack -G NSIS` makes an installer.
The steps are described in [packaging/windows/README.md](packaging/windows/README.md). How far this has been verified is
stated in [What has not been verified](#what-has-not-been-verified).

macOS: the preset is `macos-release`, and `cpack` makes a disk image; see [packaging/macos/README.md](packaging/macos/README.md).

## Installation and shortcuts (KDE Plasma on Wayland)

One command sets everything up:

```bash
build/linux-release/pindesk install
```

It does four things, then prints the result and the keys now in effect:

1. It writes a launcher entry to `~/.local/share/applications/`. Because of it KWin allows this program to capture screen
   by screen, and the desktop knows whose shortcuts these are. (Both recognise the program by the path of its executable,
   so run the command again after moving it.)
2. It makes the program start at login (`~/.config/autostart/`). Add `--no-autostart` if you do not want that; it can also
   be switched under "Options" in the tray menu later.
3. It starts the background process; an icon appears in the tray. A process that is already running is not restarted and
   keeps its pins.
4. The background process registers global shortcuts with the desktop:

| Key | Action |
| --- | --- |
| Ctrl+Alt+1 | Capture and pin |
| Ctrl+Alt+2 | Show or hide all pins |
| Ctrl+Alt+V | Pin the image on the clipboard |
| no default key | Capture to the clipboard (no pin), reopen the last closed pin, open the management window |

**Changing keys**: System Settings → Keyboard → Shortcuts → "PinDesk". KDE opens this page by itself at the first
registration, so you can change them right there. Later starts use the keys you set and do not open it again.
`pindesk doctor` lists the current keys.

The defaults are Ctrl+Alt+digit so that the browsers' Ctrl+1 and Ctrl+2 for switching tabs stay free and SETUNA2 is not
in competition for the same key. To change the defaults before the first registration, write this to
`~/.config/pindesk/pindesk.conf`:

```ini
[shortcuts]
capture=Meta+Shift+A
toggle=none
```

`none` means no default key. `enabled=false` means that nothing is registered with the desktop at all (you can still bind
keys to commands such as `pindesk capture` in the system settings).

To uninstall:

```bash
build/linux-release/pindesk uninstall
```

This ends the background process and removes the launcher entry, the start at login and the keys saved in KDE. With
`--purge` the settings and the saved session are deleted too: only files the program wrote itself, by name; other files in
the folder stay (also when the folder is a link to somewhere else). If a PinDesk in another graphical session is still
using the session folder, or there is no permission to look at the settings or the data folder, neither is deleted and
the reason is given.

### GNOME (Ubuntu's default desktop, Wayland)

The commands are the same, but the desktop has rules of its own:

- **Permission to capture**: at the first capture the system asks whether PinDesk may take screenshots. GNOME only lets
  the program that has the focus show this question, so a small window may appear first; click it and the question comes
  up (Esc cancels). Once allowed, it is not asked again. If you refuse, later captures use the system's own screenshot
  window; to change your mind, go to Settings → Apps → PinDesk.
- **Shortcuts**: the desktop asks you to confirm them; they work after that.
- **Pins**: GNOME has no layer surfaces, so pins are ordinary windows. The desktop decides where they appear, and they do
  not stay on top by themselves: select a pin, press Alt+Space and switch it on in the window menu.
- **Tray**: Ubuntu comes with tray support. On a GNOME without a tray, `pindesk manage` opens the management window.

### Windows

`install` and `uninstall` work on Windows too: the launcher entry is a shortcut in the Start menu, and the start at login
is stored in the current user's registry. No global hotkey is registered by default; set them under
"Options → Global hotkeys…" in the tray menu, which takes effect as soon as it is saved.

### macOS

`install` sets the program to start at login and starts it. ⌘⌥1, ⌘⌥2 and ⌘⌥V are registered from the beginning and can be changed
under "Options → Global hotkeys…" in the menu of the icon in the menu bar. At the first capture macOS asks for the permission to
record the screen. The details, and what to check on the first Mac, are in [packaging/macos/README.md](packaging/macos/README.md).

### Language

The program speaks Chinese if that is the first language of the system, and English otherwise. To choose one yourself, write this
to `~/.config/pindesk/pindesk.conf` and restart the program (`pindesk quit`, then `pindesk`):

```ini
[ui]
language=zh_CN
```

The other value is `en`. On macOS the file is `~/.config/pindesk/pindesk.ini`. On Windows it is the value `language` in the registry under `HKCU\Software\pindesk\pindesk\ui`. KDE's
shortcut settings keep showing the names from the first registration; `uninstall` and `install` renew them, and the keys go back
to the defaults. The texts in the source code are English, and all Chinese ones are in `translations/pindesk_zh_CN.ts`.

### Only one part of it

If you want just one of these steps: `install-desktop` / `uninstall-desktop` only deal with the launcher entry, and running
`pindesk` without a command only starts the background process (which also registers the shortcuts when there is a
launcher entry).

## Use

While capturing:

- Drag on any screen; releasing the button makes the pin.
- Hold Shift while releasing: the selection stays and can be adjusted. Drag it to move it, drag an edge or a corner to
  resize it; the arrow keys move it by 1 source pixel (Ctrl: by 10, Shift: resize). Enter pins it, Ctrl+C copies it
  without a pin, Esc cancels.
- A click without dragging makes no pin. Esc, the right button or Alt+F4 cancel, and so does a change of the monitor
  layout during the selection.
- Pins that are already there step aside by default and do not end up in the new picture. To keep them in it, use
  `capture --include-pins` or switch it on under "Options" in the tray menu.
- When KWin has not given permission and the system's screenshot is used instead, KDE leaves a picture of the whole desktop
  in the pictures folder. The program deletes it after reading it, and only the file made for this request. If it cannot be
  deleted, or it is not certain that it was made for this request, it stays and you are told where it is (also in `doctor`).
  To always keep it, write `removePortalFile=false` under `[capture]` in `~/.config/pindesk/pindesk.conf`.

On a pin:

- Drag with the left button to move it, also across to another screen in one go, even when the two differ in resolution and
  scale. The wheel zooms, and the point under the pointer stays where it is; Ctrl+0 resets the zoom; Shift+wheel changes the opacity.
- A double click folds it into a small piece (showing what is around the point you clicked); another one unfolds it in its old place.
- B draws boxes on it to point something out: drag to draw a red box, as many as you like. Drag the line or a corner of a box to
  resize it. The one you have just drawn or clicked is selected: drag its inside to move it, the arrow keys move it by 1 source pixel
  (Ctrl: by 10, Shift: resize), Delete removes it. To draw a box inside a large one, click into the large one first, which deselects
  it. Ctrl+Z takes back one step. Enter or a double click ends it; Esc or the right button undo everything since you pressed B. Ctrl+C
  and Ctrl+S work without Enter, too. The line is as thick as it looks when you draw it, about 3 logical pixels. Press B again to
  change the boxes later.
- T crops it, R turns it 90° clockwise, Alt+H and Alt+V flip it. "Restore the whole original picture" in the menu undoes all of
  that. A strip that is turned in a corner of the screen is moved so that all of it can be seen.
- While cropping, what will be cut off is dark. Drag an edge or a corner of the frame, drag the inside to move it, or drag beside it
  (or anywhere, as long as the frame is around everything) to draw a new one. The arrow keys move it by 1 source pixel (Ctrl: by 10,
  Shift: resize). Enter or a double click crops, Esc or the right button leave the pin as it was. What is left stays where it is on
  the screen (on GNOME the desktop decides).
- Ctrl+C copies the picture, Ctrl+S saves it: cropped, turned and with its boxes as you see it, in its original pixels whatever the zoom. Esc closes the pin; the right button opens the full menu. Saving writes
  a temporary file first and replaces the target only when that succeeded, so a failure does not damage an existing file.
  While a dialog such as "Save as" is open, the pins step aside; they return when it is closed.
- A pin closed with Alt+F4 or from the window list counts as closed too and can be brought back.
- When a monitor is unplugged, switched off or changes its resolution or scale, its pins move to where they can be seen.
  When the monitor is back as it was, they return, except those you have dragged yourself in the meantime.
- Closed one by mistake? `undo-close` or "Undo close" in the tray menu (the last 5, at most 64 MiB, in memory only).

Management window ("Manage pins…" in the tray menu, or `manage`):

- On KDE Wayland it is always above the pins, which do not have to step aside for it. It is the same kind of window as they
  are, one layer higher. It therefore has no task bar entry and draws its own title bar: drag that to move the window (also
  to another screen), drag the lower right corner to resize it. The close button, Esc or Alt+F4 close it without affecting the pins.
- It opens on the screen that has the pointer or the focus. After a capture started from it has ended or been cancelled, it
  returns to where it was.
- If it covers more than half of a pin that is new or that you double-click in the list, it moves aside a little.
  Double-clicking a hidden pin shows that one again.
- Like the pins, it steps aside during a capture and while a dialog is open.

Command line (while the background process is running, it carries out these commands):

| Command | Action |
| --- | --- |
| `capture [--copy] [--copy-only] [--include-pins]` | Select and pin / copy as well / only copy / keep existing pins in the picture |
| `pin <image>...`, `paste` | Pin image files or the image on the clipboard |
| `toggle` | Hide all pins; again: show those that were just hidden (pins made in between are not affected) |
| `undo-close` | Reopen the pin closed last |
| `manage` | Open the management window |
| `list [--json]`, `save <number> <file>`, `close <number\|all>` | List, export, close |
| `doctor [--json]` | Report the capture method and the kind of pin windows really in use, the monitors and the shortcuts |
| `install [--no-autostart]`, `uninstall [--purge]` | Set everything up / remove everything, see the previous section |
| `cancel`, `quit`, `clear-session`, `install-desktop`, `uninstall-desktop` | |

Exit codes: 0 success, 1 failure, 2 wrong usage, 3 the background process is not running, 4 a capture is in progress.

**What was cropped away is not gone, and boxes do not change the image.** The program keeps the whole image so that it can be restored: in memory while the pin exists
(also closed ones that can still be reopened), and in the session files if restoring pins is switched on. Copied and saved pictures
do not contain it. To get rid of it for good, copy or save the cropped picture, pin that, and close the first pin.

## Restoring pins that were not closed

"Restore unclosed pins at the next start" is off by default and can be switched on under "Options" in the tray menu. The data
is in `~/.local/share/pindesk/pindesk/session/v1/`.

- Clearing the local session (tray menu, management window or `clear-session`) only deletes files the program wrote there, whose
  names match exactly. Pictures you exported and copies you put into the same folder (such as `…-copy.png`) stay. Nothing is
  written there again during this run, while the "restore" switch itself does not change: saving resumes at the next start. To
  resume at once, untick "Do not save the session during this run" in the tray menu.
  Files that cannot be deleted are listed. If the folder of images cannot be read, or another PinDesk is using the session
  folder, nothing is deleted, the failure is reported and saving goes on as before.
- If the index of the session is damaged, unreadable or from a newer version, nothing there is written or deleted during this
  run, and you are told. When you are sure you do not need it any more, use "Clear local session".
- If single images cannot be read (also when the folder is temporarily inaccessible), they are skipped; the file and its
  record stay and are tried again at the next start. A record is only dropped when its image file certainly does not exist.
- If the record of a pin contains unreasonable values, only those are replaced by defaults; the pin is restored and you are
  told. A position outside the screen is moved back onto it.
- If the same user has two graphical sessions open, only the one started first reads and writes the session folder. The pins of
  the other one stay in memory and are saved once the first one has ended.
- All these messages, and the reason why something could not be written to disk, can be seen again in the management window and
  in `doctor`. If something has not been written, quitting from the tray asks first and `quit` prints the reason. The same goes
  for a last pin that was closed but could not be removed from the session, because it may come back at the next start.

## The two kinds of pin windows

- **Layer surfaces** (KDE Plasma on Wayland with LayerShellQt): every pin is a layer-shell surface. The program itself keeps it on
  top and decides where it is; no KWin rule is needed. During a drag the window that received the button press stays where it is
  and keeps receiving the pointer, so the coordinates are always exact. A shadow window that takes no input follows the pointer,
  and the pin lands where you let go.
- **Ordinary windows** (Windows, macOS, X11, other Wayland desktops, or `PINDESK_LAYER_SHELL=0`): on Windows, macOS and X11 the program keeps
  them on top and positions them itself. On Wayland an ordinary window can do neither: the desktop decides where it appears. To
  keep it on top, use the window menu (Alt+Space) on GNOME, or import `packaging/linux/PinDesk.kwinrule` on KDE (System Settings →
  Window Management → Window Rules → Import). The file has two rules, one for the pins and one for the management window. If you
  imported it earlier, import it again, or pins may cover the management window. In this mode the management window is an
  ordinary window with the system's title bar: a pin you click comes in front of it, and opening it again brings it back to the front.

If a window cannot become a layer surface after all, it is shown and dragged like an ordinary window (the selection then uses
full-screen windows), and `doctor` says so.

## Tests

The unit tests (`ctest`) cover coordinate conversion, cutting the picture per screen, placing pins, the set of pins, turning
and flipping, cropping in a pin, drawing boxes on it, reading and writing the session and images, the notation of shortcuts, the selection, and that every
text has a Chinese translation.
`test_program` starts the real program with a HOME of its own and no desktop. It checks that no data is lost when an export
fails, the index is damaged, a folder cannot be read, coordinates are corrupted, the session is cleared, the program is
uninstalled or two graphical sessions run at the same time.

The desktop tests run in an **isolated, nested KWin** and do not touch the real desktop. They have a D-Bus session of their own, two
virtual screens (1280×800@1.0 and 1280×800@1.5) and a private HOME. What the management window does is checked with only one
screen left, because with a second one KWin moves windows to the empty screen and overlaps would go unnoticed. Input is injected
through KWin's fake-input protocol; what is really on the screen is read back through KWin's screenshot interface and compared
pixel by pixel.

```bash
python3 tests/desktop/run_nested.py
```

```bash
python3 tests/desktop/run_nested.py --restricted
```

```bash
python3 tests/desktop/run_nested.py --real-portal
```

The first command runs all normal scenarios. A stand-in service replaces the screenshot and shortcut portals, and the test plays
the part of the desktop (it reports pressed keys, changes bindings and restarts the portal). In the scenarios whose names begin
with `gnome-`, the stand-in follows the rules of GNOME Shell: it refuses to ask for permission without the focus and remembers
whether the user allowed it.
The second one keeps KWin's permission checks on and verifies that the program falls back to the portal without permission and
gets it after `install-desktop`.
The third one uses no stand-in. It starts the system's own xdg-desktop-portal, KDE's portal backend and KDE's shortcut service in
the nested session, really presses Ctrl+Alt+1 and Ctrl+Alt+2 after `install`, and checks after `uninstall` that the keys are gone
from KDE. It ends the portal's process while the program runs and checks that Ctrl+Alt+1 works again once a new one has started.
It also really presses Alt+F4 on pins and on the selection.
They need `kwin_wayland`, `kscreen-doctor`, `dbus-run-session` and the Python 3 modules `dbus` and `gi`.

On every push that changes more than documents, GitHub compiles the program on macOS, Windows and Debian 13 and keeps the disk image,
the ZIP and the deb for 14 days (`.github/workflows/build.yml`). It runs no tests, unless the workflow is started by hand with "tests"
switched on: then the unit tests except `test_program` run on macOS and Windows, and the packaged program is started once.

Environment variables: `PINDESK_CAPTURE_BACKEND=kwin|portal|qt` forces the capture method, `PINDESK_LAYER_SHELL=0|1` the kind of
pin windows.

## What has not been verified

- **Windows**: version 0.3.0 was compiled on Windows (MSVC 2022 + Qt 6.8.3, single monitor), passed the unit tests,
  built a ZIP package, and was tested on the desktop (background process, tray, management window dodging and selection
  overlay); the Start menu entry, start at login, removal of registry settings and hotkey settings were tested on 0.2.0.
  Mixed-scale multiple monitors, plugging monitors in and out, start at login across a real logout/login and the NSIS
  installer have not been tested on Windows.
- **Cropping, turning and flipping** (0.4.0): tested in the nested KWin at the scales 1.0, 1.475 and 1.5, but not yet by hand on
  a real KDE, GNOME or Windows desktop.
- **Drawing boxes** (0.5.0): tested in the nested KWin at the scales 1.0, 1.475 and 1.5, but not yet by hand on a real KDE, GNOME,
  Windows or macOS desktop.
- **macOS**: compiled on GitHub's machines (macOS 15 and 26), where the unit tests passed too, but never used on a Mac's desktop. On
  Linux the code was checked against stand-ins for Apple's headers, and what the program
  does around it (hotkeys, permission, start through the desktop, `install` and `uninstall`) was run with stand-ins for Apple's functions.
- **X11**: never run.
- **Captures through the real portal**: this path was tested with a stand-in portal that returns the nested KWin's whole desktop.
  Whether the real KDE portal returns a picture of this shape has not been confirmed. Global shortcuts and the registration of the
  program's identity were tested with the real portal (see above).
- **A real desktop session**: the automatic pixel comparisons all run on two nested virtual screens. On a real pair of screens,
  2560×1440@1.0 + 3840×2160@1.475, only a few captures were made by hand (on both screens, through KWin screen by screen) and
  `install` was run (the shortcuts are registered). Plugging monitors in and out and the start at login (which needs a real
  logout and login) have not been tried in a real session; the latter cannot be tested in the nested one either.
- **GNOME**: version 0.3.0 (`install`, global shortcuts, the permission prompt and dual-screen portal capture, the management
  window, tray and session restore) was tested on the GNOME 50 desktop of Ubuntu 26 with two 1.0-scale monitors. Mixed or
  fractional scaling, plugging monitors in and out, and starting at login across a real logout and login have not been tried there.
- **Other Wayland desktops** (Sway, Hyprland and so on): never run.
- **The deb package**: it can be made, and its content and dependencies were checked, but it has not been installed.

## Known limitations

- A selection is made on one screen at a time and cannot span several.
- An image may take up at most 1 GB when decoded; for a larger one you are told that it is too large.
- When the scale of a screen changes, existing pins keep their logical size (they grow and shrink like other windows). Images
  opened later use the scale reported by Qt, which rounds fractional scales; after one capture on that screen the value is exact.
- With ordinary windows, the desktop may close the pins one by one at logout, which looks the same as closing them by hand. Pins
  closed that way therefore stay in the saved session for another 20 seconds.
- A pin can be moved mostly off the screen, but at least 24 logical pixels stay on it so that it can be found again.
- The launcher entry has one name: if the deb is installed and you also run `install` from a build folder, the user's entry
  replaces the system's, and the program in `/usr/bin` loses KWin's permission. `uninstall` removes the user's entry and restores it.
- Global shortcuts are kept by the desktop; the program only proposes default keys at the first registration. If another program
  already has such a key, KDE leaves that action without one and `doctor` lists it as having no key. Choose another one in the
  system settings.
- Without a launcher entry no global shortcuts are registered: the desktop recognises programs by their entry, and when started
  from a terminal the keys would be filed under the terminal program.

## Reference projects

Before starting, the source code of the six projects below was read to compare their behaviour and approaches. The code here was
written from scratch; none of their source code, icons or texts was copied.

| Project | What it is | Licence | What was taken from it |
| --- | --- | --- | --- |
| [SETUNA2](https://github.com/tylearymf/SETUNA2) (the high-DPI version maintained by tylearymf) | Screenshot pinning tool for Windows, C# | MIT, © 2019 tylearymf | The basic use: releasing the button pins the selection in place; a double click folds it into a small piece around that point, another one unfolds it |
| [ScreenCapture](https://github.com/xland/ScreenCapture) | Tool for screenshots, annotations and pins for Windows, C++ | MIT, © 2020–2026 ThorVG Project (as stated in its LICENSE file) | Zooming a pin around the point under the pointer |
| [ScreenRecorder](https://github.com/xland/ScreenRecorder) | Screen recorder for Windows, C++ | MIT, © 2026 liulun | Telling a click from a drag in the selection, so that a shaky hand does not make a capture |
| [LongCapture](https://github.com/xland/LongCapture) | Scrolling screenshot tool for Windows, C++ | MIT, © 2026 liulun | Placing something to the left or right within the work area, used for "move aside" and for avoiding existing pins |
| [Flameshot](https://github.com/flameshot-org/flameshot) | Cross-platform screenshot and annotation tool, C++ / Qt | GPL-3.0-or-later | One capture session for all monitors; pinning, copying and saving can be combined; a single background process |
| [Shutter](https://github.com/shutter-project/shutter) | Screenshot tool for Linux, Perl / GTK | GPL-3.0-or-later | Capturing through the system's portal on Wayland, and letting the user choose again instead of guessing when the target is unclear |

Of their annotations PinDesk only has boxes. Screen recording, scrolling screenshots and recapturing of windows are not implemented.

## Licence

PinDesk is released under the [MIT licence](LICENSE), © 2026 EvangeYu. Every source file has an SPDX header.

It links dynamically to Qt 6 (LGPL-3.0), LayerShellQt (LGPL-3.0-or-later, optional) and libwayland-client (MIT).
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) describes them and what to observe when distributing the program.
