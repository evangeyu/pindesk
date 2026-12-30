# Windows 打包与集成

[English](README.md) | 简体中文

0.2.0 加上这里的 Windows 集成部分，已在 Windows（MSVC 2022 + Qt 6.8.3）下编译并完成桌面端到端实测。
**合入 0.3.0 之后还没有在 Windows 上重新编译和运行过**：0.3.0 改了管理窗口、拖动、卸载和会话清理，这些要重新测。

1. 安装 Qt 6（MSVC 2022 64 位）、CMake、Ninja，以及可选的 NSIS。
2. 在 "x64 Native Tools" 命令行里：
   `cmake --preset windows-release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64`，
   `cmake --build --preset windows-release`，`ctest --preset windows-release`。
3. 部署目录：`cmake --install build\windows-release --prefix build\windows-install`（支持相对路径）。
   打包：在 `build\windows-release` 里运行 `cpack -G ZIP` 或 `cpack -G NSIS`（需已安装 NSIS）。
   安装脚本会把 Qt 运行库和 MSVC 运行库一起带上，安装目录的 `licenses` 里有本项目的许可证、
   第三方说明和 Qt 所用的 LGPL-3.0 / GPL-3.0 全文。

`pindesk install` 会在开始菜单创建 `PinDesk.lnk`、写入当前用户自启动项
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run\PinDesk`，并启动常驻进程；
`pindesk uninstall` 会退出进程并移除上述两项，加 `--purge` 会同时删除注册表设置
`HKCU\Software\pindesk\pindesk` 和 `%LOCALAPPDATA%\pindesk\pindesk\session` 里由程序写的文件（有别的文件就留下）；
两者有一处无法访问，或另一个会话里的 PinDesk 还在使用时，两样都不删。

Windows 上默认不注册任何全局快捷键，可在托盘“选项 → 全局热键…”对话框中设置全部 6 个动作
（也可以在注册表 `HKCU\Software\pindesk\pindesk\hotkeys` 的 `capture`、`toggle`、`paste`、
`capture_copy`、`undo_close`、`manage` 中填写按键，如 `Ctrl+Alt+1`），保存后立即生效。直接改注册表的，重启程序或再运行一次 `pindesk install` 后生效。
字母、数字、空格、回车这类按键必须带 Ctrl、Alt 或 Win，否则它们在别的程序里就不能用了；F1–F24、Print、Pause 可以单独用。
注册失败（比如被 SETUNA2 占用）只会提示，不会抢占。程序不读写 SETUNA2 的任何配置和缓存。
