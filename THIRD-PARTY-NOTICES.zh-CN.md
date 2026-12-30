# 第三方组件

[English](THIRD-PARTY-NOTICES.md) | 简体中文

PinDesk 自身的代码按 [MIT](LICENSE) 发布。运行时动态链接下面的库，仓库里不包含它们的源码或二进制：

| 组件 | 用途 | 许可证 | 来源 |
| --- | --- | --- | --- |
| Qt 6（Core、Gui、Widgets、Network；Linux 上还有 DBus） | 界面、图像、进程间通信 | LGPL-3.0-only（也可选 GPL-2.0 / GPL-3.0 或商业许可） | https://www.qt.io/ |
| LayerShellQt | KDE Wayland 上让贴图置顶、可定位；只由可选模块 `libpindesk_layershell.so` 链接 | LGPL-3.0-or-later | https://invent.kde.org/plasma/layer-shell-qt |
| libwayland-client | 等待合成器处理完请求 | MIT | https://wayland.freedesktop.org/ |

单元测试另外使用 Qt Test（许可证同 Qt），不随程序分发。

## 分发时的注意事项

- **deb 包**只依赖发行版自己的 Qt、LayerShellQt 和 libwayland，不附带这些库。
- **Windows 安装包**会附带 Qt 的 DLL。Qt 以动态链接方式使用，用户可以换成自己构建的兼容版本；
  安装包里同时附上 LGPL-3.0 和 GPL-3.0 全文（`packaging/windows/licenses/`）。
- **macOS 应用**里带有 Qt 的框架，同样是动态链接，可以替换；替换后要重新签名
  （`codesign --force --deep --sign - PinDesk.app`）。同样的许可证全文在 `PinDesk.app/Contents/Resources/licenses`。
  附带的 Qt 版本的源码可从 https://download.qt.io/official_releases/qt/ 取得。

## 参考项目

README 列出的六个参考项目只用来对照行为和做法，没有复制它们的源码、图标或文案，
因此它们的许可证（包括 Flameshot 和 Shutter 的 GPL-3.0-or-later）不适用于本项目。
