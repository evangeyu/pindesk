# 自研贴图工具实现方案（SETUNA2 风格 · Linux、Windows 与 macOS · Qt 6）

2026-12-29。依据有三类：`capture/` 下 6 个参考仓库的代码；本机（Debian 13 / KDE Plasma 6.3.6 Wayland）实测；KWin、LayerShellQt、xdg-desktop-portal、Mutter 的上游源码和缺陷库。§3 只列本机跑出来的结果。其余关于各桌面的说法来自上游资料，没有在本机逐条复现，动手时以真机验证为准。

同日修订一：Windows 由可选的 M6 改为目标平台，只有做不到跨平台时才退回 SETUNA2（§1.3）。

同日修订二（范围）：代码已经有了，就是 [pindesk](pindesk/README.zh-CN.md)，以后按本方案在它上面继续做。M2 跳过，M3 只做裁剪、旋转和翻转，M4 不做，M5 只留录屏，M6 macOS 由可选改为要做。录屏和 macOS 的新内容（§7.3、§5.11）依据 Qt 6.8.2 的源码、Qt 和苹果的文档写成，没有实测；手头没有 Mac。

修订三（2026-12-30）：录屏先不做。与它有关的内容全部收进 §7.3，以后恢复时从那里开始。接下来只有 M3 和 M6。

## 0. 结论

- **做什么**：一个常驻托盘的截图贴图工具，Linux、Windows、macOS 用同一套代码。按快捷键，屏幕冻结，框选，松手后截图在原位变成一张置顶小窗（下称“贴图”）。这部分已经完成。接下来加两样：贴图的裁剪、旋转和翻转（M3），macOS 版（M6）。录屏（M5）暂缓。
- **怎么做**：在 pindesk（C++20 / Qt 6 Widgets）上继续，不另起项目。SETUNA2 提供交互和默认按键，Flameshot 提供 Linux 取图的做法。
- **最难的一点已经做成**：Wayland 下让贴图置顶并回到截取的原位。KWin 允许普通进程用 layer-shell 把窗口放到任意坐标，并压在所有普通窗口之上（§3）。没有 layer-shell 的 GNOME 上，贴图是普通窗口，位置和置顶由桌面决定。
- **平台差异收在接口后面**：取图和贴图窗口各一个接口（`CaptureBackend`、`WindowBackend`）。核心逻辑不含平台代码。
- **macOS 需要你提供一台 Mac**：macOS 14 或更新。代码可以先写，编译和验收只能在 Mac 上做（§5.11）。
- **节奏**：先 M3，后 M6。M3 小，而且不依赖新的库；做完再做 M6，裁剪和旋转就可以一次在 Mac 上验收。

### 0.1 现状与本次范围

| 阶段 | 决定 | 状态 |
|---|---|---|
| M0、M1 | 照旧 | 功能已完成，即 pindesk 0.3.0 |
| M2 | 跳过，其余功能暂时不需要 | 其中收缩、贴图管理窗口、可选的重启恢复、找回最近关闭的 5 张、开机自启、安装包已经有了，保留 |
| M3 | 只做裁剪、旋转、翻转 | 代码完成（0.4.0），待真机手动验收 |
| M4 | 不做 | |
| M5 | 只留录屏，先不做 | 暂缓，设计在 §7.3 |
| M6 | macOS，要做 | 代码写完，未在 Mac 上编译 |

各平台实际验证到哪一步，以 [pindesk README 的“没有验证的部分”](pindesk/README.zh-CN.md) 为准。概括起来：KDE Wayland 是本机日常环境；Windows 单屏、GNOME 50 双屏（缩放均为 1.0）由你实测过；X11 没有运行过。

pindesk 的第一版按另一份方案（ChatGPT 的）写成，所以正文里的一些名字与代码不同。`pinscrap` 是当时的暂名。两边不一致时以代码为准：

| 本方案里的名字 | pindesk 里的对应物 |
|---|---|
| `Scrap`、`ScrapState` | `PinState`（[pin_manager.h](pindesk/src/core/pin_manager.h)） |
| `ScrapBook`、`Dustbox` | `PinManager`。最近关闭的贴图最多留 5 张、64 MiB，只在内存里 |
| `ScrapWindow` | `PinWindow`（[pin_window.cpp](pindesk/src/ui/pin_window.cpp)） |
| `ScreenGrabber`、`PinPlacement` | `CaptureBackend`、`WindowBackend` |
| `HotkeyBackend` | Linux 走 GlobalShortcuts Portal，Windows 是 `WinHotkeys` |
| `config.json`、`scraps/`、`dustbox/` | `~/.config/pindesk/pindesk.conf`、`~/.local/share/pindesk/pindesk/session/v1/` |
| `Ctrl+1`、`Ctrl+2` | 默认是 `Ctrl+Alt+1`、`Ctrl+Alt+2`，不与浏览器和 SETUNA2 抢键 |

## 1. 目标与范围

### 1.1 功能清单

| 功能 | 参考来源 | 里程碑 | 状态 |
|---|---|---|---|
| 区域截图：冻结屏幕、放大镜、尺寸提示 | SETUNA2、ScreenCapture | M1 | 已有 |
| 截图原位贴图：无边框、置顶、不进任务栏、所有虚拟桌面可见 | SETUNA2 | M1 | 已有。GNOME 上位置和置顶由桌面决定 |
| 贴图基本操作：拖动、缩放、透明度、复制、保存、关闭、右键菜单 | SETUNA2、ScreenCapture | M1 | 已有 |
| 从剪贴板建贴图；全部隐藏 / 显示 | SETUNA2 | M1 | 已有 |
| 收缩、贴图列表、可选的重启恢复、找回最近关闭的贴图 | SETUNA2 | 原 M2 | 已有 |
| Windows 版 | SETUNA2、ScreenCapture | M1 | 已有。以后每个里程碑同步做 |
| **裁剪、旋转、翻转** | SETUNA2 | **M3** | 代码完成（§6.4），待真机手动验收 |
| 录屏：MP4，系统声音和麦克风，可转 GIF | ScreenRecorder | M5 | 暂缓（§7.3） |
| **macOS 版** | 无 | **M6** | 代码写完，未在 Mac 上编译（§5.11） |

### 1.2 不做的事

- 录屏（M5）暂缓，设计见 §7.3。
- 本期不做，设计留在正文里备查，对应小节开头有标注：
  - 原 M2 的其余部分：样式（动作序列）、改贴图按键、可配置菜单、SETUNA2 的整套默认按键、边框样式、悬停透视、鼠标穿透、跨重启的回收站、窗口吸附、拖入图片文件、设置界面、日文、导入 SETUNA2 的贴图。
  - 原 M3 的其余部分：标注和取色器。
  - M4 长截图。
  - 原 M5 里的其他桌面：wlroots 系的取图、AppImage、Flatpak。
- 不做图床上传、OCR、控件级识别。以后需要时作为独立动作加入。
- 不与 SETUNA2 共用缓存和配置文件。
- 不覆盖锁屏。默认不盖过全屏窗口。Windows 上的差别见 §5.10。

### 1.3 平台目标与退路

| 平台 | 定位 | 说明 |
|---|---|---|
| Linux，KDE Wayland | 必须做到 | 本机环境，每个里程碑都在这里验收 |
| Windows 10 / 11，64 位 | 目标平台 | 同一套代码，用来替代 SETUNA2。每个里程碑都在 Windows 真机上验收 |
| Linux，GNOME Wayland | 支持，贴图不能自动置顶和定位 | M3 的功能同样可用，在你的 Ubuntu 上验收 |
| macOS 14 及以后 | 目标平台 | M6。版本下限的原因见 §5.11 |
| 其他 Linux 桌面 | 能用到什么程度算什么程度 | X11 和 Sway、Hyprland 都没有运行过，本期不专门适配 |

原来的退路是“Windows 的 M0 清单不通过就继续用 SETUNA2”。pindesk 已经在 Windows 上编译和运行过，这条退路不再需要。macOS 也不设退路：某一项在 Mac 上做不到，就如实写进已知限制。

## 2. 关键决策

### 2.1 自研，不 fork Flameshot，不移植 SETUNA2

| 路线 | 现状（读代码所得） | 结论 |
|---|---|---|
| 直接用现成工具 | `flameshot gui --pin --accept-on-select` 已是“框选即贴图”。但 Flameshot 的贴图是普通顶层窗口（[pinwidget.cpp:38](flameshot/src/tools/pin/pinwidget.cpp)，`WindowStaysOnTopHint` 加 `move()`），Wayland 的合成器不理会这两个请求，它的文档让用户自己去写合成器的窗口规则。ksnip 同理，建议改走 XWayland。闭源的 Snipaste 有 Linux 版，更新日志里 Wayland 只提到截图。Spectacle 没有贴图功能。调研中没有找到用 layer-shell 做贴图的现成工具 | 开发期间当过渡用 |
| Fork Flameshot | v15.0.0 之后的主线，Qt 6，约 2.7 万行。Wayland 取图只走 Portal（[screengrabber.cpp:81](flameshot/src/utils/screengrabber.cpp)）。Linux 没有全局热键实现。贴图只是 daemon 里的一个窗口列表，没有管理器。没有长截图和录屏。GPLv3 | 不采用。要改的正是我们要新写的部分（贴图层、Wayland 置顶、管理器），还要长期跟上游合并 |
| 移植 SETUNA2 | .NET Framework 4.7 + WinForms，约 1.9 万行。取图、热键、置顶轮询、分层透明全是 Win32 调用。代码带反编译痕迹，原始授权不清 | 不采用。只对齐行为和默认配置 |
| 自研 | 以贴图管理为核心重新设计。截图加贴图的最小可用版估计 5000 行左右 | **采用** |

### 2.2 技术栈：C++20 + Qt 6 Widgets + CMake

| 方案 | 结论 | 主要原因 |
|---|---|---|
| C++ / Qt 6 Widgets | **采用** | 原生 Wayland，加 LayerShellQt 就能做 layer-shell 贴图。QtDBus 直连 KWin 和 Portal。同一套代码可编 Windows / macOS。Flameshot、Spectacle、ScreenCapture 的 Qt 分支都是这条路 |
| .NET 10 + Avalonia | 不采用 | 本机有 SDK，SETUNA2 也是 C#，但 SETUNA2 是 WinForms 加 GDI+，界面和绘图代码都得重写。Avalonia 在 Linux 上默认走 X11，Wayland 会话里经 XWayland；12.1 起有可选的原生 Wayland 后端，仍在早期，没有 layer-shell。结果是贴图只能走 XWayland，分数缩放屏上会糊 |
| Rust | 不采用 | 本机没有工具链。layer-shell 有库，但菜单、输入法、托盘、设置界面都要自己拼 |
| Go | 不采用 | 没有成熟的“多个无边框半透明窗口加 layer-shell”GUI 方案 |
| Python + PySide6 | 只用于原型 | 没有 LayerShellQt 绑定，常驻内存和启动速度不如 C++ |
| Electron / Tauri | 不采用 | 每张贴图一个 WebView，Wayland 置顶问题同样存在 |

基线版本取 Debian 13 自带的 Qt 6.8.2、LayerShellQt 6.3.4、KF6 6.13。Windows 上用 Qt 官方的 6.8 系列二进制包配 MSVC 2022（64 位），与 Linux 保持同一个次版本。Qt 6.8 支持 Windows 10（1809 及以后）和 Windows 11。

### 2.3 许可与代码复用边界

| 来源 | 许可 | 用法 |
|---|---|---|
| xland 的 ScreenCapture、ScreenRecorder、LongCapture | MIT | 算法和形状代码可以移植，保留版权声明。重点是 [Stitch.cpp](long-capture/Src/Stitch.cpp) 和 ScreenCapture 的 `origin/2.3.3_qt` 分支（Qt 6 版的形状类、贴图窗口） |
| Flameshot、Shutter | GPL-3.0-or-later | 只参考做法，不拷代码。拷了，整个项目就得按 GPLv3 发布 |
| SETUNA2（tylearymf 分支） | MIT，底子来源不清 | 只对齐行为，不拷代码 |
| Qt 6、LayerShellQt、KF6 | LGPL | 动态链接 |

本项目的许可已定为 MIT。

## 3. 本机实测

| 项目 | 结果 |
|---|---|
| 会话 | Debian 13，Plasma 6.3.6，KWin Wayland，Qt 6.8.2，xdg-desktop-portal 1.20.3 加 KDE 后端 |
| 显示器 | DP-2 2560×1440，缩放 1.0，启用。DP-1 3840×2160，缩放 1.475，已连接但当前禁用。混合缩放和分数缩放是你的真实场景 |
| KWin 对普通客户端开放的 Wayland 协议 | 有 `zwlr_layer_shell_v1` v5、`zwlr_data_control_manager_v1` v2、`wp_fractional_scale_manager_v1`、`wp_viewporter`。没有画中画协议、`ext-image-copy-capture`、`wlr-screencopy`、虚拟指针 |
| **layer-shell 贴图探针** | 普通进程创建 `top` 层表面：位置精确等于设定的 margin，负值和超出屏幕也照办；KWin 把它放在 AboveLayer（与面板同层，压住全部普通窗口）；`skipTaskbar`、`skipSwitcher`、`skipPager`、`onAllDesktops` 全为真。改 margin 即移动，`set_size` 即缩放，`set_layer(overlay)` 升到 OverlayLayer |
| 多张贴图的叠放 | 后映射的在上。KWin 脚本 `workspace.raiseWindow()` 可以调整同层顺序 |
| 键盘焦点 | 键盘交互设为 `none` 映射，不抢焦点。切到 `on_demand` 时 KWin 立即把焦点给它。再切回 `none`，它仍是活动窗口 |
| KWin 截图接口 | `org.kde.KWin.ScreenShot2` v4，有 `CaptureScreen`、`CaptureArea`、`CaptureWorkspace`、`CaptureWindow` 等。未在 .desktop 里声明的进程调用，返回“not authorized”。选项有 `native-resolution`、`include-cursor`、`include-decoration`、`include-shadow`，没有后来版本才加的 `hide-caller-windows` |
| KWin 脚本 | 可经 D-Bus 运行时加载、执行、卸载，并用 `callDBus` 回传数据（探针就是这样读回结果的） |
| Portal | Screenshot v2（没有第 3 版才有的 `AvailableTargets` 属性）、ScreenCast v5、GlobalShortcuts v1、RemoteDesktop v2 |
| KDE 接入的现成样板 | Spectacle 的 .desktop 同时用了三样：`X-KDE-Shortcuts=Print,Meta+Shift+S`（各个动作另有自己的一行）注册全局快捷键，并在 `/usr/share/kglobalaccel/` 放了一个指向自己的符号链接；`X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2` 申请截图权限，`X-KDE-Wayland-Interfaces` 申请受限的 Wayland 协议 |
| 剪贴板库 | KF6GuiAddons 6.13 里有 `zwlr_data_control` 的实现，Qt 6.8.2 的 Wayland 插件里没有（查库文件里的符号所得） |
| Portal 截图会落盘 | KDE 的 Portal 后端里有文件名模板 `Screenshot_%2.png` 和时间格式 `yyyyMMdd_hhmmss`（查二进制里的字符串所得） |
| 开发环境 | gcc 14.2、clang、cmake 3.31、ninja、ffmpeg 已装。Qt 开发包一个都没装，Debian 13 的源里全有（§9.1）。`sudo` 需要密码，安装要你自己执行 |

探针是一个零依赖的 Python 脚本：直接按 Wayland 线协议创建 layer-shell 表面，再用只读的 KWin 脚本读回几何和层级。没有截屏。

本节全部是写方案时 Linux 本机的结果。Windows 和 GNOME 后来实测到哪一步，见 §0.1。

当时还要用肉眼确认的几条（拖动是否平滑、点击是否升到最上、菜单能否弹出、缩放屏上的像素对齐）已随 pindesk 的开发处理，结果见它的 README。

## 4. 架构

### 4.1 分层

```text
┌──────────────────────────────────────────────────────────────────┐
│ app       main · 单实例 · 命令行 · 托盘 · 控制器                     │
├──────────────────────────────────────────────────────────────────┤
│ ui        选区覆盖层 · 贴图窗口 · 管理窗口 · 裁剪模式（M3）            │
├──────────────────────────────────────────────────────────────────┤
│ core      PinManager · 坐标换算 · 摆放 · 图像方向（M3）· 界面文字     │
│ storage   图片文件 · 会话                                          │
├──────────────────────────────────────────────────────────────────┤
│ platform  CaptureBackend · WindowBackend                          │
├───────────────────────┬────────────┬──────────────┬──────────────┤
│ linux                 │ qt         │ windows      │ mac（M6）     │
│ KWin D-Bus · Portal   │ 只用 Qt 的  │ Win32 API    │ AppKit       │
│ layer-shell           │ 取图和窗口  │              │ ScreenCapture│
│                       │            │              │ Kit          │
└───────────────────────┴────────────┴──────────────┴──────────────┘
```

规则只有一条：`core`、`ui`、`storage` 不出现任何平台头文件，平台能力全部经 `platform` 的接口注入。现有代码就是这样，核心逻辑因此可以脱离桌面环境做单元测试。

### 4.2 进程模型

- 单进程常驻。第二次启动的进程只负责把命令转给常驻实例，然后退出。三个平台都走 `QLocalServer`（Linux 和 macOS 上是本地套接字，Windows 上是命名管道）。
- 所有入口最终都是同一组命令：`capture`、`pin`、`toggle` 等。全局热键、托盘菜单、命令行只是触发方式不同。因此任何桌面只要能绑定“快捷键执行命令”，就一定能用。

### 4.3 目录结构

下面是 pindesk 现有的目录，标了里程碑的是要新增的：

```text
pindesk/
├── CMakeLists.txt、CMakePresets.json
├── src/
│   ├── app/         cli、controller、ipc、main
│   ├── core/        pin_manager、geometry、placement、screen_layout、shortcut_spec、i18n
│   │                orientation：方向的合成和坐标换算                  （M3）
│   ├── ui/          selection_overlay、selection_session、pin_window、ghost_drag、manage_panel
│   │                pin_crop：裁剪模式                               （M3）
│   ├── storage/     image_files、session_store
│   └── platform/
│       ├── capture_backend.h、window_backend.h、platform.h
│       ├── qt/      qt_screen_capture
│       ├── linux/   kwin_capture、portal_capture、portal_shortcuts、layer_shell_*、desktop_entry
│       ├── windows/ win_hotkeys、win_integration
│       └── mac/     mac_capture、mac_windows、mac_hotkeys、mac_integration（M6）
├── translations/    中文界面文字
├── tests/           单元测试；desktop/ 是嵌套 KWin 里的界面测试
└── packaging/       linux、windows，加 mac                          （M6）
```

## 5. 平台后端

### 5.1 五个接口

> 这是最初的设计。pindesk 把它们并成了 `CaptureBackend` 和 `WindowBackend` 两个，热键和剪贴板没有单独抽象，窗口列表没有做。

```cpp
struct Frame { QImage image; QString screen; QRect logicalGeometry; qreal dpr; };

class ScreenGrabber {                 // 取图
public:
    virtual QFuture<QList<Frame>> grabScreens() = 0;                 // 每屏一帧，设备像素
    virtual QFuture<Frame> grabArea(QScreen*, QRect logical) = 0;    // 长截图轮询用
};

class PinPlacement {                  // 贴图窗口的置顶与定位
public:
    virtual void attach(QWindow*, QScreen*, QPoint topLeft) = 0;     // show() 之前调用
    virtual void move(QWindow*, QScreen*, QPoint topLeft) = 0;
    virtual void raise(QWindow*) = 0;
    virtual void setAboveFullscreen(QWindow*, bool) = 0;
    virtual void setKeyboardFocusable(QWindow*, bool) = 0;
    virtual bool compositorDrivenMove() const = 0;   // true 用 startSystemMove()，false 自己算位移
};

class HotkeyBackend : public QObject {  // 全局热键
public:
    virtual bool bind(const QString& id, const QKeySequence& preferred) = 0;
signals:
    void activated(const QString& id);
};

class WindowLister {                  // 选区吸附用的窗口矩形，自上而下
public:
    virtual QFuture<QList<WindowInfo>> topLevelWindows() = 0;
};

class ClipboardBridge {               // 没有焦点时也能读写剪贴板
public:
    virtual QImage image() = 0;
    virtual void setImage(const QImage&) = 0;
};
```

### 5.2 启动时选后端

Qt 的平台插件是进程级的，必须在创建 `QApplication` 之前决定。`SessionProbe` 只用 libwayland-client 列一遍合成器的全局对象，按能力选，不按桌面名字猜：

```cpp
SessionProbe p = SessionProbe::run();
if (p.wayland && p.has("zwlr_layer_shell_v1"))  qputenv("QT_QPA_PLATFORM", "wayland");  // KDE、wlroots 系
else if (p.wayland && p.xwayland)               qputenv("QT_QPA_PLATFORM", "xcb");      // GNOME：经 XWayland
// 纯 X11、Windows、macOS 用 Qt 默认插件
```

配置项和环境变量 `PINSCRAP_BACKEND` 可以强制指定，便于排障。这段判断只在 Linux 上编译。Windows 固定用 Qt 的 windows 平台插件和 `win/` 后端，没有要选的分支。

### 5.3 后端矩阵

| 接口 | X11 | KDE Wayland（一级支持） | GNOME Wayland（二级） | Sway、Hyprland、niri、COSMIC（二级） |
|---|---|---|---|---|
| 取图 | xcb SHM 抓根窗口 | KWin `ScreenShot2`，不可用时 Portal | ScreenCast Portal 取一帧，不可用时 Screenshot Portal | `ext-image-copy-capture` 或 `wlr-screencopy`，不可用时 Portal |
| 贴图放置 | EWMH 置顶，自己定位 | layer-shell | 经 XWayland 用 EWMH | layer-shell |
| 全局热键 | `XGrabKey` | .desktop 动作的 `X-KDE-Shortcuts`，或 KGlobalAccel | GlobalShortcuts Portal（GNOME 48 起） | 在合成器配置里绑命令行。Hyprland 另有 Portal |
| 窗口列表（吸附用，本期不做） | EWMH | KWin 脚本经 D-Bus 回传 | 无，不提供吸附 | `swaymsg`、`hyprctl` 的 IPC |
| 剪贴板 | Qt 自带 | data-control | Qt 自带（X11 剪贴板，由 XWayland 桥接） | data-control |
| 托盘 | StatusNotifierItem | StatusNotifierItem | 需要 AppIndicator 扩展，否则用 .desktop 动作 | StatusNotifierItem，有没有取决于状态栏 |

一级支持指每个里程碑都在该环境验收。表里 GNOME 和 wlroots 两列是最初的设计：pindesk 在 GNOME 上实际用的是 Screenshot Portal 加普通窗口，没有走 XWayland；wlroots 一列没有做。Windows 按一级支持对待，单列在 §5.10。macOS 单列在 §5.11。

X11 这一列现在主要服务 Xfce、Cinnamon、MATE、i3 这类桌面，以及 GNOME 的 XWayland 路线：Plasma 6.8 和 GNOME 50 起已经没有 X11 会话。本机的 Plasma 6.3.6 还装着 kwin-x11，可以用来测这一列。

### 5.4 贴图窗口

**KDE Wayland 和 wlroots 系：每张贴图一个 layer-shell 表面。** 用 LayerShellQt 把 QWidget 的窗口变成 layer surface，同进程里的设置窗口仍是普通窗口：

```cpp
w->winId();                                                    // 先建出 QWindow，这时还没有 Wayland 表面
w->windowHandle()->setScreen(screen);                          // 贴图所在的屏。表面建好后不能换屏
auto *ls = LayerShellQt::Window::get(w->windowHandle());       // 必须在 show() 之前
ls->setLayer(LayerShellQt::Window::LayerTop);                  // 选项“盖过全屏”时用 LayerOverlay
ls->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorLeft});
ls->setMargins({x, y, 0, 0});                                  // 相对所在屏左上角，逻辑坐标，可为负
ls->setExclusiveZone(-1);                                      // 不避让面板，坐标即屏幕坐标
ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
ls->setScope(QStringLiteral("pinscrap-pin"));                  // 自定义名字，原因见下表
w->show();
```

| 问题 | 做法 |
|---|---|
| 回到原位 | 选区在覆盖层里的坐标直接当 margin，不需要全局坐标 |
| 层级 | `top` 层在 KWin 里是 AboveLayer，与“保持在上”的窗口和面板同层：压住全部普通窗口，低于活动的全屏窗口和菜单弹层。Sway、Hyprland、niri 的 `top` 层同样在全屏窗口之下。`overlay` 层高于一切，连别的程序的菜单、通知和音量提示也盖住，所以只给“盖过全屏”这个选项用 |
| 拖动 | layer 表面不能用 `startSystemMove()`，自己算位移。方案 A：把“当前指针位置减按下位置”累加到 margin，并用帧回调节流，上一次提交呈现后才发下一次。LayerShellQt 6.3 的 `setMargins()` 只发请求，不提交表面，每次改完要触发一次重绘才生效。方案 B：按下后把图画到一张临时的全屏透明覆盖层上跟随指针，松手再把真表面移过去。指针事件因隐式抓取仍发给原表面，原表面不动，坐标稳定。两种做法都有先例：wayscriber 在 KWin 上拖 layer-shell 工具条，自带 12 毫秒节流和拖动预览。M0 实测后二选一 |
| 跨屏 | 落点中心在另一块屏时，在那块屏上重建表面 |
| 点击提升 | KWin：按 6.3 的源码，点击 layer 表面会执行默认的“激活、提升并传递点击”，同层内自动升到最上，表面不接受焦点时也一样，M0 确认。协议没有规定同层内的顺序，其他合成器不保证。兜底是在原位重建表面，因为后映射的在上：先建新的，首帧呈现后再销毁旧的，避免闪烁。KDE 上还可以调 KWin 脚本的 `raiseWindow()`，已实测 |
| 隐藏与显示 | 隐藏即销毁表面，显示即新建，不复用已取消映射的表面。KWin 对“同一个表面取消映射后再映射”有未修复的缺陷（KDE bug 503121）。Qt 的 `hide()` 和 `show()` 本来就是销毁重建，不受影响。切换 `top` 与 `overlay` 层也用重建，不用 `set_layer` |
| 键盘焦点 | 映射时用 `None`，不抢焦点。用户点击贴图时切到 `OnDemand`，失焦后切回。截图后新建的那张直接 `OnDemand`，与 SETUNA2“新贴图即活动窗口”一致 |
| 透明度 | Qt 在 Wayland 上不支持 `setWindowOpacity()`。统一在绘制时乘 alpha，各平台行为一致 |
| 鼠标穿透 | 两件事分开做。平时用 `setMask()` 把输入区域限制在图像矩形内。穿透模式给窗口加 `Qt::WindowTransparentForInput` 标志，Qt 这时发一个空的输入区域，点击全部落到底下的窗口。不能用空的 `setMask()` 代替：没有这个标志时，Qt 把空蒙版还原成默认的整块输入区域，窗口照样收点击。运行中切换用 `windowHandle()->setFlag()`，不用 `QWidget::setWindowFlags()`，后者会先把窗口藏起来；新建窗口时按 `ScrapState.clickThrough` 在 `show()` 之前设好。Qt 6.8.2 在这两处都只发请求，不提交表面，改完要触发一次重绘才生效，与上面改 margin 的情况相同。穿透中的贴图收不到点击，要从托盘菜单或贴图列表里关掉穿透 |
| 任务栏、Alt+Tab、概览 | KWin 对 layer 表面固定设置了跳过任务栏、切换器和分页器（§3 实测），概览也不列出这类窗口。不需要窗口规则或脚本 |
| scope 取名 | KWin 按 scope 推断窗口类型，`dock`、`notification`、`tooltip`、`on-screen-display`、`splash`、`utility` 这些名字各有含义。用不撞这些词的自定义名字 |

**X11，包括 GNOME 的 XWayland 模式**：`Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint`，`_NET_WM_DESKTOP` 设为所有桌面，`move()` 定位，拖动直接用全局坐标。Mutter 对 XWayland 客户端照常执行置顶、跳过任务栏和客户端指定的位置（读 Mutter 源码所得）。限制在缩放：按 Mutter 设置项的说明，XWayland 的缩放系数取整数，125%、150% 这类分数缩放下贴图多半会被重采样，没有实测。pindesk 没有走这条路。

**兜底**：既没有 layer-shell 也没有 XWayland 时，贴图退化成普通窗口，用 `startSystemMove()` 拖动，位置和置顶交给用户的窗口规则。启动时明确提示。

### 5.5 取图

| 后端 | 做法 | 备注 |
|---|---|---|
| KWin | 每块屏调一次 `ScreenShot2.CaptureScreen(屏幕名, {"native-resolution": true}, 管道fd)`。KWin 把原始像素写进管道，返回宽、高、格式、缩放，直接包成 `QImage` | 没有 PNG 编解码，是最快的路径。要授权，细节见表后 |
| Portal 截图 | `org.freedesktop.portal.Screenshot`，`interactive=false`，不传 `target`。得到整个桌面的 PNG，按各屏几何切开 | 通用兜底。慢，而且有副作用。副作用和接口版本的差别都见表后 |
| Portal 录屏取一帧 | 用 ScreenCast Portal 开一个会话，从 PipeWire 流里取一帧就关掉 | GNOME 上的首选，不闪屏也不落盘。第一次由用户选屏幕并同意，之后凭 `restore_token` 不再弹框。本期不做 |
| X11 | `xcb_shm_get_image` 抓根窗口 | 也可以先用 `QScreen::grabWindow(0)` |
| wlroots 系 | `ext-image-copy-capture-v1`，老版本用 `wlr-screencopy` | 本期不做。KDE 已表示不实现这个协议，所以 KDE 上只有前两条路 |

KWin 直连的要点如下，来自 KWin 6.3 的源码和 KDE 论坛，由 M0 第 1 项验证：

- **授权**：KWin 取调用进程的 `/proc/<pid>/exe`，要求它等于某个 .desktop 里 `Exec=` 第一个词指向的文件，并且这个 .desktop 写了 `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2`。正式安装自然满足。开发期在 `~/.local/share/applications/` 放一个 .desktop，`Exec=` 写构建产物的绝对路径。AppImage 每次挂载的路径不同，对不上，会退到 Portal。按 KWin 的提交记录，Plasma 6.8 起不再做这项检查。
- **读数据**：应答里有宽、高、每行字节数、`QImage` 格式号和缩放。像素在应答之后由 KWin 的工作线程写进管道，没有文件头。要用非阻塞方式一直读到 EOF，有用户在 1440p 下用阻塞读遇到过卡死。KWin 开发者量过，管道拷贝一帧是 4 到 13 毫秒。
- **贴图入镜**：本机的 Plasma 6.3 截到的画面包含我们自己的贴图。Plasma 6.6 起多了 `hide-caller-windows` 选项，默认把调用者自己的窗口排除在外，到时按“截图前隐藏贴图”这个设置显式传值。

Portal 截图的副作用：KDE 的后端会在图片目录留下一个 `Screenshot_日期_时间.png`；GNOME 的后端每次闪屏、响快门声，也落盘。取完要把这个文件删掉。它还要把 PNG 编码再解码一遍，不适合连续取帧。

Portal 截图接口的版本：上游文档现在写的是第 3 版，比本机的第 2 版多两样东西。一是 `Screenshot` 的 `target` 选项，一次只能给一个值：1 整个屏幕，2 用户选的窗口，4 用户选的区域，8 当前活动窗口。二是 `AvailableTargets` 属性，用位掩码列出后端支持哪几种。`target` 随 xdg-desktop-portal 1.21.2 加入，本机是 1.20.3（§3）。它对本方案的影响有两点：

- 主流程不变，仍然不传 `target`。我们要的是各屏的整幅画面，再由自己的覆盖层框选，这样才知道选区在屏幕上的位置。按文档，不传 `target` 时新版保持原来的行为，所以现在的写法在新旧版本上都能用。多屏时 `target=1` 取的是哪一块屏，文档没有说，所以也不显式传它。
- `target=4` 不能代替我们的覆盖层。应答里只有图片的 `uri`，没有选区的坐标，贴图回不到原位。它只当最后的降级：整幅桌面图切不准时，改由桌面自己框选，贴图放在光标处。用之前先读 `version` 和 `AvailableTargets`，确认后端支持。

Portal 把权限和 `restore_token` 按应用 ID 保存。非沙箱程序的 ID 取自它所在的 systemd 作用域名（`app-<ID>-<随机数>.scope`），从终端启动时拿到的是终端的 ID 或者空串。xdg-desktop-portal 1.20（本机版本）提供 `org.freedesktop.host.portal.Registry.Register`：在一条 D-Bus 连接上、任何 Portal 调用之前调一次，声明自己的 ID，前提是装了同名的 .desktop。Qt 6.10.1 起自动注册。Debian 13 的 6.8.2 不会，而且它在创建 `QGuiApplication` 时已经用默认连接访问过 Portal，所以我们的 Portal 调用全部走一条单独的 D-Bus 连接，并在上面先注册。“单独开一条连接”是按文档推出来的做法，接 Portal 时先验证。

### 5.6 全局热键

- X11：`XGrabKey`，自己写约 150 行，要处理 NumLock 和 CapsLock 的修饰位组合。
- KDE 有两种办法，X11 和 Wayland 会话都适用，注册后的快捷键都出现在系统设置里，用户可以改。
  - 零代码：在 .desktop 和它的各个动作里写 `X-KDE-Shortcuts=Ctrl+1` 这样的行，再把这个 .desktop 链接进 `kglobalaccel/` 数据目录，KDE 就把它注册成全局快捷键，触发时执行对应的动作。Spectacle 的 Print 键就是这样来的：本机的 `/usr/share/kglobalaccel/org.kde.spectacle.desktop` 是指向它 .desktop 的符号链接。M1 先用这种。
  - 要在本程序的设置界面里改键：链接 KF6GlobalAccel，调 `KGlobalAccel::setGlobalShortcut()`。
- 其他 Wayland 桌面：GlobalShortcuts Portal。先 `CreateSession`，再 `BindShortcuts`，然后监听 `Activated` 信号，由桌面弹窗让用户确认按键。GNOME 48 起和 Hyprland 支持它，Sway 用的 xdg-desktop-portal-wlr 和 COSMIC 不支持。KDE 也有实现，但 Plasma 6.3 及以前每次绑定都会打开系统设置的快捷键页，所以 KDE 不走这条路。xdg-desktop-portal 1.21 起这个接口要求程序有合法的应用 ID，注册办法见 §5.5 末尾。
- 永远保留命令行入口。上面都不可用时，在桌面或合成器的快捷键设置里绑 `pinscrap capture`。

### 5.7 窗口列表（选区吸附）

> 本期不做，留作以后参考。

- X11：`_NET_CLIENT_LIST_STACKING` 加各窗口几何，扣掉 `_GTK_FRAME_EXTENTS` 的阴影。
- KDE Wayland：截图开始时加载一段只读 KWin 脚本，遍历 `workspace.stackingOrder`，用 `callDBus` 把矩形传回来，随即卸载。与取图并行，结果晚到时吸附晚一点生效。
- Sway 和 Hyprland：读它们的 IPC。GNOME 没有可用接口，不提供吸附。

### 5.8 剪贴板与托盘

- 贴图获得焦点后复制，各平台都没有问题。
- “从剪贴板贴图”由热键或托盘触发时，程序没有焦点。Wayland 的普通剪贴板协议这时读不到数据，KDE 和 wlroots 系用 data-control 协议绕过。GNOME 的 Mutter 没有这个协议，那里走 X11 剪贴板，没有焦点时能否读到没有验证。
- KDE 上直接用 KF6GuiAddons 的 `KSystemClipboard`，它先试 data-control，不行再退回 `QClipboard`。data-control 有新旧两种协议（`zwlr_` 和 `ext_`）：KWin 6.3 只有旧的，6.4 两种都有，6.5 起只有新的。系统自带的 KGuiAddons 总是与 KWin 配套，所以 deb 包链接系统库就行。以后要支持 wlroots 系和 AppImage 时，另写一个两种协议都会说的小客户端，不依赖 KF6。
- 往剪贴板放图时，只挂预先编码好的 `image/png` 字节，不用 `setImage()`。后者会把 Qt 能写的所有图片格式都挂出去，对方要哪种就现场编码，再一次性阻塞写出。大图复制失败有一个已知的 KDE bug（509065），报告于 Plasma 6.3.6，按记录到 KF 6.22 才修，本机是 6.13。M0 用一张 4K 图实测。
- 托盘用 `QSystemTrayIcon`。没有托盘的桌面靠 .desktop 的 `Actions=` 和命令行操作，功能不依赖托盘。

### 5.9 多屏与缩放

1. 图像一律按设备像素保存，同时记下截取时所在屏的缩放。显示尺寸等于像素数除以当前屏缩放再乘用户倍率。
2. 每块屏单独取图，单独一个覆盖层。选区不跨屏，SETUNA2 和 Flameshot 也是这样。
3. 选区换算成图像坐标时，用“图像像素宽 ÷ 覆盖层逻辑宽”的实际比值，不用名义缩放。分数缩放下两者会差出 1 个像素。
4. 贴图绘制时给 `QImage` 设 `devicePixelRatio`，保证 1:1 贴到设备像素。拖到另一块缩放不同的屏上，默认保持物理像素 1:1。
5. 分数缩放下合成器会把表面位置取整到设备像素，贴图位置可能有 1 个设备像素以内的偏差。M0 用棋盘格测试图量出实际偏差，再决定是否在表面内部做补偿。

### 5.10 Windows 后端

Windows 只有一套后端，不用像 Linux 那样按桌面分支。下面的做法来自 Qt 6.8.2 的源码、Qt 和 Win32 的文档、参考仓库的代码，写的时候没有实测。pindesk 后来在 Windows 单屏上编译和运行过，多屏混合缩放等仍未实测（§0.1）。

| 接口 | 做法 | 依据和备注 |
|---|---|---|
| 取图 | 每块屏调一次 `QScreen::grabWindow(0)`，得到设备像素的图，并带上该屏的缩放。实现放在 `QtScreenGrabber` 里，与 X11 的简易路径共用 | Qt 的 Windows 插件在这里调 GDI 的 `BitBlt`，标志是 `SRCCOPY \| CAPTUREBLT`，分层窗口（包括我们自己的贴图）也截得到。SETUNA2（[CaptureForm.cs](setuna2/SETUNA/Main/CaptureForm.cs)）和 ScreenCapture（[Raster.cpp](ScreenCapture/Src/Raster.cpp)）用的是同一个调用、同样的标志。不够快或遇到取不到的画面时，换 DXGI 桌面复制 |
| 贴图放置 | 窗口标志与 X11 相同：`Qt::Tool \| Qt::FramelessWindowHint \| Qt::WindowStaysOnTopHint`。定位用“所在屏的左上角加屏内坐标”，拖动自己算位移 | Qt 给无边框顶层窗口用 `WS_POPUP`，给 `Qt::Tool` 加 `WS_EX_TOOLWINDOW`，置顶是调 `SetWindowPos(HWND_TOPMOST)`。SETUNA2 的贴图窗口同样是置顶、不进任务栏（[ScrapBase.Designer.cs](setuna2/SETUNA/Main/ScrapBase.Designer.cs)） |
| 全局热键 | `RegisterHotKey`，带 `MOD_NOREPEAT`，用 Qt 的原生事件过滤器收 `WM_HOTKEY` | 同一个组合键被别的程序注册过，再注册就失败。SETUNA2 也用 `RegisterHotKey`（[SetunaOption.cs](setuna2/SETUNA/Main/Option/SetunaOption.cs)），它开着时 `Ctrl+1` 和 `Ctrl+2` 已被占用。注册失败时提示先退出 SETUNA2，或者改键 |
| 窗口列表 | `EnumWindows` 自上而下遍历，跳过不可见和被系统隐藏（cloaked）的窗口，用 `DwmGetWindowAttribute(DWMWA_EXTENDED_FRAME_BOUNDS)` 取不含阴影的矩形 | 本期不做。ScreenCapture 的 [WindowHighlight.cpp](ScreenCapture/Src/WindowHighlight.cpp) 就是这个写法，MIT，可以移植 |
| 剪贴板 | Qt 自带的 `QClipboard`。放图用 `QMimeData::setImageData()`，不沿用 §5.8 那条“只挂 PNG 字节”的规则 | Windows 程序普遍读 DIB 格式。Qt 的 Windows 插件只对图像数据生成 `CF_DIB`，带透明通道时再加 `CF_DIBV5`；只挂一份 `image/png` 字节，它不会替我们生成 DIB |
| 托盘、单实例、自启 | `QSystemTrayIcon`；`QLocalServer`（命名管道）；当前用户注册表的 `Run` 键 | 都是 Qt 或系统自带的能力，没有额外依赖 |

- **缩放**：Qt 6 在 Windows 上默认按显示器感知缩放（Per-Monitor V2），系统设成 125%、150% 时 `devicePixelRatio` 就是 1.25、1.5，不取整。§5.9 的规则原样适用。分数缩放下 Qt 的窗口坐标是整数的逻辑像素，换回物理像素可能差 1 个像素。要逐像素回到原位，`WinPlacement` 就绕过 Qt，直接用物理像素调 `SetWindowPos`。M0 用棋盘格测试图定。
- **叠放**：置顶窗口之间仍按各自的叠放顺序排，别的置顶窗口可能盖住贴图。SETUNA2 的办法是每 500 毫秒查一次前台窗口，发现别的程序的窗口排到了贴图上面并且与贴图相交，就把全部贴图按顺序重新置顶（[LayerManager.cs](setuna2/SETUNA/Main/Layer/LayerManager.cs)，有开关）。本期不做。
- **全屏窗口**：Linux 上 `top` 层的贴图默认在全屏窗口之下（§5.4）。Windows 的置顶窗口在所有非置顶窗口之上，普通的全屏窗口也会被贴图盖住，SETUNA2 用的是同一个置顶机制。要做到“默认不盖过全屏”，得自己检测前台窗口是否全屏，再把贴图藏起来。本期不做。
- **虚拟桌面**：按微软的文档，每个窗口都属于某一个虚拟桌面。不进任务栏的贴图窗口在切换桌面后还在不在，文档没有说。M0 记录实际表现，以 SETUNA2 的表现为准。
- **透明度和穿透**：仍然在绘制时乘 alpha（§5.4），窗口设 `WA_TranslucentBackground`。穿透与 §5.4 一样用 `Qt::WindowTransparentForInput`，Qt 的 Windows 插件把它变成 `WS_EX_LAYERED | WS_EX_TRANSPARENT`。
- **数据位置**：路径一律经 `QStandardPaths` 取，不写死。Windows 上数据和配置都落在 `%LOCALAPPDATA%\pinscrap\`。
- **命令行**：Windows 的图形程序默认不连控制台。`scraps list` 这类要打印结果的命令，启动时用 `AttachConsole` 接到父进程的控制台。
- **与 SETUNA2 的关系**：两者各用各的目录，可以同时装着。SETUNA2 的缓存在 `%LOCALAPPDATA%\SETUNA\`，每张贴图一个子目录，里面是 `Image.png` 和 `Info.json`（[CacheManager.cs](setuna2/SETUNA/Main/Cache/CacheManager.cs)、[CacheItem.cs](setuna2/SETUNA/Main/Cache/CacheItem.cs)）。原计划有一次性的只读导入，本期不做：读出图和位置，建成本工具的贴图，不改它的文件。不做双向共用，因为 SETUNA2 保存时只写它自己的 4 个字段，别的程序加进去的内容会被丢掉。

### 5.11 macOS 后端（M6）

依据是 Qt 6.8.2 的 cocoa 插件源码、Qt 和苹果的文档，**都没有实测**。系统要求定为 macOS 14 或更新：Qt 6.8 本身支持到 macOS 12，但单帧取图用的 `SCScreenshotManager` 从 14 才有。

| 能力 | 做法 | 依据和备注 |
|---|---|---|
| 取图 | ScreenCaptureKit 的 `SCScreenshotManager`，每块屏取一帧 | 不用 `QScreen::grabWindow()`：Qt 6.8.2 在这里调 `CGDisplayCreateImageForRect`，macOS 15 的 SDK 已把它标为废弃不可用 |
| 贴图置顶 | 沿用现有标志 `Qt::Tool` 加 `WindowStaysOnTopHint`，再设 `Qt::WA_MacAlwaysShowToolWindow` | Qt 把置顶映射成 `NSModalPanelWindowLevel`。不设后一个属性，程序一失去焦点，`Qt::Tool` 窗口就会隐藏 |
| 所有桌面空间可见 | 对原生窗口设 `collectionBehavior`，含 `canJoinAllSpaces` 和 `fullScreenAuxiliary` | Qt 6.8.2 不设前一项，要写少量 Objective-C++。论坛有人反映对之后新建的空间不生效，真机确认 |
| 定位和拖动 | 与 Windows 相同：全局坐标，自己算位移 | 没有 Wayland 的定位限制 |
| 选区覆盖层 | 每屏一个无边框窗口，层级要高过菜单栏和程序坞 | 具体用哪个层级，真机定 |
| 全局热键 | Carbon 的 `RegisterEventHotKey`；设置窗口沿用 Windows 版那一个 | Qt 在 macOS 上把 `Ctrl` 当作 ⌘，默认键就是 ⌘⌥1、⌘⌥2、⌘⌥V。是否完全不需要“辅助功能”授权，没有查到官方说法，真机确认 |
| 托盘、自启、单实例 | `QSystemTrayIcon`（菜单栏图标）；`~/Library/LaunchAgents/` 里放一个 plist；`QLocalServer` | 应用包里设 `LSUIElement`，不在程序坞显示图标。`pindesk install` 和 `uninstall` 照样一条命令装卸 |

- **授权**：取图要“屏幕录制”权限，在系统设置里打开，打开后一般要重启程序。第一次截图时检查权限，没有就打开对应的设置页并说明原因，不能截出一张只有壁纸的图。
- **从终端启动**：macOS 把“屏幕录制”权限算在启动它的程序头上，从终端启动就算终端的。所以命令行需要常驻进程时，用 `open` 让桌面去启动应用包（调试时设 `PINDESK_FOREGROUND=1` 关掉）。
- **设置文件**：用 `~/.config/pindesk/pindesk.ini`，不用系统的偏好设置。后者有服务缓存，删了文件还会回来，`uninstall --purge` 清不干净。
- **签名**：权限跟着代码签名走。临时签名（ad-hoc）的程序每次重新编译都会被当成新程序，要重新授权。开发时用一个固定的签名证书；自签的证书够不够，真机确认。
- **分发**：自己编译自己用不受影响。给别人下载的包如果没有公证，macOS 15 起不能再按住 Control 点开绕过，要到“隐私与安全性”里点“仍要打开”。公证要付费的苹果开发者账号，本期不做。
- **构建**：Xcode 15 或更新，Qt 6.8 系列，与 Windows 保持同一个次版本。用 `macdeployqt` 收齐运行库，`cpack` 出 `.dmg`。

## 6. 核心模块

### 6.1 截图流程

```text
空闲 ──触发──▶ 取图 ──各屏帧到齐──▶ 框选 ──松手──▶ 快速模式：直接生成贴图 ──▶ 空闲
                                      │            调整模式：调整选区 ──▶ 贴图 / 复制 / 保存
                                      └──Esc、右键、选区太小──▶ 取消
```

- 两种模式共用一个覆盖层，区别只是松手后是否停留。
- 覆盖层在 KDE Wayland 上是 layer surface，在 GNOME、X11 和 Windows 上是全屏无边框窗口。
- 放大镜从冻结的那一帧取像素。
- 截图时已有的贴图默认先让开，`--include-pins` 让它们留在画面里。Plasma 6.6 起 KWin 默认不把调用者自己的窗口截进去，到时要显式传参才能保持后一种行为（§5.5）。

### 6.2 数据模型

`PinState` 现有的字段不动，M3 加三个：

```cpp
struct PinState {
    QUuid id;
    QImage image;              // 原图，设备像素。裁剪和旋转都不改它
    QSizeF baseSize;           // 整张原图在 100% 时的逻辑尺寸，含义不变
    double zoom, opacity;
    bool compact;  QPointF compactAnchorPx;
    QString screenName;  QPoint pos;  bool hasPos;  QSize screenSize;
    int order;

    // M3 新增
    QRect crop;                // 原图像素坐标，空表示整张
    int rotation = 0;          // 顺时针 0、90、180、270
    bool mirrored = false;     // 先左右镜像，再旋转
};
```

- **原图始终保留**。显示用的图由“裁剪 → 镜像 → 旋转”算出，三步都只搬像素，不重采样，所以转多少次都不会变糊，也随时能恢复原图。算出的结果缓存，只在这三个字段变化时重算。
- **八种方向用两个字段就够**，不存“水平翻转、垂直翻转、角度”三个互相重叠的量。用户看到的是当前画面，操作按当前画面合成：

  | 操作 | 新的 `rotation` | 新的 `mirrored` |
  |---|---|---|
  | 顺时针转 90° | `rotation + 90` | 不变 |
  | 水平翻转 | `-rotation` | 取反 |
  | 垂直翻转 | `180 - rotation` | 取反 |

  角度都对 360 取余。
- **显示尺寸**从 `baseSize` 按裁剪比例算出，转了 90° 或 270° 就交换宽高。`fullSize()` 改成返回这个结果，用到它的摆放、收缩、跨屏代码不用各自处理。
- **坐标换算**集中在 `core/orientation`：画面上的点换到原图、原图上的点换到画面。裁剪框和 `compactAnchorPx` 都存原图坐标，经它换算。
- **会话文件仍是第 1 版**，每张贴图多几个可选字段。旧文件缺这些字段就按“没裁剪、没旋转”读。新文件给 0.3.0 读，会显示未裁剪的原图，不会丢图。读入时检查裁剪框在原图范围内、角度是四个值之一，不合格就用默认值并提示，与现有字段的处理一样。

### 6.3 样式与动作

> 本期不做，留作以后参考。M3 的三个动作直接写成菜单项和按键，不引入样式引擎。

SETUNA2 的“样式”是一串有序动作加一组按键。这里照搬这个模型，配置用 JSON：

```json
{
  "styles": [
    {"id": "copy",      "name": "复制",        "keys": ["Ctrl+C"], "actions": [{"type": "copy", "source": true}]},
    {"id": "cut",       "name": "剪切",        "keys": ["Ctrl+X"], "actions": [{"type": "copy", "source": true}, {"type": "close"}]},
    {"id": "scale-up",  "name": "放大 10%",    "keys": ["Alt+Up"], "actions": [{"type": "scale", "mode": "relative", "value": 10}]},
    {"id": "on-create", "name": "基本自动操作", "actions": [{"type": "border", "style": "solid", "width": 1}, {"type": "opacity", "value": 95}]},
    {"id": "compact",   "name": "收缩",        "actions": [{"type": "compact", "opacity": 80}]}
  ],
  "bindings": {
    "onCreate": "on-create", "doubleClick": "compact", "wheel": "zoom", "ctrlWheel": "opacity",
    "contextMenu": ["close", "-", "scrap-list", "dustbox", "-", "copy", "cut", "paste", "save", "-", "scale-50", "scale-100", "scale-150"]
  }
}
```

| 动作类型 | 参数 | 对应 SETUNA2 |
|---|---|---|
| `move` | dx、dy | CMoveStyleItem |
| `scale` | 绝对或相对、值、插值方式 | CScaleStyleItem |
| `opacity` | 绝对或相对、值 | COpacityStyleItem |
| `border` | 样式、宽度、颜色 | CMarginStyleItem |
| `rotate` | 角度、水平翻转、垂直翻转 | CRotateStyleItem |
| `copy` | 原图或带边框 | CCopyStyleItem |
| `paste` | 无 | CPasteStyleItem |
| `save` | 格式、目录、命名规则、重名处理、质量 | CImagePng、Jpeg、Bmp |
| `compact` | 透明度、边线 | CCompactStyleItem |
| `trim` | 无 | CTrimStyleItem |
| `close` | 无，终止后续动作 | CCloseStyleItem |
| `wait`、`invert`、`edit` | 毫秒；无；无 | SETUNA2 里有类但没注册的 Timer、ToneReverse、Paint |
| 内置命令 | 贴图列表、回收站、清空回收站、截图、选项、退出、全部关闭、全部隐藏、全部显示 | CPreStyles |

动作按顺序异步执行，前一个完成后才执行下一个，`wait` 和保存对话框不会卡住界面。

### 6.4 贴图窗口

拖动、缩放、透明度、收缩（双击）、悬停按钮、右键菜单都已经有了。M3 加裁剪、旋转和翻转。

**入口**：右键菜单加“裁剪…”“顺时针旋转 90°”“水平翻转”“垂直翻转”，改动过的贴图另有一项“恢复原图”。按键沿用 SETUNA2 的 `T`、`R`、`Alt+H`、`Alt+V`，贴图有焦点时生效，与现有的 `Esc`、`Ctrl+C` 等不冲突。

**裁剪模式**

- 就在贴图窗口里进行：框外变暗，四条边和四个角可以拖，框内按住可以整体移动，旁边显示裁剪后的像素尺寸。
- 方向键把整个框移 1 个原图像素，加 `Shift` 改大小，加 `Ctrl` 每次 10 个像素，与截图选区的调整方式相同。
- `Enter` 或双击确认，`Esc` 或右键取消。**裁剪模式里的 `Esc` 只退出裁剪，不关闭贴图**；双击也不触发收缩。
- 已经裁过的贴图再按 `T`，从当前画面继续裁。要找回裁掉的部分，用“恢复原图”。
- 收缩状态下先还原再进入。裁剪期间不响应滚轮缩放。最小尺寸与截图选区相同。
- 确认后，留下的画面停在屏幕上原来的位置，即窗口左上角移到裁剪框的左上角。GNOME 上窗口不能自己定位，只改大小。

**旋转和翻转**

- 以贴图中心为准转，转完如果出了屏幕，用现有的摆放代码推回屏幕内。
- 缩放倍数、透明度、收缩状态不变。收缩时转，小块里显示的仍是同一处内容。

**对其他功能的影响**

- 复制、保存、`pindesk save` 导出的是裁剪和旋转后的图，按原始像素，不受缩放和透明度影响。
- 管理窗口的缩略图和尺寸、`pindesk list` 的尺寸都按裁剪后的算。
- 关闭后找回、重启恢复都带着裁剪和旋转。
- **裁掉的部分仍在内存里；开了会话恢复，也仍在会话文件里。** 用裁剪遮住敏感内容时，导出的图是干净的，本机保存的会话不是。这一点写进 README。

贴图窗口在 Wayland 上改大小又改位置，可能分两帧生效，看上去跳一下。先在嵌套 KWin 里量，有跳动就复用拖动时的过渡窗口（`ghost_drag`）遮住。

悬停透视、拖入图片文件、边框样式本期不做。

### 6.5 回收站与持久化

> pindesk 现在的做法：最近关闭的 5 张只留在内存里；重启恢复是可选项，默认关闭，数据在 `~/.local/share/pindesk/pindesk/session/v1/`，一个索引加每张贴图一个 PNG。M3 只给索引加字段（§6.2）。下面的跨重启回收站本期不做。

```text
~/.local/share/pinscrap/
├── scraps/<uuid>/image.png     原图，设备像素，无损
│                 meta.json     ScrapState
├── dustbox/<uuid>/...          最近关闭的 N 张，默认 5
└── session.json                叠放顺序、整体隐藏状态
```

- 新建贴图时先显示，再由后台线程编码 PNG。移动、缩放等只改 `meta.json`，300 毫秒内的连续变化合并成一次写入。全部用 `QSaveFile` 原子写。
- 关闭贴图是把目录移进 `dustbox/`，超出容量删最早的。回收站可以选择是否跨重启保留，SETUNA2 不保留。
- 启动时按 `session.json` 的顺序恢复。单张损坏就跳过并提示，不影响其他贴图。记录的屏幕已不存在时，放到主屏并保证不出界。
- 上面是 Linux 的路径。Windows 上同样的目录结构放在 `%LOCALAPPDATA%\pinscrap\` 下，路径都经 `QStandardPaths` 取。
- Linux 上目录权限 0700，Windows 上靠用户目录自带的访问控制。提供“不保存到磁盘的临时贴图”和“退出时清空”两个选项。

### 6.6 配置、命令行

- 配置文件 `~/.config/pindesk/pindesk.conf`，常用选项在托盘的“选项”里，不另做设置界面。
- 现有命令见 `pindesk --help`。M3 和 M6 都不加命令。

## 7. 后续模块

### 7.1 标注

> 本期不做（原 M3），留作以后参考。

- 形状是带类型标签的普通结构体，命中测试和缩放手柄是独立函数，撤销用 `QUndoStack`。数据结构和手势状态机参考 ScreenCapture 的 [Shape.h](ScreenCapture/Src/Shape.h) 和 [ShapeEditor.cpp](ScreenCapture/Src/ShapeEditor.cpp)，绘制改用 `QPainter`。
- 同一套编辑器既用在截图覆盖层，也用在贴图上。形状按图像像素坐标保存在 `ScrapState` 里，贴图随时可以再编辑；复制和保存时才合成到图上。
- 马赛克用 16 像素块均值，在 CPU 上算。文字工具用一个临时的 `QTextEdit` 承接输入法，失焦提交。
- 省工的备选：ksnip 的标注库 kImageAnnotator（LGPL-3.0，Debian 13 有 Qt 6 的包）是现成的标注编辑器控件。它适合做一个独立的“编辑贴图”窗口，一两天就能接上；缺点是界面是它自己的一套，嵌不进截图覆盖层，标注也不能按形状存回 `ScrapState`。M3 开始时再决定要不要先用它顶一阵。

### 7.2 长截图

> 不做（原 M4），留作以后参考。

long-capture 的做法是用户自己滚动，程序在滚轮事件后 250 毫秒抓一帧再拼。它靠全局鼠标钩子知道“滚了”，Wayland 的普通客户端没有这个能力。这里改成定时采样加画面稳定检测，拼接算法沿用 [Stitch.cpp](long-capture/Src/Stitch.cpp) 的行哈希思路并补上它的短板。

```text
采样（后台线程，约每 120 毫秒抓一次选区，设备像素）：
    本次帧与上次采样不同        → 画面还在动，等下一拍
    连续两拍相同，且与上次入图的帧 P 不同 → match(P, F)

match(P, F)：
    1. 活动列：找出 P 与 F 有差异的列区间，只在这些列上比较。滚动条和固定侧栏自动出局
    2. 固定头尾：P 与 F 顶部连续相同的行是头，底部连续相同的行是尾，其余是正文
    3. 行签名：正文每一行在活动列上算 64 位哈希
    4. 求位移 s（正负都找）：让 sigP[y+s] == sigF[y] 的连续行最长
       要求至少 max(8, 正文高度/20) 行，且这段里不同签名不少于 4 个，排除纯色区
    5. 复核：按 s 对齐后，在 1/4 降采样的灰度图上算平均绝对差，超过阈值判失败
    6. 失败：丢弃 F，P 不变，面板提示“滚慢一点”

append(F, s)：
    s > 0：把 F 正文底部新出现的 s 行追加到画布
    s < 0：用户往回滚，只移动游标，不写入
    画布按 1024 行一块存，不整体重新分配。高度上限 30000 像素

结束：头取第一帧，尾取最后一帧，拼成最终图，交给贴图、复制或保存
```

| long-capture 的短板 | 这里的处理 |
|---|---|
| 不支持往回滚，灰度兜底没有阈值，可能拼进错误内容 | 位移正负都找，加复核阈值 |
| 没有固定底栏和固定列的处理 | 固定头尾检测，活动列裁剪 |
| 每次追加都整图重新分配，在界面线程里算 | 分块画布，后台线程 |
| 依赖滚轮钩子 | 定时采样加稳定检测，各平台通用 |

界面：选区外画一圈边框，控制条和实时预览放在选区外侧，输入区域只留控制条，滚轮事件直接落到底下的程序。与选区相交的贴图在长截图期间临时隐藏。

取帧：KDE 上用 `ScreenShot2.CaptureArea` 轮询，区域用逻辑坐标。有用户用这个接口循环取帧到每秒 80 帧左右，每 120 毫秒取一次绰绰有余。KDE 上不用 ScreenCast Portal 做长截图，因为录屏会话期间托盘会挂一个“正在录屏”的图标，通知也被暂停。X11 用 SHM。Windows 用 §5.10 的取图接口按区域轮询。GNOME 要用 §7.3 的 PipeWire 帧源。

自动滚动（程序替用户发滚轮）列为可选增强。X11 用 XTest，Windows 用 `SendInput`。Wayland 上经 RemoteDesktop Portal 授权后发滚轮事件；Sway、Hyprland、niri 另有 `wlr-virtual-pointer` 协议。

### 7.3 录屏（M5，暂缓）

> 先不做。设计已写完，没有实测，也没有代码。恢复时从本节开始：先做“验证”，再按节末的“恢复时要一起做的”改其他部分。

**范围**：录一个选区或一整块屏，存成 MP4（H.264 加 AAC）。系统声音、麦克风、鼠标指针各自可开关，默认录系统声音和指针，不录麦克风。录完可以转 GIF。不做暂停、跟随窗口、录制中改选区、摄像头。

**流程**

1. 从托盘、命令行或全局快捷键（默认不设键）触发，用截图的覆盖层选区域，`Enter` 开始。
2. 倒数 3 秒。数字消失后等一帧再开始，保证它不被录进去。
3. 录制中选区外画一圈边框，控制条放在选区外侧，显示已录时间和“停止”。录整屏时没有地方放，就只用托盘图标、快捷键和 `pindesk record --stop`。
4. 先写临时文件，正常结束后再改成最终名字，默认放在系统的“视频”目录。出错时留下已录的部分并说明原因。
5. 已有的贴图照常显示，会录进去，方便演示时用。录制期间仍然可以截图和贴图。

**数据通路**

```text
FrameSource ─原始帧─▶ 裁到选区，宽高取偶数 ─▶ 固定节拍取最新一帧 ─▶ QVideoFrameInput ─┐
AudioSource ─PCM──▶ 系统声音和麦克风合成一路 48 kHz 立体声 ─────▶ QAudioBufferInput ─┴▶ QMediaRecorder ─▶ 文件
```

- 编码和封装用 QtMultimedia 的 `QMediaRecorder`。`QVideoFrameInput` 和 `QAudioBufferInput` 是 Qt 6.8 新增的，只有 FFmpeg 后端支持，三个平台默认都是它。
- 固定节拍（默认每秒 30 帧）送帧：画面不变时系统可能不发新帧，要把上一帧再送一次，时间轴才对得上声音。
- `sendVideoFrame()` 在队列满时返回失败。这时丢掉这一帧，不排队，内存不会越用越多。丢帧数记下来，录完时丢得多就提示。
- 一个录制会话只收一路画面和一路声音，所以两路声音由自己合成。
- 录屏编成单独的模块 `pindesk_record`，第一次录时才加载，做法与现在的 `libpindesk_layershell.so` 一样。平时的内存占用不变；没装 QtMultimedia 的机器，其余功能照常。

**各平台取帧和取声音**

| 平台 | 取帧 | 鼠标指针 | 系统声音 |
|---|---|---|---|
| Linux，Wayland | 自己接 ScreenCast Portal，从 PipeWire 收帧 | 向 Portal 要“画进画面”（`cursor_mode=2`） | PipeWire 录制流，设 `stream.capture.sink=true` |
| Linux，X11 | `QScreenCapture`，没有环境实测 | 待确认 | 同上 |
| Windows | `QScreenCapture`，直接指定屏幕 | 自己取指针形状画到帧上 | WASAPI 环回采集，ScreenRecorder 的 [VideoMp4.hpp](ScreenRecorder/Src/Rec/VideoMp4.hpp) 有现成写法（MIT） |
| macOS | `QScreenCapture` | 待确认（见节末） | ScreenCaptureKit 的 `capturesAudio` |

麦克风各平台都用 `QAudioSource`。系统声音不能也用它：Qt 6.8.2 在 Linux 上列设备时跳过了声卡的监听源。

**Linux 上为什么不用 `QScreenCapture`**：读 Qt 6.8.2 的源码，它向 Portal 要的是单块屏、隐藏指针（`cursor_mode=1`）、不保存授权（`persist_mode=0`）。结果是录像里没有鼠标指针，每次录都弹框让用户选屏幕，而且程序不知道用户选了哪块。这几项都没有公开的设置可改。

**自己接 Portal 的做法**

- 一次要全部显示器：`types=1`、`multiple=true`、`persist_mode=2`。应答里每路流带有屏幕的位置和尺寸，据此对上选区所在的屏，只收那一路。
- 用户第一次勾选屏幕并同意，之后凭 `restore_token` 恢复，预期不再弹框。它只能用一次，每次开始后都要存下新的那个。显示器有变化时可能会再问一次。
- 用户只勾了一块屏，而选区在另一块上：说明原因，重新询问。
- 应用身份的登记沿用现有的 [portal_bus.cpp](pindesk/src/platform/linux/portal_bus.cpp)。
- KDE 在录屏会话期间会在托盘挂“正在录屏”的图标并暂停通知，这对录屏正合适。
- 备选（只有 KDE）：KWin 的 `zkde_screencast_unstable_v1` 协议能直接录一个区域（`stream_region`，第 3 版起），授权方式与现在的逐屏取图一样，写在 .desktop 里，Spectacle 就声明了它。Portal 的令牌在 KDE 上不能免弹框时再改用它。

**编码器**：Debian 的 FFmpeg 带 `libx264`（本机已确认）。Qt 官方给 Windows 和 macOS 的 FFmpeg 不含 GPL 部分，H.264 预计走系统自带的编码器（Media Foundation、VideoToolbox），动手时先确认。默认 H.264，不默认 HEVC，因为不少播放器和网页放不了。

**GIF**：先录成 MP4，再用 `ffmpeg` 命令的调色板滤镜转换。没装 `ffmpeg` 就不显示这个选项，不把它打进安装包。

**先做验证再写界面**：用一个可丢弃的小程序在本机录 2 分钟，带系统声音和麦克风，确认五件事：指针在画面里；第二次不再弹框；两块屏能对上；画面静止时时间轴正常；开头和结尾的音画偏差都在 100 毫秒以内。QtMultimedia 这条路走不通，就把帧和声音用管道交给 `ffmpeg` 子进程编码，取帧部分不用重写。

**恢复时要一起做的**

- **代码位置**：`src/record/`（recorder、audio_mixer，编成单独的模块）；`ui/record_bar`；`platform/` 下的 `frame_source.h`、`audio_source.h` 两个接口；`linux/` 的 portal_screencast、pipewire_stream；`windows/` 的 win_loopback、win_cursor。
- **命令和设置**：配置文件加一节 `[record]`，含帧率、是否录指针、是否录系统声音、是否录麦克风、保存目录。`pindesk doctor` 报告录屏能不能用、缺什么、用的是哪种取帧方式。命令如下：

```text
pindesk record                             框选区域后开始录屏
      --screen [显示器名]                   录整块屏，不框选
      --stop                               停止并保存
      --cancel                             停止并丢弃
      --no-audio、--mic                     这一次不录系统声音、加录麦克风
```

- **依赖**：Debian 上加 `qt6-multimedia-dev`、`libpipewire-0.3-dev`、`pkg-config`（包名已核对）；Windows 和 macOS 在 Qt 安装器里多勾 Qt Multimedia。CMake 选项 `PINDESK_RECORDING` 控制这个模块，缺依赖或 Qt 低于 6.8 时自动关闭并打印出来。
- **打包**：deb 里把新依赖写成“推荐”而不是“必需”。Windows 和 macOS 的安装包会带上 Qt Multimedia 和 FFmpeg 的动态库，体积明显变大。
- **许可**：Qt Multimedia 是 LGPL，动态链接，源码只用来弄清行为，不拷进来。FFmpeg 动态库的许可要补进第三方声明。ScreenRecorder 用来做 GIF 的 gifski 是 AGPL-3.0 或更新版本，不采用。
- **测试**：单元测试加选区裁剪和取偶数、节拍补帧和丢帧、两路声音合成、令牌的保存和更新。界面测试用假的帧源和声音源走完“选区、倒数、录制、停止”，再用 `ffprobe` 检查时长、尺寸和音轨。真实的授权框和真实的声音只能在真机上测。
- **macOS**：取帧用 `QScreenCapture`，Qt 6.8.2 在里面用的是 `AVCaptureScreenInput`。源码没有改它的 `capturesCursor`，指针录没录进去看系统默认值，真机确认。它早于 ScreenCaptureKit，以后失效就在 `FrameSource` 后面换成 ScreenCaptureKit 的流。

| 风险 | 应对 |
|---|---|
| Linux 上授权恢复不了，每次都弹框 | KDE 上改用 KWin 自己的录屏协议，授权写在 .desktop 里 |
| 音画不同步，或 QtMultimedia 送帧走不通 | 开头先做验证。走不通就换 `ffmpeg` 子进程编码，取帧部分照用 |
| 4K 屏录整屏时 CPU 跟不上 | 先裁再送，帧只在内存里搬一次；丢帧有计数和提示。不够就降到每秒 15 帧或缩小尺寸，再不够才考虑显存直通 |

**估时**：约 2 到 4 小时，含开头的验证，算法与 §10 相同。这个数最没把握，做完验证后重估。先 Linux，再 Windows。

**验收清单**

1. 录一个选区 10 分钟，带系统声音。开头和结尾的音画偏差都不超过 100 毫秒。Linux 和 Windows 各录一段。
2. 两块屏上各录一段，画面就是框选的那块区域，边框和控制条不在画面里。1.475 缩放的屏上画面不发虚。
3. 鼠标指针在画面里；关掉选项后不在。
4. 第一次录时系统询问一次，之后不再询问，重启程序后也一样。
5. 同时录系统声音和麦克风，两路都听得到。没有麦克风时照常录，并给出提示。
6. 画面静止 1 分钟，录像时长正确。
7. 录制中杀掉程序，不留下看似完整的坏文件。磁盘写满时给出提示。
8. 录 10 分钟内存不持续上涨。没录过屏时，常驻内存与加录屏之前相同。
9. 录好的文件能在本机播放器、Windows 自带播放器和浏览器里放。
10. 装了 `ffmpeg` 时能转 GIF，没装时不显示这个选项。
11. 没装 QtMultimedia 时，截图和贴图照常，录屏入口说明缺什么。

## 8. 与 SETUNA2 对齐的默认操作

> 本期只取其中的 `T`、`R`、`Alt+V`、`Alt+H`（M3，§6.4）。其余与 pindesk 现有按键不同的，暂不对齐。

以下默认值取自 SETUNA2 的代码（[SetunaOption.cs](setuna2/SETUNA/Main/Option/SetunaOption.cs)），全部可改。

| 操作 | 默认行为 | 来源 |
|---|---|---|
| `Ctrl+1` | 截图（快速模式） | SETUNA2 |
| `Ctrl+2` | 全部隐藏 / 显示 | SETUNA2 |
| 左键拖动 | 移动，拖动时 50% 透明 | SETUNA2 |
| 双击 | 收缩 / 还原 | SETUNA2 |
| 右键 | 菜单 | SETUNA2 |
| `Esc`、`Q` | 关闭，进回收站 | SETUNA2 |
| `Ctrl+C`、`Ctrl+Shift+C` | 复制原图、带边框复制 | SETUNA2 |
| `Ctrl+X` | 复制并关闭 | SETUNA2 |
| `Ctrl+V` | 把剪贴板图片贴成新贴图 | SETUNA2 |
| `Ctrl+S` | 另存为 PNG | SETUNA2 |
| `R`、`Alt+V`、`Alt+H` | 旋转 90°、垂直翻转、水平翻转 | SETUNA2 |
| `Alt+↑`、`Alt+↓` | 缩放 ±10%，加 `Shift` 为 ±1% | SETUNA2 |
| `Alt+←`、`Alt+→` | 不透明度 ±10%，加 `Shift` 为 ±1% | SETUNA2 |
| 方向键 | 移动 1 像素，加 `Shift` 为 50 像素 | SETUNA2 |
| `5` 到 `9`、`0` | 缩放到 50% 到 90%、100% | SETUNA2 |
| `1`、`2`、`3`、`L` | 边框样式，`L` 为无边框 | SETUNA2 |
| `T` | 裁剪 | SETUNA2 |
| 新建时 | 细边框，95% 不透明度 | SETUNA2 |
| 滚轮 | 以指针为中心缩放 | 新增，同 ScreenCapture |
| `Ctrl+滚轮` | 调不透明度 | 新增 |
| 编辑模式截图 | 另绑一个热键，默认不设 | 新增，同 Flameshot |

`Ctrl+1` 作为全局热键会让浏览器的“切到第一个标签页”失效，Windows 上的 SETUNA2 也是如此。首次启动时提示一次。Windows 上如果 SETUNA2 还开着，`Ctrl+1` 和 `Ctrl+2` 已被它注册，本工具注册会失败并给出提示（§5.10）。

## 9. 工程化

### 9.1 依赖与构建

用 pindesk 现有的依赖，M3 不需要新的包：

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev liblayershellqtinterface-dev
```

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

| 平台 | 构建环境 | 命令 |
|---|---|---|
| Windows | Visual Studio 2022 的 C++ 生成工具，Qt 6.8 系列的 MSVC 2022 64 位包 | 预设 `windows-release`，步骤见 [packaging/windows/README.zh-CN.md](pindesk/packaging/windows/README.zh-CN.md) |
| macOS（M6） | Xcode 15 或更新，Qt 6.8 系列的 macOS 包 | 新增预设 `macos-release` |

### 9.2 打包

| 形式 | 用途 | 说明 |
|---|---|---|
| `.deb`（CPack） | 本机日常使用 | 已有 |
| Windows 安装包 | Windows 日常使用 | 已有（NSIS 和 zip，`windeployqt` 收运行库）。没有代码签名，首次运行时系统可能弹安全提示 |
| `.dmg` | macOS 日常使用 | M6 新增。`macdeployqt` 收运行库。没有公证，别人下载后要手动放行（§5.11） |
| AppImage、Flatpak | 其他发行版 | 本期不做 |

开机自启：Linux 写 `~/.config/autostart/`，Windows 写当前用户注册表的 `Run` 键，macOS 写 `~/Library/LaunchAgents/`。都由 `pindesk install` 一并设置。

### 9.3 测试

| 层次 | 内容 |
|---|---|
| 单元测试（Qt Test） | 已有 9 组。M3 加：八种方向的合成和坐标往返、裁剪结果逐像素比对、带新字段的会话往返、旧会话文件照常读入、坏字段的处理 |
| 嵌套 KWin 里的界面测试 | 已有。M3 加：100% 和 1.475 两种缩放下的裁剪、旋转、贴边、收缩状态 |
| 真机验收 | 每个里程碑按 §10 的清单过一遍：本机 KDE Wayland（两块屏都启用），以及由你在 Windows、GNOME、Mac 上各过一遍 |

推送后由 GitHub Actions 在 macOS 15、macOS 26 和 Windows 上编译、跑单元测试、把打好的包启动一次（`.github/workflows/build.yml`）。Windows 和 macOS 的代码在本机都编不了：Windows 部分可以在本机做语法和类型检查，macOS 部分用自己写的替身头文件和替身函数做过类型检查和流程检查，但替身是照资料写的，真正的编译以 GitHub 上的结果为准，截图、置顶和热键仍要在真机上看。

## 10. 里程碑与验收

| 阶段 | 状态 | 估时 | 内容 | 验收 |
|---|---|---|---|---|
| M0、M1 | 功能已完成 | | pindesk 0.3.0 | 清单存档在下方 |
| M2 | 跳过 | | | |
| **M3 裁剪、旋转、翻转** | 代码完成（0.4.0），自动测试通过，待你按清单第 10 条手动过一遍 | 约 1 小时 | §6.2 的三个字段、§6.4 的裁剪模式和按键菜单，测试、中英文界面文字和文档 | 见 M3 清单 |
| M4 | 不做 | | | |
| M5 录屏 | 暂缓 | 见 §7.3 | §7.3 | 清单在 §7.3 |
| **M6 macOS** | 代码写完，从未在 Mac 上编译或运行，待你在 Mac 上编译和验收 | 写代码约 1 小时，之后在 Mac 上来回修改的时间看你方便 | §5.11，功能与另外两个平台相同，包括 M3 | 见 M6 清单 |

估时按由 Claude 在本机写代码和跑自动测试算，只是量级。不含你装依赖、做真机验收和准备 Mac 的时间，那些通常才是大头。

每个里程碑单独发一个版本：M3 是 0.4.0，M6 是 0.5.0。M6 的代码已在仓库里，版本号等 Mac 上验收过再改。

**M3 清单**

1. 在 50%、100%、200% 三种缩放倍数下，按 `T`、调框、`Enter`，复制出来的图与原图对应区域逐像素相同。1.475 缩放的屏上同样成立。
2. 裁剪模式里按 `Esc`，贴图还在，画面不变。确认之后用“恢复原图”能找回整张。
3. 确认裁剪后，留下的画面在屏幕上不动。GNOME 除外。
4. `R` 按四次、`Alt+H` 按两次、`Alt+V` 按两次，都回到原样。八种方向导出的图逐像素正确。
5. 贴在屏幕边角的长条图旋转后，整张仍在屏幕内。
6. 复制、保存、`pindesk save` 的结果与看到的画面一致，尺寸是原始像素。
7. 裁剪并旋转过的贴图：收缩再还原、关闭再找回、开着会话恢复重启，都保持原样。
8. 0.3.0 留下的会话文件能正常读入。
9. 原有的单元测试和界面测试全部通过。
10. KDE、GNOME、Windows 上各手动过一遍第 1 到 4 条。

**M6 清单（在你的 Mac 上）**

1. 用 `macos-release` 预设编过，单元测试通过，打出的 `.dmg` 脱离构建目录能运行。
2. 第一次截图时正确引导打开“屏幕录制”权限。没有权限时明确提示，不给出只有壁纸的图。
3. 框选松手，贴图出现在原位。Retina 屏上复制出的图是原始像素。菜单栏区域也能框选。
4. 切到别的程序、别的桌面空间、别的程序的全屏空间，贴图是否还在。前两项必须在，第三项记录实际表现。
5. ⌘⌥1、⌘⌥2、⌘⌥V 在任意程序里都能触发，并能改键。
6. 拖动、缩放、透明度、收缩、裁剪、旋转、复制、保存都正常。有外接屏时，跨屏拖动正常。
7. `pindesk install` 后登录时自动启动，`uninstall` 后不留东西。

以下是最初为 M0 和 M1 写的清单。对应的功能已随 pindesk 做完，但没有按这几份清单逐条验收过，留作参考。其中的按键和命令是旧名字。

**M0 清单（Linux，存档）**

1. 装了开发用 .desktop 之后，`CaptureScreen` 能取到两块屏各自的原生分辨率图像。记录 2560×1440 和 3840×2160 的耗时。
2. LayerShellQt 贴图窗口和一个普通设置窗口在同一进程里共存。贴图缩放时表面尺寸跟着变。
3. 拖动贴图，方案 A 是否有可见抖动。有就换方案 B。
4. 点击贴图后能收到按键，右键菜单正常弹出，重叠的贴图点击后升到最上。
5. 100% 缩放屏：对棋盘格测试图截图、贴图、再截图，两次结果逐像素相同。1.475 缩放屏：位置偏差不超过 1 个设备像素，图像不发虚。
6. `Ctrl+1` 注册成全局快捷键后，在任意程序里都能触发。
7. 程序没有焦点时，能读到剪贴板里的图片。把一张 3840×2160 的贴图复制出去，能粘进别的程序。

**M0 清单（Windows，存档）**

在你的 Windows 机器上做，屏幕按实际配置来，有两块缩放不同的屏时两块都测。小程序可以在那台机器上装好构建环境后直接编。不想在上面装环境，就先把 CI 的 Windows 构建搭起来，由它编好再拷过去运行。

1. 小程序用 MSVC 2022 和 Qt 6.8 编过，用 `windeployqt` 收齐运行库后，能脱离构建目录运行。
2. 置顶与原位：贴图压在最大化的普通窗口之上，不出现在任务栏和 Alt+Tab 里。对棋盘格测试图截图、贴图、再截图，100% 缩放的屏上两次结果逐像素相同；125% 或 150% 的屏上位置偏差不超过 1 个设备像素，图像不发虚。
3. 取图：每块屏都取到原生分辨率的图，尺寸等于显示器的物理分辨率。从按键到覆盖层出现不超过 150 毫秒，记录实际耗时。有两块屏时，把贴图从一块拖到另一块。
4. 全局热键：`Ctrl+1` 在任意程序里都能触发。SETUNA2 开着时注册会失败，程序要能报出来。
5. 只记录、不计入判定：切换虚拟桌面后贴图是否还在；全屏窗口在前台时贴图的表现；程序没有焦点时能否读到剪贴板里的图片；把一张 3840×2160 的贴图复制出去，能否粘进画图和 Office。

判定：第 1 到 4 项全过，Windows 版照计划做。某一项不过，先换 §11 里的备选再测。仍然不过，按 §1.3 退回，Windows 继续用 SETUNA2。

**M1 清单（存档）**

1. 按 `Ctrl+1` 到覆盖层出现不超过 150 毫秒。
2. 框选松手，贴图出现在原位，与底下的画面重合。
3. 切到任意普通窗口，贴图仍在上面。贴图不出现在任务栏、Alt+Tab 和概览里。
4. 拖动、滚轮缩放、`Ctrl+滚轮`调透明度、`Esc` 关闭都正常。`Ctrl+C` 后粘到别的程序，尺寸等于原始像素。
5. `Ctrl+2` 隐藏全部，再按恢复。隐藏期间新建的贴图正常显示。
6. 托盘菜单“从剪贴板贴图”可用。
7. 同时 30 张贴图，空闲时 CPU 占用接近 0。
8. 启用 DP-1 后，两块屏各截一张，贴图清晰，位置正确。把贴图从一块屏拖到另一块屏。

Windows 上过同一份清单：第 3 条的“概览”换成任务视图（Win+Tab），第 8 条按那台机器的实际屏幕来。

## 11. 风险与备选

| 风险 | 影响 | 应对 |
|---|---|---|
| layer-shell 贴图拖动抖动 | 手感差 | 换方案 B（拖动期间用临时覆盖层）。仍不行，KDE 上改用普通窗口加 KWin 脚本设置 `keepAbove` 和 `frameGeometry`，脚本通道已实测可用 |
| KWin 直连取图拿不到授权。Plasma 6.7 及以前按可执行文件路径授权，AppImage 和没装 .desktop 的开发构建都对不上 | 取图变慢，并在图片目录留文件 | 自动回退到 Portal，取完删掉它落盘的文件 |
| 分数缩放下贴图与原位差 1 像素或发虚 | 观感 | 坐标全部在设备像素空间计算，M0 用测试图量化，必要时在表面内部做亚像素补偿 |
| GNOME 没有 layer-shell | 只能走 XWayland。Mutter 的 XWayland 缩放取整数，分数缩放下贴图不是逐像素清晰 | 二级支持，如实写明。以后可以配一个 GNOME Shell 扩展负责置顶和定位，已有扩展（如 Window Calls）提供这类 D-Bus 接口 |
| KWin 的 layer-shell 实现有已知缺陷：表面重新映射收不到 configure（bug 503121），动态换层要等叠放顺序变化才生效（bug 480795） | 贴图不显示或层级不对 | 不复用表面，不动态换层，一律销毁重建（§5.4） |
| KDE 以后的版本改动 layer-shell 的层级或焦点行为 | 贴图行为变化 | 集成测试用 KWin 脚本断言层级和几何，升级后第一时间发现 |
| 新协议改变最优做法 | 现有做法过时 | 目前没有替代品。画中画协议 xx-pip（KWin 自 Plasma 6.5 起可选开启，6.9 预计默认开启）不让客户端指定位置，贴图放不回原位。能定位的 xx-zones 还没有合成器实现。“保持在上”的请求至今没有（KDE bug 460873）。`PinPlacement` 是接口，将来加一个实现即可 |
| KDE 的接口随版本变：6.4 到 6.5 换 data-control 协议，6.6 起截图默认不含调用者的窗口，6.8 取消 .desktop 授权并新增 ScreenShot3 | 升级 Plasma 后某个后端失效或行为变化 | 后端按能力探测，不按版本号写死。这几处的对策都写在 §5 里。升级后跑一遍集成测试 |
| 裁剪确认时窗口跳一下 | 观感 | 已在嵌套 KWin 里量过：1.0、1.475、1.5 三种缩放下逐帧看都没有跳动，不需要过渡窗口（§6.4）。真机上仍要留意 |
| 没有 Mac，macOS 部分写完也不能编译 | M6 的问题全部在你的 Mac 上才暴露，来回次数多 | 先在 Mac 上跑一个小程序，只验证取图、置顶、跨空间、热键四项，再写其余部分 |
| macOS 每次重新编译都丢失屏幕录制权限 | 开发时反复授权 | 用固定的签名证书（§5.11） |
| 开发机上没有 Windows | Windows 上的问题发现得晚 | 本机先做类型检查，每个里程碑由你在 Windows 真机过清单 |
| Windows 上别的置顶窗口盖住贴图 | 贴图被挡 | 本期不处理。以后可以参照 SETUNA2 加定时重新置顶（§5.10） |
| 全局快捷键与其他程序冲突 | 误触或失效 | 默认用 `Ctrl+Alt` 组合，可改键，注册失败时提示 |

## 附录：参考代码索引

| 想了解 | 看哪里 |
|---|---|
| SETUNA2 的默认样式、按键、菜单 | [SetunaOption.cs](setuna2/SETUNA/Main/Option/SetunaOption.cs) |
| SETUNA2 的样式项全集 | [StyleItemDictionary.cs](setuna2/SETUNA/Main/StyleItems/StyleItemDictionary.cs) |
| SETUNA2 的贴图窗口交互、透明度、收缩 | [ScrapBase.cs](setuna2/SETUNA/Main/ScrapBase.cs)、[CompactScrap.cs](setuna2/SETUNA/Main/StyleItems/CompactScrap.cs) |
| SETUNA2 的回收站、缓存、置顶轮询 | [ScrapBook.cs](setuna2/SETUNA/Main/ScrapBook.cs)、[CacheItem.cs](setuna2/SETUNA/Main/Cache/CacheItem.cs)、[LayerManager.cs](setuna2/SETUNA/Main/Layer/LayerManager.cs) |
| SETUNA2 在 Windows 上的取图、热键注册、贴图窗口属性 | [CaptureForm.cs](setuna2/SETUNA/Main/CaptureForm.cs)、[SetunaOption.cs](setuna2/SETUNA/Main/Option/SetunaOption.cs)、[ScrapBase.Designer.cs](setuna2/SETUNA/Main/ScrapBase.Designer.cs) |
| Windows 上的 GDI 取图和窗口枚举写法 | [Raster.cpp](ScreenCapture/Src/Raster.cpp)、[WindowHighlight.cpp](ScreenCapture/Src/WindowHighlight.cpp) |
| 长截图拼接算法 | [Stitch.cpp](long-capture/Src/Stitch.cpp)、[CoverWindow.cpp](long-capture/Src/CoverWindow.cpp) |
| 形状、编辑状态机、窗口吸附 | [Shape.h](ScreenCapture/Src/Shape.h)、[ShapeEditor.cpp](ScreenCapture/Src/ShapeEditor.cpp)、[WindowHighlight.cpp](ScreenCapture/Src/WindowHighlight.cpp) |
| 贴图窗口以指针为中心缩放 | [PinnedWindow.cpp](ScreenCapture/Src/PinnedWindow.cpp) |
| Qt 6 版的形状类和贴图窗口 | ScreenCapture 仓库的 `origin/2.3.3_qt` 分支：`Shape/`、`Win/WinPin.cpp`、`Win/WinLong.cpp` |
| 录屏流程设计 | [Recorder.cpp](ScreenRecorder/Src/Recorder.cpp)、[VideoMp4.hpp](ScreenRecorder/Src/Rec/VideoMp4.hpp) |
| Portal 取图的请求写法、缩放换算及其测试 | [screengrabber.cpp](flameshot/src/utils/screengrabber.cpp)、[dprscaling.cpp](flameshot/src/utils/dprscaling.cpp) |
| 每屏一个覆盖层的多显示器截图会话 | [multimonitorcapturesession.cpp](flameshot/src/widgets/capture/multimonitorcapturesession.cpp) |
| Sway、Hyprland 下的窗口规则写法 | [UsageHyprlandSwayWlroots.md](flameshot/docs/UsageHyprlandSwayWlroots.md) |

调研时查阅的上游资料。这部分是联网检索所得，动手前再核对一遍：

| 内容 | 位置 |
|---|---|
| KWin 截图接口和授权逻辑 | KWin 源码 `Plasma/6.3` 分支的 `src/plugins/screenshot/`；论坛帖 <https://discuss.kde.org/t/occasionally-freezes-when-using-dbus-to-take-screenshots/43733> |
| KWin 里 layer-shell 的层级、点击提升、scope | KWin 源码 `src/layershellv1window.cpp`、`src/layers.cpp`、`src/input.cpp` |
| LayerShellQt 配 QWidget 的用法 | <https://discuss.kde.org/t/layer-shell-qt-and-qwidgets/28435> |
| KWin 的 layer-shell 缺陷 | KDE bug [503121](https://bugs.kde.org/show_bug.cgi?id=503121)、[480795](https://bugs.kde.org/show_bug.cgi?id=480795)、[510544](https://bugs.kde.org/show_bug.cgi?id=510544) |
| Wayland 没有“保持在上”的接口 | KDE bug [460873](https://bugs.kde.org/show_bug.cgi?id=460873) |
| KDE 不实现 ext-image-copy-capture | KDE bug [513785](https://bugs.kde.org/show_bug.cgi?id=513785) |
| 大图复制失败 | KDE bug [509065](https://bugs.kde.org/show_bug.cgi?id=509065) |
| 各合成器支持哪些协议 | <https://wayland.app/protocols/> |
| Portal 的应用 ID 注册 | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.host.portal.Registry.html> |
| 拖动 layer-shell 表面的先例 | <https://github.com/devmobasa/wayscriber> |
| 用 KWin 脚本操作窗口的先例 | <https://github.com/jinliu/kdotool> |
| Qt 在 Wayland 上怎样设输入区域（鼠标穿透） | Qt Wayland 源码 `v6.8.2` 标签的 `src/client/qwaylandwindow.cpp`：`updateInputRegion`、`setMask`、`setWindowFlags` |
| Portal 截图接口的选项和版本 | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html>；`target` 加入的版本见 xdg-desktop-portal 仓库的 `NEWS.md` |
| Qt 的 Windows 插件怎样取图、设窗口样式、转换剪贴板图像 | Qt 源码 `v6.8.2` 标签的 `src/plugins/platforms/windows/`：`qwindowsscreen.cpp`、`qwindowswindow.cpp`、`qwindowsmimeregistry.cpp` |
| Qt 在 Windows 上的缩放、支持的系统版本、部署 | <https://doc.qt.io/qt-6.8/highdpi.html>、<https://doc.qt.io/qt-6.8/windows.html>、<https://doc.qt.io/qt-6.8/windows-deployment.html> |
| Windows 的全局热键、置顶、虚拟桌面 | <https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey>、<https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos>、<https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nn-shobjidl_core-ivirtualdesktopmanager> |
| QtMultimedia 的录屏、送帧、送声音 | <https://doc.qt.io/qt-6/qscreencapture.html>、<https://doc.qt.io/qt-6/qvideoframeinput.html>、<https://doc.qt.io/qt-6.8/qaudiobufferinput.html>、<https://doc.qt.io/qt-6.8/qtmultimedia-index.html> |
| Qt 在各平台怎样录屏，向 Portal 要了什么 | Qt Multimedia 源码 `v6.8.2` 标签：`src/multimedia/pipewire/qpipewire_screencapturehelper.cpp`；`src/plugins/multimedia/ffmpeg/` 下的 `qffmpegscreencapture_dxgi.cpp`、`qavfscreencapture.mm` |
| ScreenCast Portal 的选项和 `restore_token` | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html> |
| KWin 的录屏协议 | <https://invent.kde.org/libraries/plasma-wayland-protocols> 的 `zkde-screencast-unstable-v1.xml` |
| gifski 的许可 | <https://github.com/ImageOptim/gifski> |
| Qt 在 macOS 上的系统要求和部署 | <https://doc.qt.io/qt-6.8/macos.html>、<https://doc.qt.io/qt-6.8/macos-deployment.html> |
| Qt 在 macOS 上怎样取图、设窗口层级 | Qt 源码 `v6.8.2` 标签的 `src/plugins/platforms/cocoa/`：`qcocoascreen.mm`、`qcocoawindow.mm`；旧取图接口在 macOS 15 SDK 里不可用见 <https://trac.macports.org/ticket/70709> |
| macOS 的单帧取图、所有空间可见 | <https://developer.apple.com/documentation/screencapturekit/scscreenshotmanager>、<https://developer.apple.com/documentation/appkit/nswindow/collectionbehavior-swift.struct> |
| macOS 对未公证程序的限制 | <https://developer.apple.com/news/?id=saqachfa>、<https://support.apple.com/en-us/102445> |
