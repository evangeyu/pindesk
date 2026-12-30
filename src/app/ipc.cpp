// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "app/ipc.h"

#include "core/i18n.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace pd::ipc {

namespace {

constexpr qint64 kMaxMessage = 64 * 1024;

[[maybe_unused]] QString sanitized(QString text)
{
    for (QChar &c : text) {
        if (!c.isLetterOrNumber() && c != QLatin1Char('-') && c != QLatin1Char('_'))
            c = QLatin1Char('_');
    }
    return text.isEmpty() ? QStringLiteral("default") : text;
}

// One main process per graphical session of the user.
QString sessionKey()
{
#ifdef Q_OS_WIN
    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    return sanitized(qEnvironmentVariable("USERNAME") + QLatin1Char('-') + QString::number(sessionId));
#elif defined(Q_OS_MACOS)
    // One session per user. (DISPLAY is only set in terminals, when an X server is installed.)
    return QStringLiteral("aqua");
#else
    QString display = qEnvironmentVariable("WAYLAND_DISPLAY");
    if (display.isEmpty())
        display = qEnvironmentVariable("DISPLAY");
    return sanitized(QFileInfo(display).fileName().isEmpty() ? display : QFileInfo(display).fileName());
#endif
}

QString runtimeDir()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return dir;
}

}  // namespace

QString endpoint()
{
#ifdef Q_OS_WIN
    return QStringLiteral("pindesk-") + sessionKey();  // becomes \\.\pipe\pindesk-...
#else
    return runtimeDir() + QStringLiteral("/pindesk-") + sessionKey() + QStringLiteral(".sock");
#endif
}

QString lockFilePath()
{
#ifdef Q_OS_WIN
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/pindesk-")
        + sessionKey() + QStringLiteral(".lock");
#else
    return runtimeDir() + QStringLiteral("/pindesk-") + sessionKey() + QStringLiteral(".lock");
#endif
}

Reply send(const QStringList &arguments, const QString &workingDirectory, int timeoutMs)
{
    Reply reply;
    QLocalSocket socket;
    socket.connectToServer(endpoint());
    if (!socket.waitForConnected(qMin(timeoutMs, 1500)))
        return reply;

    QJsonObject request;
    request.insert(QStringLiteral("v"), kProtocolVersion);
    request.insert(QStringLiteral("argv"), QJsonArray::fromStringList(arguments));
    request.insert(QStringLiteral("cwd"), workingDirectory);
    // On Wayland: the right to take the focus, given to whoever the user just started.
    const QString token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    if (!token.isEmpty())
        request.insert(QStringLiteral("activationToken"), token);
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    if (!socket.waitForBytesWritten(timeoutMs))
        return reply;

    QByteArray line;
    while (!line.endsWith('\n')) {
        if (!socket.bytesAvailable() && !socket.waitForReadyRead(timeoutMs))
            break;
        line += socket.readAll();
        if (line.size() > kMaxMessage)
            break;
    }
    const QJsonObject answer = QJsonDocument::fromJson(line).object();
    if (answer.isEmpty())
        return reply;
    reply.delivered = true;
    reply.code = answer.value(QStringLiteral("code")).toInt(1);
    reply.out = answer.value(QStringLiteral("out")).toString();
    reply.err = answer.value(QStringLiteral("err")).toString();
    return reply;
}

Server::Server(QObject *parent) : QObject(parent)
{
    // Only the same user may connect.
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &Server::onConnection);
}

bool Server::listen(QString *error)
{
    const QString name = endpoint();
#ifndef Q_OS_WIN
    QDir().mkpath(QFileInfo(name).absolutePath());
#endif
    // The caller holds the start lock, so a leftover socket file belongs to nobody.
    QLocalServer::removeServer(name);
    if (m_server.listen(name))
        return true;
    if (error)
        *error = m_server.errorString();
    return false;
}

void Server::onConnection()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        auto *buffer = new QByteArray;
        connect(socket, &QLocalSocket::disconnected, socket, [socket, buffer] {
            delete buffer;
            socket->deleteLater();
        });
        connect(socket, &QLocalSocket::readyRead, socket, [this, socket, buffer] {
            *buffer += socket->readAll();
            if (buffer->size() > kMaxMessage) {
                socket->abort();
                return;
            }
            const int end = buffer->indexOf('\n');
            if (end < 0)
                return;
            const QJsonObject request = QJsonDocument::fromJson(buffer->left(end)).object();
            buffer->clear();

            Reply reply;
            if (request.value(QStringLiteral("v")).toInt() != kProtocolVersion) {
                reply.code = 1;
                reply.err = i18n("The command line program and the background process are different versions; quit the old background "
                                 "process first");
            } else if (m_handler) {
                QStringList arguments;
                const QJsonArray argv = request.value(QStringLiteral("argv")).toArray();
                for (const QJsonValue &value : argv)
                    arguments.append(value.toString());
                reply = m_handler(arguments, request.value(QStringLiteral("cwd")).toString(),
                                  request.value(QStringLiteral("activationToken")).toString().toUtf8());
            }
            QJsonObject answer;
            answer.insert(QStringLiteral("v"), kProtocolVersion);
            answer.insert(QStringLiteral("code"), reply.code);
            answer.insert(QStringLiteral("out"), reply.out);
            answer.insert(QStringLiteral("err"), reply.err);
            socket->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
            socket->flush();
            socket->disconnectFromServer();
        });
    }
}

}  // namespace pd::ipc
