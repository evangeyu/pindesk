// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/pin_manager.h"

#include <algorithm>

namespace pd {

PinManager::PinManager(QObject *parent) : QObject(parent) {}

QUuid PinManager::add(PinState state)
{
    if (state.id.isNull() || m_pins.contains(state.id))
        state.id = QUuid::createUuid();
    if (state.baseSize.isEmpty())
        state.baseSize = state.image.size();
    state.order = m_nextOrder++;
    const QUuid id = state.id;
    m_pins.insert(id, state);
    m_order.append(id);
    emit added(id);
    return id;
}

bool PinManager::close(const QUuid &id, bool recycle)
{
    auto it = m_pins.find(id);
    if (it == m_pins.end())
        return false;
    if (recycle) {
        m_closed.append(it.value());
        trimClosed();
    }
    m_pins.erase(it);
    m_order.removeAll(id);
    const bool wasHidden = m_hidden.remove(id);
    emit removed(id);
    if (wasHidden)
        emit visibilityChanged();
    return true;
}

const PinState *PinManager::find(const QUuid &id) const
{
    auto it = m_pins.constFind(id);
    return it == m_pins.constEnd() ? nullptr : &it.value();
}

QList<QUuid> PinManager::ids() const
{
    return m_order;
}

bool PinManager::modify(const QUuid &id, const std::function<void(PinState &)> &change)
{
    auto it = m_pins.find(id);
    if (it == m_pins.end())
        return false;
    change(it.value());
    it.value().id = id;  // the id is not editable
    emit changed(id);
    return true;
}

bool PinManager::toggleAllHidden()
{
    if (!m_hidden.isEmpty()) {
        m_hidden.clear();
        emit visibilityChanged();
        return false;
    }
    if (m_order.isEmpty())
        return false;
    m_hidden = QSet<QUuid>(m_order.cbegin(), m_order.cend());
    emit visibilityChanged();
    return true;
}

void PinManager::setHiddenSet(const QSet<QUuid> &ids)
{
    QSet<QUuid> valid;
    for (const QUuid &id : ids) {
        if (m_pins.contains(id))
            valid.insert(id);
    }
    if (valid == m_hidden)
        return;
    m_hidden = valid;
    emit visibilityChanged();
}

void PinManager::reveal(const QUuid &id)
{
    if (m_hidden.remove(id))
        emit visibilityChanged();
}

qint64 PinManager::closedBytes() const
{
    qint64 sum = 0;
    for (const PinState &s : m_closed)
        sum += s.image.sizeInBytes();
    return sum;
}

bool PinManager::restoreLastClosed(QUuid *restored)
{
    if (m_closed.isEmpty())
        return false;
    PinState state = m_closed.takeLast();
    const QUuid id = add(std::move(state));
    if (restored)
        *restored = id;
    return true;
}

void PinManager::trimClosed()
{
    while (m_closed.size() > kMaxClosed)
        m_closed.removeFirst();
    // Keep the newest entries within the memory limit; one oversized image is dropped too.
    while (!m_closed.isEmpty() && closedBytes() > kMaxClosedBytes)
        m_closed.removeFirst();
}

}  // namespace pd
