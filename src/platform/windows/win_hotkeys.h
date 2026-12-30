// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Windows global hotkeys through RegisterHotKey. Nothing is registered unless the
// user configured a key, so SETUNA2 and other tools keep theirs.
#pragma once

#include <QAbstractNativeEventFilter>
#include <QHash>
#include <QKeySequence>
#include <QObject>

namespace pd {

class WinHotkeys : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit WinHotkeys(QObject *parent = nullptr);
    ~WinHotkeys() override;

    // Returns false with a message when the key is taken or cannot be expressed.
    bool registerHotkey(const QString &action, const QKeySequence &sequence, QString *error);
    void unregisterAll();
    QStringList registered() const { return m_actions.values(); }

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

signals:
    void triggered(const QString &action);

private:
    QHash<int, QString> m_actions;  // hotkey id -> action
    int m_nextId = 1;
};

}  // namespace pd
