# 在 macOS 上构建和使用 PinDesk

[English](README.md) | 简体中文

**这一部分还没有在 Mac 上用过。** 代码是在 Linux 上照着苹果的头文件和 Qt 的源码写的，在 GitHub 的 macOS 15（Xcode 16）和
macOS 26（Xcode 26）机器上能编译，单元测试也通过了。截图、窗口置顶、热键和授权从来没有试过。文末列出了要看哪些地方。

GitHub 上的 "build" 每次运行都会把磁盘映像保留 14 天，Apple 芯片和 Intel 通用。用它就不必自己编译，下面“签名”里关于别的 Mac 的说明对它同样适用。

需要：macOS 14 或更新、Xcode 15 或更新、CMake、Ninja、macOS 版的 Qt 6.8。

```bash
cmake --preset macos-release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/macos
```

```bash
cmake --build --preset macos-release
```

```bash
ctest --preset macos-release
```

生成自带 Qt、脱离构建目录也能运行的应用：

```bash
cmake --install build/macos-release --prefix build/macos-install
```

生成磁盘映像（在构建目录里运行 `cpack`）：

```bash
cd build/macos-release && cpack
```

## 安装

把 `PinDesk.app` 拖到“应用程序”文件夹，然后：

```bash
/Applications/PinDesk.app/Contents/MacOS/PinDesk install
```

它让程序在登录时自动启动（`~/Library/LaunchAgents/io.github.pindesk.plist`），并立即启动它。图标在菜单栏里，程序坞里没有。
`… uninstall` 结束程序并取消登录时启动；加 `--purge` 还会删除设置（`~/.config/pindesk/pindesk.ini`）和保存的会话
（`~/Library/Application Support/pindesk/pindesk`）。应用本身不会删除，自己移到废纸篓即可。要用其他命令，在 `~/.zshrc` 里加个别名比较方便：

```bash
alias pindesk=/Applications/PinDesk.app/Contents/MacOS/PinDesk
```

- **授权**：第一次截图时，macOS 会问是否允许 PinDesk 录制屏幕。在“系统设置 → 隐私与安全性 → 录屏与系统录音”里打开它，
  再从菜单退出 PinDesk 并重新启动。没有授权时 macOS 只给出壁纸，所以程序会说明缺什么，不会截出一张图来。
- **从终端运行**：macOS 把这个权限算在启动 PinDesk 的那个程序头上，从终端启动就算在终端头上。所以需要常驻进程的命令会让桌面去启动它
  （`open`）。调试时设 `PINDESK_FOREGROUND=1` 可以不这样做。
- **按键**：⌘⌥1 截图，⌘⌥2 显示或隐藏全部贴图，⌘⌥V 贴出剪贴板里的图片（访达里它是“将项目移到这里”，会被 PinDesk 占用）。
  在菜单“选项 → 全局热键…”里修改或清空。按键按美式键盘上的位置算，用别的键盘布局时，字母和标点可能不在同一处。
  文档里写 Ctrl 的地方在这里都是 ⌘，Alt 是 ⌥。

## 签名

权限跟着应用的签名走。没有证书时，每次编译签名都会变，macOS 要重新授权：先把列表里旧的 PinDesk 删掉。
开发时想避免这样，就用钥匙串里的一个证书签名（自签的证书够不够，没有试过）：

```bash
cmake --preset macos-release -DPINDESK_CODESIGN_IDENTITY="证书名称"
```

磁盘映像没有公证，公证要付费的苹果开发者账号。在别的 Mac 上，macOS 15 起第一次会拒绝打开，
要到“系统设置 → 隐私与安全性”里点“仍要打开”。自己编译的可以直接打开。

## 第一次在 Mac 上要看的

1. 能编过，单元测试通过，磁盘映像里的应用能独立运行。
2. 第一次截图会引导去授权，没有授权时不截图。
3. 贴图出现在框选的原位，Retina 屏上是原始像素。菜单栏和程序坞也能框选。
4. 截图结束后，键盘焦点回到原来的程序。
5. 切换到别的程序、别的桌面空间（包括之后新建的），贴图都还在。记录在全屏程序上面的表现。
6. ⌘⌥1、⌘⌥2、⌘⌥V 在任何程序里都有效，不需要“辅助功能”授权，并且能改。
7. 拖动（包括拖到第二块屏）、缩放、透明度、收起、裁剪、旋转、复制、保存。
8. 颜色：贴图和它下面的屏幕看起来一样，广色域屏上也是。
9. `install` 之后注销再登录，再 `uninstall`。
