# Building and using PinDesk on macOS

English | [简体中文](README.zh-CN.md)

**This part has not been used on a Mac yet.** The code was written on Linux from Apple's headers and Qt's source. It compiles on
GitHub's machines with macOS 15 (Xcode 16) and macOS 26 (Xcode 26), and the unit tests passed there. Captures, windows that stay on
top, hotkeys and the permission have never been tried. The list at the end says what to look at.

Every run of the workflow "build" on GitHub keeps a disk image for 14 days, for Apple silicon and Intel. With that nothing has to be
compiled; what is said below under "Signing" about other Macs applies to it.

Needed: macOS 14 or newer, Xcode 15 or newer, CMake, Ninja, and Qt 6.8 for macOS.

```bash
cmake --preset macos-release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/macos
```

```bash
cmake --build --preset macos-release
```

```bash
ctest --preset macos-release
```

An app with Qt inside, which runs without the build folder:

```bash
cmake --install build/macos-release --prefix build/macos-install
```

A disk image (`cpack` runs in the build folder):

```bash
cd build/macos-release && cpack
```

## Setting it up

Drag `PinDesk.app` to the Applications folder, then:

```bash
/Applications/PinDesk.app/Contents/MacOS/PinDesk install
```

This makes the program start at login (`~/Library/LaunchAgents/io.github.pindesk.plist`) and starts it now. Its icon is in the menu
bar; there is none in the Dock. `… uninstall` ends it and removes the start at login, with `--purge` also the settings
(`~/.config/pindesk/pindesk.ini`) and the saved session (`~/Library/Application Support/pindesk/pindesk`). The app itself stays; move
it to the Trash. For the other commands, an alias in `~/.zshrc` is handy:

```bash
alias pindesk=/Applications/PinDesk.app/Contents/MacOS/PinDesk
```

- **Permission**: at the first capture macOS asks whether PinDesk may record the screen. Switch it on under System Settings →
  Privacy & Security → Screen & System Audio Recording, quit PinDesk from its menu and start it again. Without the permission
  macOS only hands out the wallpaper, so the program says what is missing and captures nothing.
- **From a terminal**: macOS gives this permission to the program that started PinDesk, which would be the terminal. A command that
  needs the background process therefore has the desktop start it (`open`). For debugging, `PINDESK_FOREGROUND=1` prevents this.
- **Keys**: ⌘⌥1 captures, ⌘⌥2 shows or hides all pins, ⌘⌥V pins the image on the clipboard (in Finder that is "Move Item Here",
  which PinDesk then takes over). Change or clear them under "Options → Global hotkeys…" in the menu. A key is a place on the US
  keyboard; with another layout, letters and punctuation can be somewhere else. Wherever the documentation says Ctrl, it is ⌘ here,
  and Alt is ⌥.

## Signing

The permission belongs to the signature of the app. Without a certificate the signature changes with every build, and macOS wants
the permission again: remove the old PinDesk entry from the list first. To avoid that while developing, sign with a certificate from
your keychain (whether a self-signed one is enough has not been tried):

```bash
cmake --preset macos-release -DPINDESK_CODESIGN_IDENTITY="name of the certificate"
```

The disk image is not notarised, which takes a paid Apple developer account. On another Mac, macOS 15 refuses to open the app at
first; then allow it under System Settings → Privacy & Security → "Open Anyway". What you build yourself opens normally.

## To check on the first Mac

1. It builds, the unit tests pass, and the app from the disk image runs on its own.
2. The first capture leads to the permission, and nothing is captured without it.
3. A pin appears exactly where it was selected, with the original pixels of a Retina display. The menu bar and the Dock can be selected.
4. After the capture the program you were in has the keyboard again.
5. Pins stay when you change to another program or another desktop (Space), also one made afterwards. Note what happens above a
   full-screen program.
6. ⌘⌥1, ⌘⌥2 and ⌘⌥V work in every program, without the accessibility permission, and can be changed.
7. Moving (also to a second display), zooming, opacity, folding, cropping, turning, copying and saving.
8. Colours: the pin looks like the screen below it, also on a wide-gamut display.
9. `install`, log out and in again, `uninstall`.
