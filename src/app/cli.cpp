// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "app/cli.h"

namespace pd {

bool Command::canStartMainProcess() const
{
    switch (kind) {
    case Kind::Background:
    case Kind::Capture:
    case Kind::Pin:
    case Kind::Paste:
    case Kind::Manage:
        return true;
    default:
        return false;
    }
}

bool Command::opensWindows() const
{
    return canStartMainProcess() || kind == Kind::Toggle || kind == Kind::UndoClose;
}

bool Command::isLocal() const
{
    return kind == Kind::Help || kind == Kind::Version || kind == Kind::Install || kind == Kind::Uninstall
        || kind == Kind::InstallDesktop || kind == Kind::UninstallDesktop || kind == Kind::Invalid;
}

QString helpText()
{
    return QStringLiteral(
        "用法：pindesk [命令] [选项]\n"
        "\n"
        "  （不带命令）、background   启动常驻进程（托盘 / 管理窗口）\n"
        "  capture                    框选屏幕并贴在桌面上（每块显示器各自框选）\n"
        "      --copy                 贴图的同时复制到剪贴板\n"
        "      --copy-only            只复制，不贴图\n"
        "      --include-pins         让已有贴图留在画面里（默认先让开）\n"
        "  pin <图片文件>...           把图片文件贴到桌面\n"
        "  paste                      把剪贴板里的图片贴到桌面\n"
        "  toggle                     隐藏全部贴图 / 恢复刚才隐藏的那些\n"
        "  undo-close                 找回最近关闭的一张\n"
        "  manage                     打开贴图管理窗口\n"
        "  cancel                     取消正在进行的截图\n"
        "  list [--json]              列出贴图和当前状态\n"
        "  save <序号|标识> <文件>     把一张贴图的原图存成文件（格式看扩展名）\n"
        "  close <序号|标识|all>       关闭贴图\n"
        "  doctor [--json]            报告实际使用的取图方式、贴图窗口方式和各显示器\n"
        "  clear-session              删除本程序保存的会话（不动导出的文件）\n"
        "  install                    一次装好：启动器条目（KDE 上同时授权逐屏取图）、登录时自动启动，\n"
        "                             并立即启动常驻进程；常驻进程会向桌面注册全局快捷键\n"
        "                             （Windows 上默认不注册，在托盘“选项 → 全局热键…”里设置）\n"
        "      --no-autostart         不设置登录时自动启动\n"
        "  uninstall                  退出常驻进程，删除上面装的条目、自启动和快捷键绑定\n"
        "      --purge                同时删除设置和保存的会话\n"
        "  install-desktop            只安装启动器条目\n"
        "  uninstall-desktop          只删除启动器条目\n"
        "  quit                       退出常驻进程\n"
        "  --help, --version\n"
        "\n"
        "退出码：0 成功，1 失败，2 用法错误，3 常驻进程没有运行，4 正忙。\n");
}

Command parseCommand(const QStringList &arguments)
{
    Command cmd;
    if (arguments.isEmpty())
        return cmd;

    const QString name = arguments.first();
    const QStringList rest = arguments.mid(1);
    auto invalid = [&](const QString &why) {
        cmd.kind = Command::Kind::Invalid;
        cmd.error = why;
        return cmd;
    };
    auto noArguments = [&]() -> bool {
        if (rest.isEmpty())
            return true;
        cmd.error = QStringLiteral("%1 不接受参数：%2").arg(name, rest.first());
        cmd.kind = Command::Kind::Invalid;
        return false;
    };

    if (name == QLatin1String("--help") || name == QLatin1String("-h") || name == QLatin1String("help")) {
        cmd.kind = Command::Kind::Help;
    } else if (name == QLatin1String("--version") || name == QLatin1String("-v") || name == QLatin1String("version")) {
        cmd.kind = Command::Kind::Version;
    } else if (name == QLatin1String("background") || name == QLatin1String("daemon")) {
        cmd.kind = Command::Kind::Background;
        noArguments();
    } else if (name == QLatin1String("capture")) {
        cmd.kind = Command::Kind::Capture;
        for (const QString &arg : rest) {
            if (arg == QLatin1String("--copy"))
                cmd.copy = true;
            else if (arg == QLatin1String("--copy-only"))
                cmd.copyOnly = true;
            else if (arg == QLatin1String("--include-pins"))
                cmd.includePins = true;
            else
                return invalid(QStringLiteral("capture 不认识的选项：%1").arg(arg));
        }
        if (cmd.copy && cmd.copyOnly)
            return invalid(QStringLiteral("--copy 和 --copy-only 只能选一个"));
    } else if (name == QLatin1String("pin")) {
        cmd.kind = Command::Kind::Pin;
        cmd.files = rest;
        if (rest.isEmpty())
            return invalid(QStringLiteral("pin 需要至少一个图片文件"));
    } else if (name == QLatin1String("paste")) {
        cmd.kind = Command::Kind::Paste;
        noArguments();
    } else if (name == QLatin1String("toggle")) {
        cmd.kind = Command::Kind::Toggle;
        noArguments();
    } else if (name == QLatin1String("undo-close")) {
        cmd.kind = Command::Kind::UndoClose;
        noArguments();
    } else if (name == QLatin1String("manage")) {
        cmd.kind = Command::Kind::Manage;
        noArguments();
    } else if (name == QLatin1String("cancel")) {
        cmd.kind = Command::Kind::Cancel;
        noArguments();
    } else if (name == QLatin1String("quit")) {
        cmd.kind = Command::Kind::Quit;
        noArguments();
    } else if (name == QLatin1String("list") || name == QLatin1String("doctor")) {
        cmd.kind = name == QLatin1String("list") ? Command::Kind::List : Command::Kind::Doctor;
        for (const QString &arg : rest) {
            if (arg == QLatin1String("--json"))
                cmd.json = true;
            else
                return invalid(QStringLiteral("%1 不认识的选项：%2").arg(name, arg));
        }
    } else if (name == QLatin1String("save")) {
        cmd.kind = Command::Kind::Save;
        if (rest.size() != 2)
            return invalid(QStringLiteral("用法：save <序号|标识> <文件>"));
        cmd.target = rest.at(0);
        cmd.files = {rest.at(1)};
    } else if (name == QLatin1String("close")) {
        cmd.kind = Command::Kind::Close;
        if (rest.size() != 1)
            return invalid(QStringLiteral("用法：close <序号|标识|all>"));
        cmd.target = rest.at(0);
    } else if (name == QLatin1String("clear-session")) {
        cmd.kind = Command::Kind::ClearSession;
        noArguments();
    } else if (name == QLatin1String("install")) {
        cmd.kind = Command::Kind::Install;
        for (const QString &arg : rest) {
            if (arg == QLatin1String("--no-autostart"))
                cmd.noAutostart = true;
            else
                return invalid(QStringLiteral("install 不认识的选项：%1").arg(arg));
        }
    } else if (name == QLatin1String("uninstall")) {
        cmd.kind = Command::Kind::Uninstall;
        for (const QString &arg : rest) {
            if (arg == QLatin1String("--purge"))
                cmd.purge = true;
            else
                return invalid(QStringLiteral("uninstall 不认识的选项：%1").arg(arg));
        }
    } else if (name == QLatin1String("reload")) {
        cmd.kind = Command::Kind::Reload;
        noArguments();
    } else if (name == QLatin1String("install-desktop")) {
        cmd.kind = Command::Kind::InstallDesktop;
        noArguments();
    } else if (name == QLatin1String("uninstall-desktop")) {
        cmd.kind = Command::Kind::UninstallDesktop;
        noArguments();
    } else {
        return invalid(QStringLiteral("不认识的命令：%1").arg(name));
    }
    return cmd;
}

}  // namespace pd
