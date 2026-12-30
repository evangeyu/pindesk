# PinDesk

[English](README.md) | 简体中文

截一块屏幕，原位贴在桌面上，一直置顶，直到你关掉它。
C++20 + Qt 6 Widgets + CMake，Linux（KDE Plasma Wayland 为主）和 Windows 共用一套代码。
macOS 14 及以上的部分能编译，但还没有在 Mac 上用过。
可以和 SETUNA2 同时存在，互不读写配置和缓存。

本项目由 Claude 制作，按 [MIT](LICENSE) 许可发布。设计时参考了六个开源截图项目，见[参考项目](#参考项目)。

## 多显示器是怎么处理的

Wayland 上的截图工具容易出现两个多显示器问题，这里的做法是从结构上避开它们：

| 问题 | 原因 | 这里的做法 |
| --- | --- | --- |
| 只能在主屏幕截图 | 只在"鼠标所在的屏幕"开一个选区窗口，而 Wayland 不告诉程序鼠标在哪，于是总是落到主屏 | **每块显示器各开一个选区窗口**，不需要知道鼠标在哪，在哪块屏上拖就截哪块 |
| 两块屏的内容挤在一块屏上再截 | 系统只给一张整桌面的图时，把整张图缩小显示在一块屏上 | **每块屏只显示自己的画面，原位、不缩放**；整图按显示器切开后分别显示；切不出来就交给系统自带的选区，绝不显示缩小的整桌面 |

取图按下面的顺序尝试，`pindesk doctor` 会报告实际用的是哪一种：

1. **KWin 逐屏原生取图**（KDE Wayland）：每块屏各取一张原始分辨率的图，混合缩放（比如 1.0 + 1.475）下每块屏都是真实像素。
   需要先运行一次 `pindesk install` 让 KWin 授权。
2. **Portal 整图按屏切分**（其他 Wayland 桌面，或 KWin 尚未授权时）：系统返回一张整桌面图，按各显示器的位置切开。
   混合缩放时低缩放的那块屏是合成器放大过的画面，贴图尺寸正确但不是逐像素原图。
3. **Qt 逐屏取图**（Windows、X11）：`QScreen::grabWindow` 每屏一张。

macOS 只用 ScreenCaptureKit，每块屏各取一张原始像素的图。

## 构建

Debian 13 上需要的包：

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

产物在 `build/linux-release/`：`pindesk` 和 `libpindesk_layershell.so`（KDE 上让贴图置顶、可定位的可选模块，两者放在同一目录即可）。
没有 LayerShellQt 的系统用 `linux-plain-windows` 预设，或者直接构建——找不到就自动只用普通窗口。

打 deb 包（在 `build/linux-release` 里；依赖和最低版本由 `dpkg-shlibdeps` 按构建结果算出，需要 `dpkg-dev`）：

```bash
cpack -G DEB
```

> 没有 root 权限装开发包时，可以把这些 deb 解包到一个目录，用
> `cmake --preset linux-release -DCMAKE_PREFIX_PATH=<目录>/usr` 构建。

构建出来的程序只从系统目录加载 Qt，不会记住构建时用的库路径（`install` 会让桌面每次登录都启动它，记住一个
`/tmp` 之类谁都能写的路径不安全）。用的是装在别处的 Qt 时，加 `-DPINDESK_BUILD_RPATH=ON`。

Windows：装好 Qt 6（MSVC 版）后 `cmake --preset windows-release`、`cmake --build --preset windows-release`，`cpack -G NSIS` 出安装包。
详细步骤见 [packaging/windows/README.zh-CN.md](packaging/windows/README.zh-CN.md)；验证到什么程度见文末"没有验证的部分"。

macOS：预设是 `macos-release`，`cpack` 出磁盘映像，见 [packaging/macos/README.zh-CN.md](packaging/macos/README.zh-CN.md)。

## 安装和快捷键（KDE Plasma Wayland）

一条命令装好：

```bash
build/linux-release/pindesk install
```

它做四件事，做完会把结果和当前生效的按键打印出来：

1. 在 `~/.local/share/applications/` 写入启动器条目。KWin 据此允许本程序逐屏取图，桌面也据此知道快捷键是谁的
   （都是按可执行文件的路径认程序，所以换了安装位置要重新运行一次）。
2. 设置登录时自动启动（`~/.config/autostart/`）。不想要就加 `--no-autostart`，以后也可以在托盘"选项"里开关。
3. 启动常驻进程，托盘里出现图标。已经在运行的话不会重启，贴图都还在。
4. 常驻进程向桌面注册全局快捷键：

| 按键 | 作用 |
| --- | --- |
| Ctrl+Alt+1 | 截图并贴图 |
| Ctrl+Alt+2 | 显示或隐藏全部贴图 |
| Ctrl+Alt+V | 把剪贴板的图片贴出来 |
| 没有默认按键 | 截图并复制（不贴图）、找回最近关闭的贴图、打开贴图管理窗口 |

**改键**：系统设置 → 键盘 → 快捷键 → "PinDesk"。第一次注册时 KDE 会自己打开这一页，
可以当场改；以后每次启动沿用你在那里设的按键，不会再弹出。`pindesk doctor` 会列出当前的按键。

默认用 Ctrl+Alt+数字，是为了不占浏览器切换标签页的 Ctrl+1、Ctrl+2，也不和 SETUNA2 抢同一个键。
想在第一次注册之前换默认键，在 `~/.config/pindesk/pindesk.conf` 里写：

```ini
[shortcuts]
capture=Meta+Shift+A
toggle=none
```

`none` 表示不要默认键，`enabled=false` 表示完全不向桌面注册（那样仍可在系统设置里把快捷键绑到 `pindesk capture` 等命令上）。

卸载：

```bash
build/linux-release/pindesk uninstall
```

退出常驻进程，删除启动器条目、自启动和 KDE 里保存的按键。加 `--purge` 连设置和保存的会话一起删：
只按文件名删程序自己写的那些，目录里有别的文件就留下（目录是指向别处的链接时也一样）。
另一个图形会话里的 PinDesk 还在用会话目录，或者设置、数据目录有一处没有权限查看时，两样都不删，并说明原因。

### GNOME（Ubuntu 默认桌面，Wayland）

安装和卸载的命令相同，桌面的规矩不一样：

- **截图授权**：第一次截图时系统会问是否允许 PinDesk 截图。GNOME 只让当前有焦点的程序弹出这个询问，所以屏幕上可能先出现一个小窗口，
  点它一下就会弹出来（Esc 取消）。允许之后不再询问；选了不允许，以后截图改用系统自带的截图窗口，
  想改回来到系统设置 → 应用 → PinDesk 里打开。
- **快捷键**：由桌面弹窗请你确认，确认后才生效。
- **贴图**：GNOME 没有图层表面，贴图是普通窗口，位置由桌面安排，也不会自动置顶；要置顶就选中贴图按 Alt+Space，在窗口菜单里打开。
- **托盘**：Ubuntu 自带托盘支持；没有托盘的 GNOME 用 `pindesk manage` 打开管理窗口。

### Windows

Windows 上同样用 `install` / `uninstall`：启动器条目是开始菜单里的快捷方式，自动启动写在当前用户的注册表里。
全局热键默认一个都不注册，在托盘"选项 → 全局热键…"里设置，保存后立即生效。

### macOS

`install` 让程序在登录时自动启动，并立即启动它。⌘⌥1、⌘⌥2、⌘⌥V 一开始就注册好，在菜单栏图标的菜单“选项 → 全局热键…”里修改。
第一次截图时 macOS 会询问是否允许录制屏幕。细节和第一次在 Mac 上要检查的地方见
[packaging/macos/README.zh-CN.md](packaging/macos/README.zh-CN.md)。

### 界面语言

系统的首选语言是中文时界面是中文，否则是英文。想自己指定，在 `~/.config/pindesk/pindesk.conf` 里写下面的内容，
再重启程序（`pindesk quit`，然后 `pindesk`）：

```ini
[ui]
language=zh_CN
```

另一个可用的值是 `en`。macOS 上这个文件是 `~/.config/pindesk/pindesk.ini`，Windows 上是注册表 `HKCU\Software\pindesk\pindesk\ui` 下的 `language`。KDE 的快捷键设置里
一直显示第一次注册时的名称；先 `uninstall` 再 `install` 会换成新的，按键也会回到默认值。源码里的文字都是英文，
中文全部在 `translations/pindesk_zh_CN.ts` 里。

### 只装一部分

只想要其中一步时：`install-desktop` / `uninstall-desktop` 只管启动器条目，直接运行 `pindesk` 只启动常驻进程
（已有启动器条目时同样会注册快捷键）。

## 操作

截图时：

- 在任意一块屏上拖动，松手就贴图。
- 松手时按住 Shift：选区留在屏幕上可以微调——拖动移动、拖边角改大小、方向键每次移动 1 个源像素（Ctrl 为 10，Shift 为改大小），
  Enter 贴图，Ctrl+C 只复制不贴，Esc 取消。
- 单击不拖动不会产生贴图；Esc、右键或 Alt+F4 取消。框选期间显示器布局变了也会取消。
- 已有的贴图默认先让开，不会被截进新图里。要把它们留在画面里用 `capture --include-pins`，或在托盘"选项"里打开。
- 没有 KWin 授权、改走系统截图时，KDE 会在图片目录里留下一张整桌面的图。本程序读完就删掉它，只删这次请求新产生的那个文件；
  没能删掉，或者不能确认是这次产生的，就留着并提示它在哪里（`doctor` 里也能看到）。想一直留着就在 `~/.config/pindesk/pindesk.conf` 的 `[capture]` 里写 `removePortalFile=false`。

贴图上：

- 左键拖动移动，可以一次拖过屏幕交界到另一块屏，两块屏分辨率和缩放不同也一样；滚轮缩放，鼠标下的那一点不动；Ctrl+0 还原；Shift+滚轮调透明度。
- 双击收起成一小块（显示双击处附近的内容），再双击展开到原来的位置。
- B 画框标注：在贴图上拖动，用红框标出内容，可以连续画多个。拖框的边或角改大小；刚画的或点选的框，在框内拖动就是移动，
  方向键每次移动 1 个源像素（Ctrl 每次 10 个，Shift 改大小），Delete 删除。想在一个大框里面再画小框，先在大框里点一下取消选中。
  Ctrl+Z 撤销一步。Enter 或双击完成，Esc 或右键放弃这次按 B 之后的全部改动。没按 Enter 也可以直接 Ctrl+C 复制、Ctrl+S 另存。
  线宽按画的时候看到的粗细算，约 3 个逻辑像素。再按一次 B 可以继续改以前画的框。
- T 裁剪，R 顺时针旋转 90°，Alt+H 水平翻转，Alt+V 垂直翻转；右键菜单里的"恢复原图"撤销以上全部。
  贴在屏幕角上的长条图旋转后会自动挪一点，保证整张都看得见。
- 裁剪时，要裁掉的部分变暗。拖边或角调整方框，拖框内移动它，在框外拖（方框还是整张图时在哪里拖都行）重新画一个；
  方向键每次移动 1 个源像素（Ctrl 每次 10 个，Shift 改大小）。Enter 或双击确认，Esc 或右键放弃，贴图不变。
  确认后留下的画面在屏幕上原地不动（GNOME 上位置由桌面决定）。
- Ctrl+C 复制，Ctrl+S 另存：内容是裁剪、旋转、画框后看到的画面，尺寸始终是原始像素，与缩放无关。Esc 关闭；右键有完整菜单。另存时先写临时文件，成功了才替换，失败不会损坏原有文件。
  打开"另存为"等对话框期间贴图暂时让开，关掉对话框就回来。
- 用 Alt+F4 或窗口列表关掉的贴图同样算"关闭"，可以撤销。
- 显示器被拔掉、关掉或改了分辨率、缩放时，贴图会挪到看得见的地方；显示器恢复原样后自动回到原位。期间你自己拖动过的，就留在你放的地方。
- 关错了：`undo-close` 或托盘"撤销关闭"（保留最近 5 张，最多 64 MiB，只在内存里）。

管理窗口（托盘"管理贴图…"或 `manage`）：

- 在 KDE Wayland 上它永远在贴图上面，贴图不用为它让开。它和贴图是同一类窗口、高一层，所以没有任务栏条目，标题栏是它自己画的：
  拖标题栏移动（可以拖到另一块屏），拖右下角改大小，关闭按钮、Esc 或 Alt+F4 关掉它，贴图不受影响。
- 在有鼠标或焦点的那块屏上打开。从它发起的截图结束或取消后，它回到原来的位置。
- 新贴的、或在列表里双击的贴图如果有一半以上被它挡住，它会往旁边挪一点；双击隐藏着的贴图会让这一张重新显示。
- 截图和打开对话框期间它和贴图一样暂时让开。

命令行（常驻进程在运行时，这些命令交给它执行）：

| 命令 | 作用 |
| --- | --- |
| `capture [--copy] [--copy-only] [--include-pins]` | 框选并贴图 / 同时复制 / 只复制 / 让已有贴图留在画面里 |
| `pin <图片>...`、`paste` | 把图片文件、剪贴板里的图片贴出来 |
| `toggle` | 隐藏全部贴图；再按一次恢复刚才隐藏的那些（期间新建的贴图不受影响） |
| `undo-close` | 找回最近关闭的一张 |
| `manage` | 打开贴图管理窗口 |
| `list [--json]`、`save <序号> <文件>`、`close <序号\|all>` | 列出、导出、关闭 |
| `doctor [--json]` | 报告实际的取图方式、贴图窗口方式、各显示器和快捷键状态 |
| `install [--no-autostart]`、`uninstall [--purge]` | 一次装好 / 全部卸掉，见上一节 |
| `cancel`、`quit`、`clear-session`、`install-desktop`、`uninstall-desktop` | |

退出码：0 成功，1 失败，2 用法错误，3 常驻进程没有运行，4 正在截图。

**裁掉的部分并没有删除，画的框也没有改动原图。** 为了能恢复原图，程序一直保留整张图：贴图还在时（包括已关闭但还能找回的）在内存里，
打开了"恢复未关闭的贴图"时还在会话文件里。复制和另存出去的图不含裁掉的部分。
要彻底去掉它，把裁剪后的图复制或另存出去，重新贴一张，再关掉原来那张。

## 恢复未关闭的贴图

"下次启动时恢复未关闭的贴图"默认关闭，在托盘"选项"里打开；数据在 `~/.local/share/pindesk/pindesk/session/v1/`。

- 清除本地会话（托盘、管理窗口或 `clear-session`）只删这里由程序写的、文件名完全对得上的文件；你导出的图片，
  或放在同一目录里的副本（比如 `…-copy.png`）都不动。清除之后本次运行不再写回，
  "恢复"开关本身不变，下次启动后照常保存；想马上恢复保存，取消勾选托盘里的"本次运行不保存会话"。
  有文件删不掉时列出是哪些。图片目录读不出来、或会话目录正被另一个 PinDesk 使用时，什么都不删并报告失败，保存照常继续。
- 会话索引损坏、读不出来或来自更新的版本时，本次运行不写也不删这里的任何文件，并给出提示；确认不要了再用"清除本地会话"。
- 个别图片读不出来时（包括图片目录一时进不去）跳过那一张，文件和记录都留着，下次启动再试。只有确认图片文件不存在，才去掉它的记录。
- 某张贴图的记录里有不合理的值时，只把那几项换成默认值，贴图照样恢复，并给出提示。位置落在屏幕外的会被拉回屏幕里。
- 同一用户同时开两个图形会话时，只有先启动的那个读写会话目录，另一个的贴图只留在内存里，等前一个退出后再一起保存。
- 以上这些提示，以及没能写入磁盘的原因，在管理窗口和 `doctor` 里都能再看到；没写进磁盘时从托盘退出会先问一声，
  `quit` 会把原因打印出来；关掉最后一张却没能从会话里去掉时也一样，因为它下次启动可能又出现。

## 贴图窗口的两种方式

- **图层表面**（KDE Plasma Wayland，装了 LayerShellQt 时）：每张贴图是一个 layer-shell 表面，置顶、位置由程序决定，不需要任何 KWin 规则。
  拖动时，按下鼠标的那个窗口留在原地继续接收鼠标（所以坐标始终准确），由一个不接收输入的影子窗口跟着鼠标走，松手时贴图落到终点。
- **普通窗口**（Windows、macOS、X11、其他 Wayland 桌面，或 `PINDESK_LAYER_SHELL=0`）：Windows、macOS 和 X11 上程序自己置顶和定位；
  Wayland 上普通窗口不能自己定位也不能自己置顶，位置由桌面决定，GNOME 上在窗口菜单（Alt+Space）里置顶，KDE 上需要导入 `packaging/linux/PinDesk.kwinrule`
  （系统设置 → 窗口管理 → 窗口规则 → 导入）。里面有两条规则，贴图和管理窗口各一条；以前导入过的要重新导入一次，
  否则贴图可能挡住管理窗口。这种方式下管理窗口是带系统标题栏的普通窗口，点到贴图时贴图会到它前面，再打开一次它就回到最前。

用图层表面时，万一某个窗口没能成为图层表面，它就按普通窗口显示和拖动（选区改用全屏窗口），`doctor` 会说明。

## 测试

单元测试（`ctest`）覆盖坐标换算、整图按屏切分、贴图放置、贴图集合、旋转翻转、贴图裁剪、画框标注、会话读写、图片读写、快捷键的按键写法、选区交互，
以及每条文字都有中文翻译；`test_program` 在独立的 HOME 里不带桌面地启动真正的程序，检查导出失败、索引损坏、目录读不出来、坐标被改坏、清除会话、卸载、
两个图形会话并存时不丢数据。

桌面测试在一个**隔离的嵌套 KWin** 里跑，不碰真实桌面：自己的 D-Bus 会话、两块虚拟屏（1280×800@1.0 和 1280×800@1.5）、
私有的 HOME；管理窗口的操作在只剩一块屏时逐个验证，因为有第二块屏时 KWin 会把窗口挪到空的那块上，看不出遮挡。输入用 KWin 的 fake-input 协议注入，屏幕上实际显示的内容用 KWin 的截图接口读回来逐像素比对。

```bash
python3 tests/desktop/run_nested.py
```

```bash
python3 tests/desktop/run_nested.py --restricted
```

```bash
python3 tests/desktop/run_nested.py --real-portal
```

第一条是全部常规场景，取图门户和快捷键门户用一个模拟的服务代替，由测试扮演"桌面"（报告按键按下、改键、重启门户）。
其中 `gnome-` 开头的几个场景让它照 GNOME Shell 的规则办事：没有焦点就拒绝询问授权，并记住用户允许还是不允许。
第二条保留 KWin 的权限检查，验证"未授权时退回 Portal、`install-desktop` 之后获得授权"。
第三条不用模拟服务：在嵌套会话里启动系统自己的 xdg-desktop-portal、KDE 的门户后端和快捷键服务，
`install` 之后真的按下 Ctrl+Alt+1、Ctrl+Alt+2，再 `uninstall` 检查 KDE 里的按键已经清掉；
程序运行期间结束门户进程，检查新的门户起来后 Ctrl+Alt+1 重新生效；另外对贴图和选区真的按 Alt+F4。
需要 `kwin_wayland`、`kscreen-doctor`、`dbus-run-session` 和 python3 的 `dbus`、`gi` 模块。

每次推送（只改文档的除外），GitHub 会在 macOS、Windows 和 Debian 13 上编译程序，并把磁盘映像、ZIP 和 deb 保留 14 天
（`.github/workflows/build.yml`）。默认不跑测试；手动运行并打开 "tests" 时，才在 macOS 和 Windows 上跑 `test_program` 以外的单元测试，
并把打好的包启动一次。

环境变量：`PINDESK_CAPTURE_BACKEND=kwin|portal|qt` 强制取图方式，`PINDESK_LAYER_SHELL=0|1` 强制贴图窗口方式。

## 没有验证的部分

- **Windows**：0.3.0 已在 Windows（MSVC 2022 + Qt 6.8.3，单屏）编译、通过单元测试、打出 ZIP 包并实测常驻进程、托盘、管理窗口避让与截图选区；
  开始菜单、自启动、注册表设置清理和热键设置在 0.2.0 上实测过。Windows 下的多显示器混合缩放、拔插显示器、注销重登自启动和 NSIS 安装包没有实测。
- **裁剪、旋转、翻转**（0.4.0）：在嵌套 KWin 里按 1.0、1.475、1.5 三种缩放测过，还没有在真实的 KDE、GNOME、Windows 桌面上手动试过。
- **画框标注**（0.5.0）：在嵌套 KWin 里按 1.0、1.475、1.5 三种缩放测过，还没有在真实的 KDE、GNOME、Windows、macOS 桌面上手动试过。
- **macOS**：在 GitHub 的机器（macOS 15 和 26）上编译过，单元测试也通过了，但还没有在 Mac 的桌面上用过。在 Linux 上用替身头文件检查过代码的类型，用替身函数跑过外围流程
  （热键、授权提示、由桌面启动、`install` 和 `uninstall`）。
- **X11**：没有运行过。
- **真实 portal 的取图**：Portal 取图这条路是用一个模拟的 portal 服务测的（它返回嵌套 KWin 的整桌面图）；
  真实的 KDE portal 返回的图是否就是这个形状，没有确认。全局快捷键和应用身份登记则用真实的 portal 测过（见上）。
- **真实桌面会话**：自动化的逐像素比对都在嵌套的虚拟双屏里完成。实际的 2560×1440@1.0 + 3840×2160@1.475 双屏上
  只手动截过几次图（两块屏都截过，走的是 KWin 逐屏取图）、运行过 `install`（快捷键已登记）。拔插显示器、
  登录后自动启动（要真的注销再登录）没有在真实会话里试过，后者在嵌套环境里也无法测。
- **GNOME**：0.3.0 版（`install`、全局快捷键、首次截图授权与双屏 Portal 取图、管理窗口、托盘和会话恢复）已在 Ubuntu 26 的
  GNOME 50 双屏（均为 1.0 缩放）上实测；混合或小数缩放、拔插显示器和注销重登后的自动启动没有在 GNOME 上试过。
- **其他 Wayland 桌面**（Sway、Hyprland 等）：没有运行过。
- **deb 包**：能生成、内容和依赖检查过，没有实际安装。

## 已知限制

- 一次只能在一块屏上框选，选区不能跨屏。
- 单张图片解码后最多 1 GB，再大会提示"图片太大"。
- 屏幕的缩放变了以后，已有贴图保持逻辑尺寸（和其他窗口一样跟着变大变小）；再打开图片按 Qt 报告的缩放显示，
  小数缩放会被它取整，在这块屏上截过一次图后就准确了。
- 普通窗口模式下，桌面注销时可能逐个关掉贴图窗口，和手动关闭分不出来，所以这样关掉的贴图在 20 秒内仍会留在保存的会话里。
- 贴图可以大部分移出屏幕，但至少留 24 个逻辑像素在屏幕内，免得找不回来。
- 用同一个启动器条目名：如果同时装了 deb 又对构建目录里的程序运行 `install`，用户级条目会盖住系统级的，
  `/usr/bin` 里的那份就失去 KWin 授权。用 `uninstall` 删掉用户级条目即可恢复。
- 全局快捷键由桌面保管，本程序只在第一次注册时提出默认键。默认键如果已被别的程序占用，KDE 会让那一项空着，
  `doctor` 里显示为"还没有按键"，到系统设置里另选一个即可。
- 没有启动器条目时不注册全局快捷键：桌面按启动器条目认程序，否则从终端启动时按键会被记到终端程序名下。

## 参考项目

动手之前读过下面六个项目的源码，对照它们的行为和做法。代码是重新写的，没有复制它们的源码、图标或文案。

| 项目 | 是什么 | 许可证 | 这里参考了什么 |
| --- | --- | --- | --- |
| [SETUNA2](https://github.com/tylearymf/SETUNA2)（tylearymf 维护的高分屏版本） | Windows 截图贴图工具，C# | MIT，© 2019 tylearymf | 核心用法：框选松手就原位贴图；双击收起成点击处附近的一小块，再双击展开 |
| [ScreenCapture](https://github.com/xland/ScreenCapture) | Windows 截图、标注、钉图工具，C++ | MIT，© 2020–2026 ThorVG Project（以其 LICENSE 文件为准） | 贴图以鼠标所在点为中心缩放 |
| [ScreenRecorder](https://github.com/xland/ScreenRecorder) | Windows 录屏工具，C++ | MIT，© 2026 liulun | 选区里区分"点一下"和"拖动"，手抖不会误截 |
| [LongCapture](https://github.com/xland/LongCapture) | Windows 长截图工具，C++ | MIT，© 2026 liulun | 在工作区内左右避让的摆放方式，用于"移到旁边"和避开已有贴图 |
| [Flameshot](https://github.com/flameshot-org/flameshot) | 跨平台截图标注工具，C++ / Qt | GPL-3.0-or-later | 多显示器共用一次截图会话；贴图、复制、保存可以组合；单一常驻进程 |
| [Shutter](https://github.com/shutter-project/shutter) | Linux 截图工具，Perl / GTK | GPL-3.0-or-later | Wayland 上经系统门户取图，无法确定目标时交给用户重新选，不猜 |

这些项目里的标注，PinDesk 目前只有画框；录屏、长截图和窗口重截都没有实现。

## 许可证

PinDesk 按 [MIT 许可证](LICENSE)发布，© 2026 EvangeYu。每个源码文件头有 SPDX 标记。

运行时动态链接 Qt 6（LGPL-3.0）、LayerShellQt（LGPL-3.0-or-later，可选）和 libwayland-client（MIT），
它们的说明和分发时的注意事项见 [THIRD-PARTY-NOTICES.zh-CN.md](THIRD-PARTY-NOTICES.zh-CN.md)。
