// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// The single main-process object: routes commands from the command line, the tray and
// the management window, runs one capture round at a time, and owns the pin windows.
#pragma once

#include "app/cli.h"
#include "app/ipc.h"
#include "core/capture_types.h"
#include "core/pin_manager.h"
#include "core/shortcut_spec.h"
#include "platform/capture_backend.h"
#include "platform/window_backend.h"
#include "storage/session_store.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QTimer>

#include <memory>

class QMenu;
class QScreen;
class QSystemTrayIcon;

namespace pd {

class ManagePanel;
class PinWindow;
class PortalShortcuts;
class SelectionSession;
class WinHotkeys;

class Controller : public QObject
{
    Q_OBJECT
public:
    explicit Controller(QObject *parent = nullptr);
    ~Controller() override;

    void start();  // tray, restored pins
    ipc::Reply execute(const Command &command, const QString &workingDirectory);
    QString doctorText() const;
    QJsonObject doctorJson() const;
    QJsonObject stateJson() const;

private:
    // idle -> preparing -> grabbing -> selecting -> (commit) -> clean-up -> idle
    enum class Stage { Idle, Preparing, Grabbing, Selecting };
    struct Mode {
        bool pin = true;
        bool copy = false;
        bool includePins = false;
    };

    bool beginCapture(const Mode &mode, int settleMs, QString *why);
    void grabWith(int index);
    void onCaptureFinished(quint64 requestId, const pd::CaptureResult &result);
    void beginSelection(const CaptureResult &result);
    void onPicked(const ScreenFrame &frame, const QRect &px, bool copyOnly);
    void endCapture(const QString &message = QString(), bool warning = false);
    void setPinsConcealed(bool on);
    Mode defaultMode() const;

    QUuid addPinFromImage(const QImage &image, QScreen *screen);
    void createWindow(const QUuid &id, bool flash);
    void destroyWindow(const QUuid &id);
    void applyVisibility();
    void copyPin(const QUuid &id, bool closeAfter);
    void savePinInteractive(const QUuid &id);
    bool savePinTo(const QUuid &id, const QString &path, QString *error);
    void movePinToScreen(const QUuid &id, const QString &screenName, const QPoint &pos, bool dropped);
    void movePinBeside(const QUuid &id);
    QUuid resolveTarget(const QString &target) const;
    QList<QRect> pinRectsOn(const QString &screenName, const QUuid &except) const;
    QSize pinWindowSize(const PinState &state) const;
    QScreen *screenByName(const QString &name) const;
    QScreen *preferredScreen() const;
    double screenScale(QScreen *screen, bool *measured = nullptr) const;
    void onScreenRemoved(QScreen *screen);

    bool pasteFromClipboard(QString *why);
    int pinFiles(const QStringList &files, const QString &workingDirectory, QStringList *errors);

    bool restoreEnabled() const;
    void scheduleSave();
    void saveNow();
    void restoreSession();
    void clearSession();

    void buildTray();
    void createTrayIcon(int attempt);
    void updateTrayMenu();
    void showPanel();
    void refreshPanelStatus();
    void notify(const QString &text, bool warning = false);
    void setupHotkeys();
    QList<ShortcutAction> shortcutActions() const;
    void onShortcut(const QString &id);
    QString shortcutStatusText() const;
    QString shortcutState() const;
    void reloadIntegration();
    void quit();

    QSettings m_settings;
    PinManager *m_pins;
    std::unique_ptr<WindowBackend> m_windowBackend;
    QList<CaptureBackend *> m_captureBackends;
    std::unique_ptr<SessionStore> m_store;
    QHash<QUuid, PinWindow *> m_windows;
    QPointer<ManagePanel> m_panel;
    QPointer<SelectionSession> m_session;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    WinHotkeys *m_hotkeys = nullptr;
    PortalShortcuts *m_portalShortcuts = nullptr;

    Stage m_stage = Stage::Idle;
    Mode m_mode;
    quint64 m_requestId = 0;  // 0 while idle; callbacks carrying another id are ignored
    quint64 m_counter = 0;
    int m_backendIndex = 0;
    bool m_concealed = false;
    bool m_panelWasVisible = false;
    bool m_skipSaveThisRun = false;
    bool m_quitting = false;
    bool m_toldAboutAuthorization = false;
    int m_kwinAuthorized = -1;  // -1 unknown, 0 refused, 1 granted
    QString m_lastBackend;
    QHash<QString, double> m_screenScale;  // learned from exact frames; Qt rounds fractional scales up
    QString m_lastScreenName;
    QStringList m_startupNotes;
    QStringList m_captureNotes;
    QStringList m_hotkeyNotes;
    QTimer m_saveTimer;
    QTimer m_guard;
};

}  // namespace pd
