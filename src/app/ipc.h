// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Single instance: later invocations hand their command line to the main process
// over a local socket (a named pipe on Windows). Only the command, a protocol
// version and the textual result travel; images never do.
#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace pd::ipc {

constexpr int kProtocolVersion = 1;

struct Reply {
    bool delivered = false;  // a main process answered
    int code = 1;            // exit code for the calling process
    QString out;
    QString err;
};

// Per user and per graphical session.
QString endpoint();
QString lockFilePath();

Reply send(const QStringList &arguments, const QString &workingDirectory, int timeoutMs);

class Server : public QObject
{
    Q_OBJECT
public:
    using Handler = std::function<Reply(const QStringList &arguments, const QString &workingDirectory, const QByteArray &activationToken)>;

    explicit Server(QObject *parent = nullptr);
    void setHandler(Handler handler) { m_handler = std::move(handler); }
    bool listen(QString *error);

private:
    void onConnection();

    QLocalServer m_server;
    Handler m_handler;
};

}  // namespace pd::ipc
