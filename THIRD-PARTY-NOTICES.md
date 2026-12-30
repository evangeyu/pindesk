# Third-party components

English | [简体中文](THIRD-PARTY-NOTICES.zh-CN.md)

PinDesk's own code is released under the [MIT licence](LICENSE). At run time it links dynamically to the libraries
below; the repository contains neither their source code nor their binaries:

| Component | Used for | Licence | Source |
| --- | --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Network; also DBus on Linux) | user interface, images, communication between processes | LGPL-3.0-only (or GPL-2.0 / GPL-3.0 or a commercial licence) | https://www.qt.io/ |
| LayerShellQt | keeps pins on top and at their place on KDE Wayland; linked only by the optional module `libpindesk_layershell.so` | LGPL-3.0-or-later | https://invent.kde.org/plasma/layer-shell-qt |
| libwayland-client | waiting until the compositor has processed a request | MIT | https://wayland.freedesktop.org/ |

The unit tests also use Qt Test (same licence as Qt), which is not distributed with the program.

## When distributing the program

- The **deb package** only depends on the distribution's own Qt, LayerShellQt and libwayland. It does not contain them.
- The **Windows installer** contains Qt's DLLs. Qt is linked dynamically, so users can replace it with a compatible
  build of their own. The full texts of LGPL-3.0 and GPL-3.0 are included (`packaging/windows/licenses/`).
- The **macOS app** contains Qt's frameworks, also linked dynamically and replaceable; the app has to be signed again afterwards
  (`codesign --force --deep --sign - PinDesk.app`). The same licence texts are in `PinDesk.app/Contents/Resources/licenses`.
  The source code of the Qt version included is available from https://download.qt.io/official_releases/qt/.

## Reference projects

The six reference projects listed in the README were only used to compare behaviour
and approaches. None of their source code, icons or texts was copied, so their licences (including the
GPL-3.0-or-later of Flameshot and Shutter) do not apply to this project.
