// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "app/cli.h"

#include "core/i18n.h"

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
    return i18n(
        "Usage: pindesk [command] [options]\n"
        "\n"
        "  (no command), background   start the background process (tray / management window)\n"
        "  capture                    select a region and pin it to the desktop (on any monitor)\n"
        "      --copy                 also copy it to the clipboard\n"
        "      --copy-only            only copy it, no pin\n"
        "      --include-pins         keep existing pins in the picture (by default they step aside)\n"
        "  pin <image file>...        pin image files to the desktop\n"
        "  paste                      pin the image on the clipboard\n"
        "  toggle                     hide all pins / show those that were just hidden\n"
        "  undo-close                 reopen the last closed pin\n"
        "  manage                     open the management window\n"
        "  cancel                     cancel the capture in progress\n"
        "  list [--json]              list the pins and the current state\n"
        "  save <number|id> <file>    save a pin in its original pixels (the extension decides the format)\n"
        "  close <number|id|all>      close pins\n"
        "  doctor [--json]            report the capture method, the kind of pin windows and the monitors\n"
        "  clear-session              delete the session saved by this program (exported files stay)\n"
        "  install                    set everything up: launcher entry (on KDE also the permission to capture\n"
        "                             screen by screen), start at login, and start the background process now,\n"
        "                             which registers global shortcuts with the desktop\n"
        "                             (none on Windows by default; set them under “Options → Global hotkeys…” in the tray menu)\n"
        "      --no-autostart         do not start at login\n"
        "  uninstall                  end the background process and remove the entry, the start at login and the shortcuts\n"
        "      --purge                also delete the settings and the saved session\n"
        "  install-desktop            only install the launcher entry\n"
        "  uninstall-desktop          only delete the launcher entry\n"
        "  quit                       end the background process\n"
        "  --help, --version\n"
        "\n"
        "Exit codes: 0 success, 1 failure, 2 wrong usage, 3 the background process is not running, 4 busy.\n");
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
        cmd.error = i18n("%1 takes no arguments: %2").arg(name, rest.first());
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
                return invalid(i18n("capture: unknown option %1").arg(arg));
        }
        if (cmd.copy && cmd.copyOnly)
            return invalid(i18n("--copy and --copy-only cannot be used together"));
    } else if (name == QLatin1String("pin")) {
        cmd.kind = Command::Kind::Pin;
        cmd.files = rest;
        if (rest.isEmpty())
            return invalid(i18n("pin needs at least one image file"));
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
                return invalid(i18n("%1: unknown option %2").arg(name, arg));
        }
    } else if (name == QLatin1String("save")) {
        cmd.kind = Command::Kind::Save;
        if (rest.size() != 2)
            return invalid(i18n("Usage: save <number|id> <file>"));
        cmd.target = rest.at(0);
        cmd.files = {rest.at(1)};
    } else if (name == QLatin1String("close")) {
        cmd.kind = Command::Kind::Close;
        if (rest.size() != 1)
            return invalid(i18n("Usage: close <number|id|all>"));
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
                return invalid(i18n("install: unknown option %1").arg(arg));
        }
    } else if (name == QLatin1String("uninstall")) {
        cmd.kind = Command::Kind::Uninstall;
        for (const QString &arg : rest) {
            if (arg == QLatin1String("--purge"))
                cmd.purge = true;
            else
                return invalid(i18n("uninstall: unknown option %1").arg(arg));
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
        return invalid(i18n("Unknown command: %1").arg(name));
    }
    return cmd;
}

}  // namespace pd
