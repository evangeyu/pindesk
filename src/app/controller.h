// SPDX-FileCopyrightText: 2026 EvangeYu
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

class QAction;
class QMenu;
class QScreen;
class QSystemTrayIcon;

namespace pd {

class ManagePanel;
class PinWindow;
class PortalShortcuts;
class SelectionSession;
#ifdef Q_OS_MACOS
class MacHotkeys;
using OwnHotkeys = MacHotkeys;
#else
class WinHotkeys;
using OwnHotkeys = WinHotkeys;
#endif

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
    class PinsAside;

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
    void openView(const QUuid &id, QScreen *screen, bool flash);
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
    void onPinClosedByDesktop(const QUuid &id);

    // Screens coming, going and changing size.
    struct Place {
        QString screenName;
        QPoint pos;
        QSize screenSize;
        bool operator==(const Place &) const = default;
    };
    struct Displaced {
        Place own;  // where the user left the pin
        Place now;  // where it had to go because that screen is missing or smaller
    };
    static Place placeOf(const PinState &state) { return {state.screenName, state.pos, state.screenSize}; }
    Place ownPlace(const QUuid &id) const;
    QScreen *settle(const QUuid &id, const QScreen *gone = nullptr);
    void arrangePins(const QScreen *gone = nullptr);
    void watchScreen(QScreen *screen);
    void onLayoutChanged();

    bool pasteFromClipboard(QString *why);
    int pinFiles(const QStringList &files, const QString &workingDirectory, QStringList *errors);

    bool restoreEnabled() const;
    void scheduleSave();
    void saveNow();
    void restoreSession();
    bool clearSession(QString *message);
    QStringList sessionProblems() const;  // for the user: what is wrong now, and what was at the start
    void clearSessionInteractive();
    QString saveBeforeQuit();

    void buildTray();
    void createTrayIcon(int attempt);
    void updateTrayMenu();
    void createPanel(QScreen *screen, const QSize &size);
    ManagePanel *showPanel();  // never null, but perhaps not visible yet
    void setPanelAside(bool aside);
    bool panelStaysForDialogs() const;
    QWidget *dialogParent() const;
    void keepInSight(const QUuid &id);
    void leaveScreen(const QScreen *gone);
    void reportWindowProblem();
    void refreshPanelStatus();
    void notify(const QString &text, bool warning = false);
    void setupHotkeys();
    void configureHotkeysInteractive();
    QString hotkeySetting(const ShortcutAction &action) const;
    void explainScreenPermission();
    QList<ShortcutAction> shortcutActions() const;
    void onShortcut(const QString &id);
    QString shortcutStatusText() const;
    QString shortcutState() const;
    void reloadIntegration();
    void quitInteractive();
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
    QAction *m_skipAction = nullptr;
    bool m_trayPending = true;    // the tray may appear only some time after login
    QStringList m_earlyMessages;  // what there was to say before that
    OwnHotkeys *m_hotkeys = nullptr;  // Windows and macOS
    PortalShortcuts *m_portalShortcuts = nullptr;

    Stage m_stage = Stage::Idle;
    Mode m_mode;
    quint64 m_requestId = 0;  // 0 while idle; callbacks carrying another id are ignored
    quint64 m_counter = 0;
    int m_backendIndex = 0;
    bool m_concealed = false;
    bool m_panelAfterwards = false;  // the manage window opens once the capture or the dialog is over
    bool m_skipSaveThisRun = false;
    bool m_quitting = false;
    bool m_toldAboutAuthorization = false;
    int m_kwinAuthorized = -1;  // -1 unknown, 0 refused, 1 granted
    QString m_lastBackend;
    struct MeasuredScale {
        double scale = 1.0;
        QSize screenSize;       // it holds only as long as the screen still looks like this
        double reported = 1.0;  // what Qt said at that time
    };
    QHash<QString, MeasuredScale> m_screenScale;  // learned from exact frames; Qt rounds fractional scales up
    QHash<QUuid, Displaced> m_displaced;
    int m_dialogs = 0;  // modal dialogs that are open; pins step aside meanwhile
    QStringList m_restoreWarnings;
    QString m_windowProblem;
    QString m_leftBehind;  // the latest picture file of the system that was not removed
    bool m_toldAboutLeftBehind = false;
    QString m_lastScreenName;
    QStringList m_startupNotes;
    QStringList m_captureNotes;
    QList<HotkeyResult> m_hotkeyResults;  // Windows and macOS
    QTimer m_saveTimer;
    QTimer m_guard;
    QTimer m_layoutTimer;
};

}  // namespace pd
