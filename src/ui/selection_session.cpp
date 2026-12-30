// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/selection_session.h"

#include "core/i18n.h"
#include "ui/selection_overlay.h"

#include <QGuiApplication>
#include <QScreen>

namespace pd {

SelectionSession::SelectionSession(const QList<ScreenFrame> &frames, WindowBackend *backend, QObject *parent)
    : QObject(parent), m_frames(frames), m_backend(backend)
{
}

SelectionSession::~SelectionSession()
{
    close();
}

QList<SelectionOverlay *> SelectionSession::overlays() const
{
    QList<SelectionOverlay *> out;
    for (const auto &o : m_overlays) {
        if (o)
            out.append(o.data());
    }
    return out;
}

int SelectionSession::start()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    QStringList covered;
    for (const ScreenFrame &frame : std::as_const(m_frames)) {
        // A frame belongs to the screen it was read from, found again by name.
        QScreen *screen = nullptr;
        for (QScreen *s : screens) {
            if (s->name() == frame.screenName) {
                screen = s;
                break;
            }
        }
        if (!screen) {
            m_notes.append(i18n("Screen %1 disappeared after the capture and was skipped").arg(frame.screenName));
            continue;
        }
        if (frame.image.isNull() || frame.logicalSize.isEmpty())
            continue;

        auto *overlay = new SelectionOverlay(frame, screen, m_backend);
        connect(overlay, &SelectionOverlay::selectionStarted, this, [this, overlay] {
            for (const auto &other : std::as_const(m_overlays)) {
                if (other && other != overlay)
                    other->clearSelection();
            }
            m_active = overlay;
        });
        connect(overlay, &SelectionOverlay::committed, this, [this, overlay](const QRect &px, bool copyOnly) {
            if (m_done)
                return;
            m_done = true;
            emit picked(overlay->frame(), px, copyOnly);
        });
        connect(overlay, &SelectionOverlay::cancelRequested, this, [this] {
            if (m_done)
                return;
            m_done = true;
            emit cancelled();
        });
        connect(overlay, &SelectionOverlay::keyPressed, this, [this, overlay](int key, Qt::KeyboardModifiers mods) {
            // Keys go to the overlay that owns the selection, wherever the keyboard focus is.
            SelectionOverlay *target = m_active ? m_active.data() : overlay;
            target->handleKey(key, mods);
        });
        m_overlays.append(overlay);
        covered.append(frame.screenName);
    }

    for (QScreen *s : screens) {
        if (!covered.contains(s->name()))
            m_notes.append(i18n("There is no picture of screen %1; nothing can be selected there").arg(s->name()));
    }

    // Unplugging a screen in the middle of a selection ends the round without a pin.
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *gone) {
        for (const auto &o : std::as_const(m_overlays)) {
            if (o && o->overlayScreen() == gone && !m_done) {
                m_done = true;
                emit cancelled();
                return;
            }
        }
    });

    for (const auto &o : std::as_const(m_overlays))
        o->open();
    if (!m_overlays.isEmpty()) {
        // One overlay needs keyboard focus for Esc; prefer the primary screen.
        SelectionOverlay *focus = m_overlays.first();
        for (const auto &o : std::as_const(m_overlays)) {
            if (o->overlayScreen() == QGuiApplication::primaryScreen())
                focus = o;
        }
        focus->activateWindow();
        focus->setFocus();
    }
    return m_overlays.size();
}

void SelectionSession::close()
{
    for (const auto &o : std::as_const(m_overlays)) {
        if (o) {
            o->hide();
            o->deleteLater();
        }
    }
    m_overlays.clear();
    m_active = nullptr;
    m_frames.clear();  // release the full-screen frames
}

}  // namespace pd
