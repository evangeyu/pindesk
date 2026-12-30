// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Global shortcuts through xdg-desktop-portal (KDE Plasma, GNOME 48+, Hyprland ...).
// The desktop owns the bindings: it shows them in its own shortcut settings, keeps what
// the user changed there, and tells this program when one is pressed.
#pragma once

#include "core/shortcut_spec.h"

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QVariantMap>

class QDBusServiceWatcher;

namespace pd {

class PortalShortcuts : public QObject
{
    Q_OBJECT
public:
    enum class State { Off, Starting, Active, Unavailable };
    struct Binding {
        QString id;
        QString description;
        QString trigger;  // as the desktop describes it; empty when no key is assigned
    };

    explicit PortalShortcuts(QObject *parent = nullptr);
    ~PortalShortcuts() override;

    // Registers the actions, or starts over when called again.
    void start(const QList<ShortcutAction> &actions);
    void stop();

    State state() const { return m_state; }
    QString reason() const { return m_reason; }  // why Unavailable
    QList<Binding> bindings() const { return m_bindings; }
    // True when the desktop was asked to bind in this run, i.e. the actions were new to it.
    bool boundThisRun() const { return m_boundThisRun; }

signals:
    void activated(const QString &id);
    void changed();

private slots:
    void onActivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
    void onDeactivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
    void onShortcutsChanged(const QDBusMessage &message);

private:
    void begin();
    void createSession();
    void listShortcuts();
    void bindShortcuts();
    void becomeActive(const QVariant &shortcuts);
    void fail(const QString &reason);
    void closeSession();
    void watchService();
    void setBindings(const QVariant &shortcuts);

    QList<ShortcutAction> m_actions;
    QList<Binding> m_bindings;
    State m_state = State::Off;
    QString m_reason;
    QString m_session;
    QString m_connection;  // the bus connection the session and the subscriptions live on
    quint64 m_generation = 0;
    bool m_boundThisRun = false;
    int m_attempt = 0;
    QElapsedTimer m_clock;
    QHash<QString, qint64> m_held;  // id -> time of the latest Activated while the key is down
    QDBusServiceWatcher *m_watcher = nullptr;
};

}  // namespace pd
