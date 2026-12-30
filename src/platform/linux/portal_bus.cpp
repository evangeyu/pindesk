// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/linux/portal_bus.h"

#include "core/i18n.h"
#include "platform/platform.h"

#include <QCoreApplication>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QHash>
#include <QPointer>
#include <QRandomGenerator>
#include <QSet>

#include <utility>

namespace pd::portal {

namespace {

struct Waiter {
    QPointer<QObject> context;
    IdentityCallback done;
};

struct State {
    int generation = 0;
    bool open = false;
    bool spoke = false;
    QString connectionName;
    Identity identity = Identity::Pending;
    QString detail;
    QList<Waiter> waiting;
    QHash<QString, int> holds;
    QSet<QString> retiring;
};

State &state()
{
    static State s;
    return s;
}

void settle(Identity identity, const QString &detail)
{
    State &s = state();
    s.identity = identity;
    s.detail = detail;
    const QList<Waiter> waiting = std::exchange(s.waiting, {});
    for (const Waiter &w : waiting) {
        if (w.context)
            w.done(identity, detail);
    }
}

void sendRegistration(QDBusConnection connection)
{
    State &s = state();
    s.identity = Identity::Pending;
    s.detail.clear();
    if (!connection.isConnected()) {
        settle(Identity::NoService, i18n("There is no session bus"));
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(service(), objectPath(), QStringLiteral("org.freedesktop.host.portal.Registry"),
                                                       QStringLiteral("Register"));
    call << platform::desktopId() << QVariantMap();
    // The portal service may have to be started first, which takes a moment at login.
    auto *watcher = new QDBusPendingCallWatcher(connection.asyncCall(call, 30000), QCoreApplication::instance());
    const int generation = s.generation;
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [generation](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (generation != state().generation)
            return;
        const QDBusPendingReply<> reply = *w;
        if (!reply.isError()) {
            settle(Identity::Registered, QString());
            return;
        }
        const QDBusError error = reply.error();
        switch (error.type()) {
        case QDBusError::UnknownMethod:
        case QDBusError::UnknownInterface:
        case QDBusError::UnknownObject:
            settle(Identity::Unsupported, error.message());
            break;
        case QDBusError::ServiceUnknown:
        case QDBusError::NoReply:
        case QDBusError::Disconnected:
            settle(Identity::NoService, error.message());
            break;
        default:
            settle(Identity::Refused, error.message());
            break;
        }
    });
}

}  // namespace

QString service()
{
    return QStringLiteral("org.freedesktop.portal.Desktop");
}

QString objectPath()
{
    return QStringLiteral("/org/freedesktop/portal/desktop");
}

QDBusConnection bus()
{
    State &s = state();
    if (!s.open) {
        s.open = true;
        s.spoke = false;
        s.connectionName = QStringLiteral("pindesk-portal-%1").arg(++s.generation);
        sendRegistration(QDBusConnection::connectToBus(QDBusConnection::SessionBus, s.connectionName));
    }
    return QDBusConnection(s.connectionName);
}

static void retireCurrent()
{
    State &s = state();
    if (!s.open)
        return;
    if (s.holds.value(s.connectionName) > 0)
        s.retiring.insert(s.connectionName);
    else
        QDBusConnection::disconnectFromBus(s.connectionName);
    s.open = false;
    s.spoke = false;
}

void hold(const QString &connectionName)
{
    if (connectionName.isEmpty())
        return;
    State &s = state();
    if (s.open && connectionName == s.connectionName)
        s.spoke = true;
    ++s.holds[connectionName];
}

void release(const QString &connectionName)
{
    if (connectionName.isEmpty())
        return;
    State &s = state();
    auto it = s.holds.find(connectionName);
    if (it == s.holds.end())
        return;
    if (--it.value() <= 0) {
        s.holds.erase(it);
        if (s.retiring.remove(connectionName))
            QDBusConnection::disconnectFromBus(connectionName);
    }
}

void reset()
{
    State &s = state();
    retireCurrent();
    ++s.generation;  // answers for the old connection no longer count
    s.identity = Identity::Pending;
    s.detail.clear();
    // Whoever waited for the old connection asks again on the new one.
    const QList<Waiter> waiting = std::exchange(s.waiting, {});
    bus();
    for (const Waiter &w : waiting) {
        if (w.context)
            whenIdentityKnown(w.context, w.done);
    }
}

void registerAgain()
{
    State &s = state();
    if (!s.open || s.spoke) {
        reset();
        return;
    }
    ++s.generation;
    sendRegistration(QDBusConnection(s.connectionName));
}

void whenIdentityKnown(QObject *context, IdentityCallback done)
{
    bus();
    State &s = state();
    if (s.identity != Identity::Pending) {
        done(s.identity, s.detail);
        return;
    }
    s.waiting.append({context, std::move(done)});
}

bool unitNamedAfterApplication()
{
    QFile file(QStringLiteral("/proc/self/cgroup"));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(file.readAll());
    for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // 0::/user.slice/.../app.slice/app-<launcher>-<desktop id>-<n>.scope
        const QString unit = line.section(QLatin1Char('/'), -1);
        if (unit.startsWith(QLatin1String("app-")) && unit.contains(platform::desktopId()))
            return true;
    }
    return false;
}

QString newToken()
{
    return QStringLiteral("pindesk_%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
}

// ---------------------------------------------------------------------------------------

Request::Request(QObject *context, Done done) : QObject(context), m_done(std::move(done))
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        // Tell the portal we stopped waiting, then give up locally.
        if (!m_path.isEmpty()) {
            QDBusConnection(m_connection).asyncCall(QDBusMessage::createMethodCall(
                service(), m_path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
        }
        finish(false, 2, {}, i18n("The desktop did not answer in time"));
    });
}

Request::~Request()
{
    if (m_held) {
        m_held = false;
        release(m_connection);
    }
}

Request *Request::send(const QDBusMessage &call, const QString &token, int timeoutMs, QObject *context, Done done)
{
    auto *request = new Request(context, std::move(done));
    QDBusConnection connection = bus();
    request->m_connection = connection.name();
    if (!connection.isConnected()) {
        QTimer::singleShot(0, request, [request] { request->finish(false, 2, {}, i18n("There is no session bus")); });
        return request;
    }
    hold(request->m_connection);
    request->m_held = true;
    // Subscribe to the expected handle before calling, so the answer cannot be missed.
    QString sender = connection.baseService();
    if (sender.startsWith(QLatin1Char(':')))
        sender.remove(0, 1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    request->subscribe(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token));

    auto *watcher = new QDBusPendingCallWatcher(connection.asyncCall(call, 30000), request);
    connect(watcher, &QDBusPendingCallWatcher::finished, request, [request](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (request->m_finished)
            return;
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            request->finish(false, 2, {}, reply.error().message());
            return;
        }
        const QString actual = reply.value().path();
        if (actual != request->m_path) {
            // Old portals choose their own handle; listen there instead.
            request->unsubscribe();
            request->subscribe(actual);
        }
    });
    request->m_timeout.start(timeoutMs);
    return request;
}

void Request::subscribe(const QString &path)
{
    m_path = path;
    QDBusConnection(m_connection).connect(service(), path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                                          this, SLOT(onResponse(uint, QVariantMap)));
}

void Request::unsubscribe()
{
    if (m_path.isEmpty())
        return;
    QDBusConnection(m_connection).disconnect(service(), m_path, QStringLiteral("org.freedesktop.portal.Request"),
                                             QStringLiteral("Response"), this, SLOT(onResponse(uint, QVariantMap)));
    m_path.clear();
}

void Request::onResponse(uint response, const QVariantMap &results)
{
    finish(true, response, results, QString());
}

void Request::finish(bool delivered, uint response, const QVariantMap &results, const QString &error)
{
    if (m_finished)
        return;
    m_finished = true;
    m_timeout.stop();
    unsubscribe();
    if (m_held) {
        m_held = false;
        release(m_connection);
    }
    const Done done = std::move(m_done);
    deleteLater();
    if (done)
        done(delivered, response, results, error);
}

}  // namespace pd::portal
