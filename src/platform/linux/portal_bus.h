// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// What every xdg-desktop-portal client of this program shares: one bus connection that
// has told the portal which application it belongs to, and the Request/Response pattern.
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include <functional>

namespace pd::portal {

QString service();     // org.freedesktop.portal.Desktop
QString objectPath();  // /org/freedesktop/portal/desktop

// This program's own connection for portal calls. The portal decides once, at the first
// call it sees on a connection, which application is talking. A process started from a
// terminal would be taken for the terminal; a connection of our own lets the
// registration below be the first thing said on it.
QDBusConnection bus();

// Starts over with a fresh connection, e.g. after the launcher entry was installed or when the
// portal is new on the bus.
void reset();
// Says who we are again on the same connection unless another portal call has already used it;
// in that case it switches to a fresh connection while keeping the old one open for waiters.
void registerAgain();
// Marks the connection as having made a portal call beyond Registry.Register, and keeps it open
// until release() even if reset() or registerAgain() switches to a fresh connection meanwhile.
void hold(const QString &connectionName);
void release(const QString &connectionName);

enum class Identity {
    Pending,
    Registered,   // the portal knows this connection as our desktop id
    Unsupported,  // a portal older than the host registry; it goes by the systemd unit name
    Refused,      // e.g. no launcher entry with our desktop id
    NoService,    // no portal on the bus
};
using IdentityCallback = std::function<void(Identity, const QString &detail)>;
// Calls back once the portal has answered the registration; at once when it already has.
void whenIdentityKnown(QObject *context, IdentityCallback done);

// True when systemd runs this process in a unit named after the application (started
// from the launcher or at login). That is where an old portal takes the identity from.
bool unitNamedAfterApplication();

QString newToken();

// One portal request: subscribes to the Response before calling, follows the handle the
// portal actually returns, reports once and deletes itself.
class Request : public QObject
{
    Q_OBJECT
public:
    // delivered = false: the call failed or timed out (see error); the request never got a Response.
    using Done = std::function<void(bool delivered, uint response, const QVariantMap &results, const QString &error)>;

    // The options map inside `call` must carry handle_token = token.
    static Request *send(const QDBusMessage &call, const QString &token, int timeoutMs, QObject *context, Done done);
    ~Request() override;

private slots:
    void onResponse(uint response, const QVariantMap &results);

private:
    Request(QObject *context, Done done);
    void subscribe(const QString &path);
    void unsubscribe();
    void finish(bool delivered, uint response, const QVariantMap &results, const QString &error);

    Done m_done;
    QString m_path;
    QString m_connection;
    QTimer m_timeout;
    bool m_finished = false;
    bool m_held = false;
};

}  // namespace pd::portal
