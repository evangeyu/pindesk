# Windows 打包

没有在 Windows 上编译或运行过，下面是按 CMake 配置应有的步骤。

1. 安装 Qt 6（MSVC 2022 64 位）、CMake、Ninja、NSIS。
2. 在 "x64 Native Tools" 命令行里：
   `cmake --preset windows-release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.2\msvc2022_64`，
   `cmake --build --preset windows-release`，`ctest --preset windows-release`。
3. 在 `build\windows-release` 里运行 `cpack -G NSIS`。安装脚本会用 Qt 的部署脚本把 Qt 运行库和 MSVC 运行库一起带上，
   安装目录的 `licenses` 里有本项目的许可证、第三方说明和 Qt 所用的 LGPL-3.0 / GPL-3.0 全文。

Windows 上不注册任何全局快捷键，除非在
`HKCU\Software\pindesk\pindesk` 的 `hotkeys/capture`、`hotkeys/toggle` 里写了按键（如 `Ctrl+Alt+A`）。
注册失败（比如被 SETUNA2 占用）只会提示，不会抢占。程序不读写 SETUNA2 的任何配置和缓存。
