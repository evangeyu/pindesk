// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// macOS global hotkeys through Carbon's RegisterEventHotKey, which needs no accessibility permission.
#pragma once

#include <QHash>
#include <QKeySequence>
#include <QObject>
#include <QStringList>

struct OpaqueEventHandlerRef;
struct OpaqueEventHotKeyRef;

namespace pd {

class MacHotkeys : public QObject
{
    Q_OBJECT
public:
    explicit MacHotkeys(QObject *parent = nullptr);
    ~MacHotkeys() override;

    // Returns false with a message when the key is taken or cannot be expressed.
    bool registerHotkey(const QString &action, const QKeySequence &sequence, QString *error);
    void unregisterAll();
    QStringList registered() const;

    void pressed(quint32 id);  // called by the event handler

signals:
    void triggered(const QString &action);

private:
    struct Entry {
        QString action;
        OpaqueEventHotKeyRef *ref = nullptr;
    };
    QHash<quint32, Entry> m_entries;  // by hotkey id
    quint32 m_nextId = 1;
    OpaqueEventHandlerRef *m_handler = nullptr;
};

}  // namespace pd
