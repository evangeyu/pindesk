# Packaging and integration on Windows

English | [简体中文](README.zh-CN.md)

Version 0.2.0 with the Windows integration described here was compiled on Windows (MSVC 2022 + Qt 6.8.3) and tested
end to end on the desktop. **It has not been compiled or run on Windows again since it was merged into 0.3.0**, which
changed the management window, dragging, uninstalling and clearing the session. Those need to be tested again.

1. Install Qt 6 (MSVC 2022 64-bit), CMake, Ninja and, optionally, NSIS.
2. In the "x64 Native Tools" command prompt:
   `cmake --preset windows-release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64`,
   `cmake --build --preset windows-release`, `ctest --preset windows-release`.
3. A folder ready to run: `cmake --install build\windows-release --prefix build\windows-install` (relative paths work).
   Packages: run `cpack -G ZIP` or `cpack -G NSIS` (needs NSIS) in `build\windows-release`.
   The install script adds the Qt and MSVC runtime libraries. The `licenses` folder of the installation holds this
   project's licence, the third-party notices and the full texts of the LGPL-3.0 / GPL-3.0 that Qt uses.

`pindesk install` creates `PinDesk.lnk` in the Start menu, sets the program to start when the current user logs in
(`HKCU\Software\Microsoft\Windows\CurrentVersion\Run\PinDesk`) and starts the background process.
`pindesk uninstall` ends the process and removes both. With `--purge` it also deletes the settings in the registry
(`HKCU\Software\pindesk\pindesk`) and the files the program wrote in `%LOCALAPPDATA%\pindesk\pindesk\session` (other
files stay). If one of the two cannot be accessed, or a PinDesk in another session is still using them, neither is deleted.

No global hotkey is registered on Windows by default. All six actions can be given one in the dialog under
"Options → Global hotkeys…" in the tray menu, which takes effect as soon as it is saved. They can also be written to the
registry, in the values `capture`, `toggle`, `paste`, `capture_copy`, `undo_close` and `manage` of
`HKCU\Software\pindesk\pindesk\hotkeys`, for example `Ctrl+Alt+1`; changes made there take effect after a restart of the
program or another `pindesk install`.
Keys such as letters, digits, Space and Enter need Ctrl, Alt or Win, because they would stop working in every other
program otherwise. F1–F24, Print and Pause can be used alone.
When a hotkey cannot be registered (for example because SETUNA2 has it), the program says so and does not take it over.
It never reads or writes any settings or caches of SETUNA2.
