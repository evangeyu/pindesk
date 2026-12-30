// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/linux/portal_shortcuts.h"

#include "core/i18n.h"
#include "platform/linux/portal_bus.h"
#include "platform/platform.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QSet>
#include <QTimer>

namespace pd {

// One entry of the portal's a(sa{sv}) shortcut lists.
struct PortalShortcut {
    QString id;
    QVariantMap options;
};

static QDBusArgument &operator<<(QDBusArgument &argument, const PortalShortcut &shortcut)
{
    argument.beginStructure();
    argument << shortcut.id << shortcut.options;
    argument.endStructure();
    return argument;
}

static const QDBusArgument &operator>>(const QDBusArgument &argument, PortalShortcut &shortcut)
{
    argument.beginStructure();
    argument >> shortcut.id >> shortcut.options;
    argument.endStructure();
    return argument;
}

}  // namespace pd

Q_DECLARE_METATYPE(pd::PortalShortcut)

namespace pd {

namespace {

const QString kInterface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
// Stable, so that a desktop which cannot tell who we are still files the bindings in one place.
const QString kSessionToken = QStringLiteral("pindesk");
// A held key repeats. Without a release in between, activations closer together than
// this belong to the same press.
constexpr qint64 kRepeatGapMs = 1500;
constexpr int kStartAttempts = 6;
constexpr int kIdentityRetryMs = 300;

QList<PortalShortcut> decode(const QVariant &value)
{
    if (value.userType() == qMetaTypeId<QDBusArgument>())
        return qdbus_cast<QList<PortalShortcut>>(value.value<QDBusArgument>());
    return value.value<QList<PortalShortcut>>();
}

}  // namespace

PortalShortcuts::PortalShortcuts(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<QList<PortalShortcut>>();
    m_clock.start();
}

PortalShortcuts::~PortalShortcuts()
{
    closeSession();
}

void PortalShortcuts::start(const QList<ShortcutAction> &actions)
{
    closeSession();
    ++m_generation;
    m_actions = actions;
    m_bindings.clear();
    m_reason.clear();
    m_boundThisRun = false;
    m_attempt = 0;
    m_state = State::Starting;
    emit changed();
    begin();
}

void PortalShortcuts::stop()
{
    closeSession();
    ++m_generation;
    m_bindings.clear();
    m_reason.clear();
    m_state = State::Off;
    emit changed();
}

void PortalShortcuts::begin()
{
    const quint64 generation = m_generation;
    portal::whenIdentityKnown(this, [this, generation](portal::Identity identity, const QString &detail) {
        if (generation != m_generation)
            return;
        watchService();
        switch (identity) {
        case portal::Identity::Registered:
            createSession();
            break;
        case portal::Identity::Unsupported:
            // An older portal goes by the systemd unit. Started from a terminal that is the
            // terminal's unit, and the keys would be filed under the terminal program.
            if (portal::unitNamedAfterApplication())
                createSession();
            else
                fail(i18n("the portal of this desktop does not recognise programs started from a terminal; start it from the launcher or "
                          "at login"));
            break;
        case portal::Identity::NoService:
            // Right after login the portal may not be answering yet.
            if (m_attempt < kStartAttempts) {
                ++m_attempt;
                QTimer::singleShot(5000, this, [this, generation] {
                    if (generation != m_generation)
                        return;
                    portal::registerAgain();
                    begin();
                });
            } else {
                fail(i18n("this desktop has no xdg-desktop-portal service"));
            }
            break;
        case portal::Identity::Refused:
            // Right after `install` wrote the launcher entry, xdg-desktop-portal's directory
            // monitor may not have noticed the new file yet. registerAgain() reuses the connection
            // unless another call has already used it, in which case it switches to a fresh one
            // while keeping the old one open for any waiting capture.
            if (!platform::installedDesktopEntry().isEmpty() && m_attempt < kStartAttempts) {
                ++m_attempt;
                QTimer::singleShot(kIdentityRetryMs, this, [this, generation] {
                    if (generation != m_generation)
                        return;
                    portal::registerAgain();
                    begin();
                });
                break;
            }
            [[fallthrough]];
        default:
            fail(i18n("the desktop does not know this program (%1). Run pindesk install to install the launcher entry")
                     .arg(detail.isEmpty() ? i18n("no launcher entry") : detail));
            break;
        }
    });
}

void PortalShortcuts::watchService()
{
    const QDBusConnection connection = portal::bus();
    if (m_watcher && m_connection == connection.name())
        return;
    if (m_watcher)
        m_watcher->deleteLater();
    m_connection = connection.name();
    m_watcher = new QDBusServiceWatcher(portal::service(), connection, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
                // A portal that is new on the bus has forgotten both who we are and the session:
                // one that took the name over from the old one, or a restarted one. A restart
                // comes as two changes, the name given up and the name taken; the second counts.
                if (newOwner.isEmpty() || m_state == State::Off)
                    return;
                m_session.clear();
                // On a fresh connection: the portal takes one registration for each connection, and
                // one of ours may still be on its way on the old one (it may be what started the portal).
                portal::reset();
                start(m_actions);
            });
}

void PortalShortcuts::createSession()
{
    const QString token = portal::newToken();
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("session_handle_token"), kSessionToken);
    QDBusMessage call = QDBusMessage::createMethodCall(portal::service(), portal::objectPath(), kInterface, QStringLiteral("CreateSession"));
    call << options;

    const quint64 generation = m_generation;
    portal::Request::send(call, token, 60 * 1000, this,
                          [this, generation](bool delivered, uint response, const QVariantMap &results, const QString &error) {
        if (generation != m_generation)
            return;
        if (!delivered) {
            fail(i18n("the portal of this desktop offers no global shortcuts (%1)").arg(error));
            return;
        }
        if (response != 0) {
            fail(i18n("the desktop refused the session for global shortcuts"));
            return;
        }
        // Specified as a string, sent as an object path by some implementations.
        const QVariant handle = results.value(QStringLiteral("session_handle"));
        m_session = handle.userType() == qMetaTypeId<QDBusObjectPath>() ? handle.value<QDBusObjectPath>().path() : handle.toString();
        if (m_session.isEmpty()) {
            fail(i18n("the desktop did not return a session for global shortcuts"));
            return;
        }
        QDBusConnection connection = portal::bus();
        connection.connect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("Activated"), this,
                           SLOT(onActivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
        connection.connect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("Deactivated"), this,
                           SLOT(onDeactivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
        connection.connect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("ShortcutsChanged"), this,
                           SLOT(onShortcutsChanged(QDBusMessage)));
        listShortcuts();
    });
}

void PortalShortcuts::listShortcuts()
{
    const QString token = portal::newToken();
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    QDBusMessage call = QDBusMessage::createMethodCall(portal::service(), portal::objectPath(), kInterface, QStringLiteral("ListShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(m_session)) << options;

    const quint64 generation = m_generation;
    portal::Request::send(call, token, 60 * 1000, this,
                          [this, generation](bool delivered, uint response, const QVariantMap &results, const QString &) {
        if (generation != m_generation)
            return;
        if (delivered && response == 0) {
            // The desktop restores what it saved for this application when the session opens.
            // Binding again would only make it ask the user once more (KDE opens its
            // shortcut settings on every bind), so that is left for actions it does not know yet.
            const QVariant shortcuts = results.value(QStringLiteral("shortcuts"));
            QSet<QString> known;
            for (const PortalShortcut &shortcut : decode(shortcuts))
                known.insert(shortcut.id);
            bool allKnown = !m_actions.isEmpty();
            for (const ShortcutAction &action : std::as_const(m_actions))
                allKnown = allKnown && known.contains(action.id);
            if (allKnown) {
                becomeActive(shortcuts);
                return;
            }
        }
        bindShortcuts();
    });
}

void PortalShortcuts::bindShortcuts()
{
    QList<PortalShortcut> list;
    for (const ShortcutAction &action : std::as_const(m_actions)) {
        PortalShortcut shortcut;
        shortcut.id = action.id;
        shortcut.options.insert(QStringLiteral("description"), action.description);
        const QString trigger = xdgTrigger(action.defaultKeys);
        if (!trigger.isEmpty())
            shortcut.options.insert(QStringLiteral("preferred_trigger"), trigger);
        list.append(shortcut);
    }
    const QString token = portal::newToken();
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    QDBusMessage call = QDBusMessage::createMethodCall(portal::service(), portal::objectPath(), kInterface, QStringLiteral("BindShortcuts"));
    call << QVariant::fromValue(QDBusObjectPath(m_session)) << QVariant::fromValue(list) << QString() << options;

    m_boundThisRun = true;
    const quint64 generation = m_generation;
    // Some desktops ask the user here and answer only when the dialog is closed.
    portal::Request::send(call, token, 10 * 60 * 1000, this,
                          [this, generation](bool delivered, uint response, const QVariantMap &results, const QString &error) {
        if (generation != m_generation)
            return;
        if (!delivered) {
            fail(i18n("registering the shortcuts with the desktop failed (%1)").arg(error));
            return;
        }
        if (response != 0) {
            fail(i18n("the shortcuts were not confirmed in the desktop's window"));
            return;
        }
        becomeActive(results.value(QStringLiteral("shortcuts")));
    });
}

void PortalShortcuts::setBindings(const QVariant &shortcuts)
{
    QHash<QString, PortalShortcut> byId;
    for (const PortalShortcut &shortcut : decode(shortcuts))
        byId.insert(shortcut.id, shortcut);
    m_bindings.clear();
    for (const ShortcutAction &action : std::as_const(m_actions)) {
        if (!byId.contains(action.id))
            continue;  // the desktop left this one out
        const QVariantMap options = byId.value(action.id).options;
        Binding binding;
        binding.id = action.id;
        binding.description = action.description;
        binding.trigger = options.value(QStringLiteral("trigger_description")).toString().trimmed();
        m_bindings.append(binding);
    }
}

void PortalShortcuts::becomeActive(const QVariant &shortcuts)
{
    setBindings(shortcuts);
    m_state = State::Active;
    emit changed();
}

void PortalShortcuts::fail(const QString &reason)
{
    closeSession();
    m_bindings.clear();
    m_reason = reason;
    m_state = State::Unavailable;
    emit changed();
}

void PortalShortcuts::closeSession()
{
    QDBusConnection connection(m_connection);
    if (connection.isConnected()) {
        connection.disconnect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("Activated"), this,
                              SLOT(onActivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
        connection.disconnect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("Deactivated"), this,
                              SLOT(onDeactivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
        connection.disconnect(portal::service(), portal::objectPath(), kInterface, QStringLiteral("ShortcutsChanged"), this,
                              SLOT(onShortcutsChanged(QDBusMessage)));
        if (!m_session.isEmpty()) {
            // The keys stay saved on the desktop's side; they are released until the next session.
            connection.asyncCall(QDBusMessage::createMethodCall(portal::service(), m_session, QStringLiteral("org.freedesktop.portal.Session"),
                                                                QStringLiteral("Close")));
        }
    }
    m_session.clear();
    m_held.clear();
}

void PortalShortcuts::onActivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &options)
{
    if (m_state != State::Active || session.path() != m_session)
        return;
    // One press, one action: the desktop repeats Activated while the key is held down,
    // which would paste the clipboard several times or flicker the pins.
    const qint64 now = m_clock.elapsed();
    const auto held = m_held.constFind(id);
    const bool repeat = held != m_held.constEnd() && now - held.value() < kRepeatGapMs;
    m_held.insert(id, now);
    if (repeat)
        return;
    QString token = options.value(QStringLiteral("activation_token")).toString();
    if (token.isEmpty())
        token = options.value(QStringLiteral("activation-token")).toString();
    if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    else
        qunsetenv("XDG_ACTIVATION_TOKEN");
    for (const ShortcutAction &action : std::as_const(m_actions)) {
        if (action.id == id) {
            emit activated(id);
            return;
        }
    }
}

void PortalShortcuts::onDeactivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
    if (session.path() == m_session)
        m_held.remove(id);
}

void PortalShortcuts::onShortcutsChanged(const QDBusMessage &message)
{
    // ShortcutsChanged(o session_handle, a(sa{sv}) shortcuts): the user edited a binding.
    const QVariantList arguments = message.arguments();
    if (m_state != State::Active || arguments.size() < 2 || arguments.at(0).value<QDBusObjectPath>().path() != m_session)
        return;
    setBindings(arguments.at(1));
    emit changed();
}

}  // namespace pd
