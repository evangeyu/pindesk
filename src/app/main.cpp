// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// pindesk: capture a region of the screen and keep it on the desktop.
#include "app/cli.h"
#include "app/controller.h"
#include "app/ipc.h"
#include "platform/platform.h"
#include "storage/session_store.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <optional>
#include <string>

#ifdef Q_OS_WIN
#include <io.h>
#include <qt_windows.h>
#include <shellapi.h>
#endif

#ifndef PINDESK_VERSION
#define PINDESK_VERSION "0.0.0"
#endif

namespace {

#ifdef Q_OS_WIN
bool g_attachedConsole = false;

bool validStdHandle(DWORD id)
{
    const HANDLE handle = GetStdHandle(id);
    return handle && handle != INVALID_HANDLE_VALUE && GetFileType(handle) != FILE_TYPE_UNKNOWN;
}

void attachParentConsoleIfNeeded()
{
    const bool hasOut = validStdHandle(STD_OUTPUT_HANDLE);
    const bool hasErr = validStdHandle(STD_ERROR_HANDLE);
    if (hasOut && hasErr)
        return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    g_attachedConsole = true;
    FILE *dummy = nullptr;
    if (!hasOut)
        freopen_s(&dummy, "CONOUT$", "w", stdout);
    if (!hasErr)
        freopen_s(&dummy, "CONOUT$", "w", stderr);
}

void detachParentConsole()
{
    if (!g_attachedConsole)
        return;
    std::fflush(stdout);
    std::fflush(stderr);
    FILE *dummy = nullptr;
    freopen_s(&dummy, "NUL", "w", stdout);
    freopen_s(&dummy, "NUL", "w", stderr);
    FreeConsole();
    g_attachedConsole = false;
}

QStringList commandLineArguments(int, char **)
{
    QStringList args;
    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (wargv) {
        for (int i = 1; i < wargc; ++i)
            args.append(QString::fromWCharArray(wargv[i]));
        LocalFree(wargv);
    }
    return args;
}

void writeStream(FILE *stream, const QString &text)
{
    if (text.isEmpty())
        return;
    const int fd = _fileno(stream);
    const HANDLE handle = fd >= 0 ? reinterpret_cast<HANDLE>(_get_osfhandle(fd)) : INVALID_HANDLE_VALUE;
    // GetConsoleMode requires GENERIC_READ, which "CONOUT$" opened with "w" lacks.
    // Checking FILE_TYPE_CHAR and letting WriteConsoleW confirm works for both inherited and reattached consoles.
    if (handle != INVALID_HANDLE_VALUE && GetFileType(handle) == FILE_TYPE_CHAR) {
        const auto *data = reinterpret_cast<const wchar_t *>(text.utf16());
        DWORD remaining = DWORD(text.size());
        bool wroteConsole = false;
        while (remaining > 0) {
            const DWORD chunk = qMin<DWORD>(remaining, 16384);
            DWORD written = 0;
            if (!WriteConsoleW(handle, data, chunk, &written, nullptr))
                break;
            wroteConsole = true;
            data += written;
            remaining -= written;
        }
        if (wroteConsole)
            return;
    }
    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stream);
    std::fflush(stream);
}
#else
void attachParentConsoleIfNeeded() {}
void detachParentConsole() {}

QStringList commandLineArguments(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args.append(QString::fromLocal8Bit(argv[i]));
    return args;
}

void writeStream(FILE *stream, const QString &text)
{
    if (text.isEmpty())
        return;
    QTextStream(stream) << text << Qt::flush;
}
#endif

void outLine(const QString &text)
{
    writeStream(stdout, text + QLatin1Char('\n'));
}

void errLine(const QString &text)
{
    writeStream(stderr, text + QLatin1Char('\n'));
}

void print(const pd::ipc::Reply &reply)
{
    if (!reply.out.isEmpty())
        outLine(reply.out);
    if (!reply.err.isEmpty())
        errLine(reply.err);
}

void setIdentity()
{
    // Names the settings file and the folder of the saved session.
    QCoreApplication::setOrganizationName(QStringLiteral("pindesk"));
    QCoreApplication::setApplicationName(QStringLiteral("pindesk"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PINDESK_VERSION));
}

QJsonObject doctorOfMainProcess(const QString &cwd, int timeoutMs)
{
    const pd::ipc::Reply reply = pd::ipc::send({QStringLiteral("doctor"), QStringLiteral("--json")}, cwd, timeoutMs);
    return reply.delivered ? QJsonDocument::fromJson(reply.out.toUtf8()).object() : QJsonObject();
}

bool startDaemonDetached(QString *error)
{
#ifdef Q_OS_WIN
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    QString cmdLine = QStringLiteral("\"%1\" background").arg(exe);
    std::wstring wide = cmdLine.toStdWString();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    // bInheritHandles = FALSE prevents the background daemon from holding open a caller's stdout/stderr pipes.
    if (!CreateProcessW(nullptr, wide.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si,
                        &pi)) {
        if (error)
            *error = QStringLiteral("错误码 %1").arg(GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    QProcess daemon;
    daemon.setProgram(QCoreApplication::applicationFilePath());
    daemon.setArguments({QStringLiteral("background")});
    daemon.setStandardInputFile(QProcess::nullDevice());
    daemon.setStandardOutputFile(QProcess::nullDevice());
    daemon.setStandardErrorFile(QProcess::nullDevice());
    if (!daemon.startDetached()) {
        if (error)
            *error = daemon.errorString();
        return false;
    }
    return true;
#endif
}

// Launcher entry, start at login, and a running main process: everything in one go.
int runInstall(const pd::Command &command, const QString &cwd)
{
    QString message;
    if (!pd::platform::installDesktopEntry(&message)) {
        errLine(message);
        return 1;
    }
    outLine(QStringLiteral("已安装启动器条目：%1").arg(QDir::toNativeSeparators(pd::platform::desktopEntryPath())));

    int code = 0;
    if (command.noAutostart) {
        if (pd::platform::autostartEnabled())
            outLine(QStringLiteral("登录时自动启动：保持已有设置（%1）").arg(pd::platform::autostartEntryPath()));
    } else if (pd::platform::setAutostart(true, &message)) {
        outLine(message);
    } else {
        errLine(message);
        code = 1;
    }

    // A main process that is already running keeps its pins: it only looks again.
    const pd::ipc::Reply reload = pd::ipc::send({QStringLiteral("reload")}, cwd, 5000);
    if (reload.delivered && reload.code == 0) {
        outLine(QStringLiteral("常驻进程已在运行，已让它重新读取授权和快捷键"));
    } else {
        if (reload.delivered) {
            // An older build is running; it has to make room for this one.
            pd::ipc::send({QStringLiteral("quit")}, cwd, 5000);
            QThread::msleep(800);
        }
        QString startError;
        if (!startDaemonDetached(&startError)) {
            errLine(QStringLiteral("无法启动常驻进程：%1").arg(startError));
            return 1;
        }
    }

    // Wait until the main process answers and the desktop has replied about the shortcuts.
    QElapsedTimer waited;
    waited.start();
    QJsonObject doctor;
    while (waited.elapsed() < 15000) {
        doctor = doctorOfMainProcess(cwd, 2000);
        if (!doctor.isEmpty() && doctor.value(QStringLiteral("shortcutState")).toString() != QLatin1String("starting"))
            break;
        QThread::msleep(150);
    }
    if (doctor.isEmpty()) {
        errLine(QStringLiteral("常驻进程没有应答，请直接运行 pindesk 查看原因"));
        return 1;
    }
    if (!reload.delivered || reload.code != 0)
        outLine(doctor.value(QStringLiteral("tray")).toBool()
                    ? QStringLiteral("已启动常驻进程（托盘里有图标）")
                    : QStringLiteral("已启动常驻进程（没有托盘图标，用 pindesk manage 打开管理窗口）"));
    outLine(QStringLiteral("快捷键：%1").arg(doctor.value(QStringLiteral("shortcuts")).toString()));
    const bool kde = doctor.value(QStringLiteral("desktop")).toString().contains(QLatin1String("KDE"), Qt::CaseInsensitive);
    if (kde && doctor.value(QStringLiteral("shortcutsJustBound")).toBool())
        outLine(QStringLiteral("这是第一次注册：KDE 会打开一次快捷键设置页，可以在那里直接改键"));
    else if (doctor.value(QStringLiteral("shortcutState")).toString() == QLatin1String("starting"))
        outLine(QStringLiteral("如果桌面弹出了全局快捷键确认窗口，在里面确认后即可生效"));
    outLine(QStringLiteral("卸载：pindesk uninstall"));
    return code;
}

// Removes what this program wrote itself: its settings and the files of the saved session, by
// name, then the folders that are empty after that. Either both go or neither: not while PinDesk
// runs in another graphical session of the same user, nor when one of the two cannot be looked at,
// because then nobody knows whether it is in use or would stay behind.
int purge(const QString &dataDir)
{
    int code = 0;
    const auto refuse = [](const QString &why) {
        errLine(QStringLiteral("没有删除设置和保存的会话：%1").arg(why));
        return 1;
    };
    if (const QString why = pd::platform::savedSettingsProblem(); !why.isEmpty())
        return refuse(why);
    if (!dataDir.isEmpty() && pd::presenceOf(dataDir) == pd::Presence::Unknown)
        return refuse(QStringLiteral("无法查看 %1，请检查它和上级目录的权限").arg(dataDir));
    const bool hasSettings = pd::platform::hasSavedSettings();
    const bool hasData = !dataDir.isEmpty() && pd::presenceOf(dataDir) == pd::Presence::There;

    std::optional<pd::SessionStore> store;
    if (hasData) {
        store.emplace(dataDir);
        QString why;
        if (!store->lock(&why))
            return refuse(why);
        switch (store->clear(&why)) {
        case pd::SessionStore::Cleared::All:
            outLine(QStringLiteral("已删除保存的会话：%1").arg(dataDir));
            break;
        case pd::SessionStore::Cleared::Partly:
            errLine(QStringLiteral("保存的会话没有删干净，%1").arg(why));
            code = 1;
            break;
        case pd::SessionStore::Cleared::Nothing:
            return refuse(why);
        }
    }
    if (QString error; !pd::platform::removeSavedSettings(&error)) {
        errLine(error);
        code = 1;
    } else if (hasSettings) {
        outLine(QStringLiteral("已删除设置：%1").arg(pd::platform::settingsLocation()));
    }
    if (hasData) {
        store->unlock();
        // From here on the folder may be in use again.
        if (!QDir().rmdir(dataDir) && QDir(dataDir).exists())
            outLine(QStringLiteral("%1 里还有别的文件，没有动").arg(dataDir));
        QDir().rmdir(QFileInfo(dataDir).absolutePath());
    }
    return code;
}

int runUninstall(const pd::Command &command, const QString &cwd)
{
    int code = 0;

    if (pd::ipc::send({QStringLiteral("quit")}, cwd, 5000).delivered) {
        QElapsedTimer waited;
        waited.start();
        bool gone = false;
        while (!gone && waited.elapsed() < 8000) {
            QThread::msleep(150);
            QLockFile probe(pd::ipc::lockFilePath());
            probe.setStaleLockTime(0);
            gone = probe.tryLock(0);
        }
        if (gone) {
            outLine(QStringLiteral("已退出常驻进程"));
        } else {
            errLine(QStringLiteral("常驻进程没有退出"));
            code = 1;
        }
    }

    QString message;
    if (pd::platform::setAutostart(false, &message)) {
        if (!message.startsWith(QStringLiteral("没有")))
            outLine(message);
    } else {
        errLine(message);
        code = 1;
    }
    if (pd::platform::uninstallDesktopEntry(&message)) {
        outLine(message);
    } else {
        errLine(message);
        code = 1;
    }
    if (pd::platform::forgetDesktopShortcuts(&message)) {
        if (!message.isEmpty())
            outLine(message);
    } else {
        errLine(message);
        code = 1;
    }

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (command.purge) {
        code = qMax(code, purge(dataDir));
    } else if (pd::platform::hasSavedSettings() || QDir(dataDir).exists()) {
        outLine(QStringLiteral("设置和保存的会话没有动（uninstall --purge 会一并删除）"));
    }
    return code;
}

}  // namespace

int main(int argc, char **argv)
{
    attachParentConsoleIfNeeded();
    const QStringList arguments = commandLineArguments(argc, argv);
    const pd::Command command = pd::parseCommand(arguments);
    const QString workingDirectory = QDir::currentPath();

    if (command.kind == pd::Command::Kind::Invalid) {
        writeStream(stderr, command.error + QStringLiteral("\n\n") + pd::helpText());
        return 2;
    }
    if (command.kind == pd::Command::Kind::Help) {
        writeStream(stdout, pd::helpText());
        return 0;
    }
    if (command.kind == pd::Command::Kind::Version) {
        outLine(QStringLiteral("pindesk %1\nMIT License, Copyright (c) 2026 喻斌强").arg(QStringLiteral(PINDESK_VERSION)));
        return 0;
    }
    setIdentity();

    QLockFile lock(pd::ipc::lockFilePath());
    lock.setStaleLockTime(0);

    // First try to hand the command to a running main process. No display is needed for that.
    {
        QCoreApplication core(argc, argv);
        if (command.kind == pd::Command::Kind::Install)
            return runInstall(command, workingDirectory);
        if (command.kind == pd::Command::Kind::Uninstall)
            return runUninstall(command, workingDirectory);
        if (command.kind == pd::Command::Kind::InstallDesktop || command.kind == pd::Command::Kind::UninstallDesktop) {
            QString message;
            const bool ok = command.kind == pd::Command::Kind::InstallDesktop ? pd::platform::installDesktopEntry(&message)
                                                                               : pd::platform::uninstallDesktopEntry(&message);
            if (ok)
                outLine(message);
            else
                errLine(message);
            return ok ? 0 : 1;
        }
        const pd::ipc::Reply reply = pd::ipc::send(arguments, workingDirectory, 5000);
        if (reply.delivered) {
            print(reply);
            return reply.code;
        }
        // Two starts at the same moment (or `doctor` right after starting the daemon): wait for
        // the lock holder to open IPC rather than answering from a separate short-lived instance.
        // The holder may also be a program that is just leaving, or a command like this one.
        if (!lock.tryLock(0) && lock.error() == QLockFile::LockFailedError) {
            QElapsedTimer waited;
            waited.start();
            while (waited.elapsed() < 6000) {
                const pd::ipc::Reply retry = pd::ipc::send(arguments, workingDirectory, 5000);
                if (retry.delivered) {
                    print(retry);
                    return retry.code;
                }
                if (lock.tryLock(0))
                    break;
                QThread::msleep(100);
            }
            if (!lock.isLocked()) {
                errLine(QStringLiteral("另一个 pindesk 正在启动，但没有应答"));
                return 1;
            }
        }
        const bool standalone = command.kind == pd::Command::Kind::Doctor || command.kind == pd::Command::Kind::ClearSession;
        if (!command.canStartMainProcess() && !standalone) {
            errLine(QStringLiteral("pindesk 没有在运行"));
            return 3;
        }
        if (!lock.isLocked() && !standalone) {
            errLine(QStringLiteral("无法创建锁文件 %1，请检查它所在目录的权限").arg(QDir::toNativeSeparators(pd::ipc::lockFilePath())));
            return 1;
        }
    }

    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.pindesk"));
    QApplication::setApplicationDisplayName(QStringLiteral("PinDesk"));
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);

    if (command.kind == pd::Command::Kind::Doctor || command.kind == pd::Command::Kind::ClearSession) {
        if (command.kind == pd::Command::Kind::Doctor)
            lock.unlock();
        // Not running: answer from a short-lived instance without becoming the main process.
        pd::Controller controller;
        const pd::ipc::Reply reply = controller.execute(command, workingDirectory);
        print(reply);
        return reply.code;
    }

    pd::Controller controller;
    pd::ipc::Server server;
    server.setHandler([&controller](const QStringList &args, const QString &cwd, const QByteArray &activationToken) {
        const pd::Command remote = pd::parseCommand(args);
        if (remote.kind == pd::Command::Kind::Invalid) {
            pd::ipc::Reply reply;
            reply.delivered = true;
            reply.code = 2;
            reply.err = remote.error;
            return reply;
        }
        // Qt takes the token from here for the next window it shows. A mere question that arrives
        // in between must not take it away from a capture that is still waiting for its picture.
        if (remote.opensWindows()) {
            if (activationToken.isEmpty())
                qunsetenv("XDG_ACTIVATION_TOKEN");
            else
                qputenv("XDG_ACTIVATION_TOKEN", activationToken);
        }
        return controller.execute(remote, cwd);
    });
    QString error;
    if (!server.listen(&error)) {
        errLine(QStringLiteral("无法建立进程间通信：%1").arg(error));
        return 1;
    }

    controller.start();
    if (command.kind != pd::Command::Kind::Background) {
        QTimer::singleShot(0, &controller, [&controller, command, workingDirectory] {
            const pd::ipc::Reply reply = controller.execute(command, workingDirectory);
            print(reply);
            detachParentConsole();
        });
    } else {
        detachParentConsole();
    }
    return app.exec();
}
