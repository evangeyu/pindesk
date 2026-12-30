// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "app/controller.h"

#include "core/geometry.h"
#include "core/i18n.h"
#include "core/placement.h"
#include "platform/platform.h"
#include "storage/image_files.h"
#include "ui/manage_panel.h"
#include "ui/pin_window.h"
#include "ui/selection_overlay.h"
#include "ui/selection_session.h"

#include "platform/own_hotkeys.h"
#ifdef Q_OS_LINUX
#include "platform/linux/portal_bus.h"
#include "platform/linux/portal_shortcuts.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#endif

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QUrl>

#include <utility>

namespace pd {

namespace {

constexpr int kCaptureTimeoutMs = 6 * 60 * 1000;
constexpr int kSaveDelayMs = 500;            // merges a burst of moves and zooms into one write
constexpr int kDesktopCloseSaveMs = 20000;   // see onPinClosedByDesktop()
constexpr int kMenuSettleMs = 250;  // a closing menu or panel may still be fading out

QIcon makeIcon()
{
    // Drawn in code so that the tray icon does not depend on the SVG image plugin.
    QIcon icon;
    for (int size : {16, 22, 32, 48, 64, 128}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const double s = size / 64.0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x39, 0x83, 0xff));
        p.drawRoundedRect(QRectF(4 * s, 4 * s, 56 * s, 56 * s), 12 * s, 12 * s);
        p.setBrush(Qt::white);
        p.drawRoundedRect(QRectF(15 * s, 18 * s, 34 * s, 24 * s), 3 * s, 3 * s);
        p.setBrush(QColor(0x15, 0x24, 0x41));
        p.drawEllipse(QPointF(32 * s, 48 * s), 4.5 * s, 4.5 * s);
        icon.addPixmap(pm);
    }
    return icon;
}

QRect workAreaInScreen(QScreen *screen)
{
    if (!screen)
        return {};
    return screen->availableGeometry().translated(-screen->geometry().topLeft());
}

QString stageName(int stage)
{
    static const char *names[] = {"idle", "preparing", "grabbing", "selecting"};
    return QLatin1String(names[stage]);
}

}  // namespace

// For places with little room; `pindesk doctor` has all of it.
static QString brief(const QStringList &problems)
{
    constexpr int kShown = 3;
    QString text = problems.mid(0, kShown).join(QLatin1Char('\n'));
    if (problems.size() > kShown)
        text += i18n("\n… and %1 more, see pindesk doctor").arg(problems.size() - kShown);
    return text;
}

// Dialogs are ordinary windows, and pins stay above those: while one is open the pins and the
// manage window step aside, the way they do for a capture.
class Controller::PinsAside
{
public:
    explicit PinsAside(Controller *controller) : m_controller(controller)
    {
        platform::activateProgram();
        ++m_controller->m_dialogs;
        update();
    }
    ~PinsAside()
    {
        --m_controller->m_dialogs;
        update();
    }
    Q_DISABLE_COPY_MOVE(PinsAside)

private:
    void update()
    {
        if (m_controller->m_stage != Stage::Idle)
            return;
        m_controller->setPinsConcealed(m_controller->m_dialogs > 0);
        if (!m_controller->panelStaysForDialogs())
            m_controller->setPanelAside(m_controller->m_dialogs > 0);
    }
    Controller *m_controller;
};

Controller::Controller(QObject *parent) : QObject(parent), m_pins(new PinManager(this))
{
    qRegisterMetaType<pd::CaptureResult>();
    platform::installDisplaySync();

    m_windowBackend = platform::createWindowBackend(&m_startupNotes);
    m_captureBackends = platform::createCaptureBackends(
        this, m_settings.value(QStringLiteral("capture/removePortalFile"), true).toBool(), &m_startupNotes);
    for (CaptureBackend *backend : std::as_const(m_captureBackends))
        connect(backend, &CaptureBackend::finished, this, &Controller::onCaptureFinished);

    m_store = std::make_unique<SessionStore>(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    connect(m_store.get(), &SessionStore::problemChanged, this, [this](const QString &problem) {
        if (!problem.isEmpty())
            notify(problem, true);
        refreshPanelStatus();
    });

    connect(m_pins, &PinManager::added, this, [this](const QUuid &id) {
        createWindow(id, true);
        keepInSight(id);
        scheduleSave();
        updateTrayMenu();
    });
    connect(m_pins, &PinManager::removed, this, [this](const QUuid &id) {
        destroyWindow(id);
        scheduleSave();
        updateTrayMenu();
    });
    connect(m_pins, &PinManager::changed, this, [this](const QUuid &) { scheduleSave(); });
    connect(m_pins, &PinManager::visibilityChanged, this, [this] {
        applyVisibility();
        scheduleSave();
        updateTrayMenu();
    });

    m_saveTimer.setSingleShot(true);
    connect(&m_saveTimer, &QTimer::timeout, this, &Controller::saveNow);

    m_guard.setSingleShot(true);
    connect(&m_guard, &QTimer::timeout, this, [this] {
        if (m_stage != Stage::Idle)
            endCapture(i18n("The capture took too long and was cancelled"), true);
    });

    // A change of the layout arrives as a burst of signals.
    m_layoutTimer.setSingleShot(true);
    m_layoutTimer.setInterval(300);
    connect(&m_layoutTimer, &QTimer::timeout, this, [this] { arrangePins(); });
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens)
        watchScreen(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        watchScreen(screen);
        onLayoutChanged();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        arrangePins(screen);  // at once: the views on it cannot outlive it
        leaveScreen(screen);
        onLayoutChanged();
    });
}

Controller::~Controller()
{
    delete m_panel;
    qDeleteAll(m_windows);
    m_windows.clear();
    delete m_trayMenu;
}

void Controller::start()
{
    QApplication::setWindowIcon(makeIcon());
    buildTray();
    setupHotkeys();
    restoreSession();
    for (const QString &note : std::as_const(m_startupNotes))
        qInfo().noquote() << "pindesk:" << note;
}

// ---------------------------------------------------------------------------------------
// Capture round

Controller::Mode Controller::defaultMode() const
{
    Mode mode;
    mode.includePins = m_settings.value(QStringLiteral("capture/includePins"), false).toBool();
    return mode;
}

bool Controller::beginCapture(const Mode &mode, int settleMs, QString *why)
{
    if (m_stage != Stage::Idle) {
        // A second trigger does not queue up behind the first.
        if (why)
            *why = i18n("A capture is in progress; finish or cancel it first");
        return false;
    }
    if (m_dialogs > 0) {
        // A modal dialog would keep every click and key from the selection windows.
        if (why)
            *why = i18n("Close PinDesk's open dialog first");
        return false;
    }
    m_mode = mode;
    m_requestId = ++m_counter;
    m_stage = Stage::Preparing;
    m_captureNotes.clear();

    if (m_panel && m_panel->isVisible())
        settleMs = qMax(settleMs, kMenuSettleMs);
    setPanelAside(true);
    if (!mode.includePins) {
        // Old pins step aside so that pin A is not captured again inside pin B.
        bool anyUnmapped = false;
        for (PinWindow *window : std::as_const(m_windows))
            anyUnmapped = anyUnmapped || (window->isVisible() && !m_windowBackend->concealByTransparency());
        setPinsConcealed(true);
        if (anyUnmapped)
            settleMs = qMax(settleMs, 150);  // unmapped windows may still be fading; this cannot be observed
    }
    // From here on the window system has processed what was just sent (transparent pins included).
    m_windowBackend->sync();

    const quint64 id = m_requestId;
    QTimer::singleShot(settleMs, this, [this, id] {
        if (id != m_requestId || m_stage != Stage::Preparing)
            return;
        m_stage = Stage::Grabbing;
        m_guard.start(kCaptureTimeoutMs);
        grabWith(0);
    });
    return true;
}

void Controller::grabWith(int index)
{
    m_backendIndex = index;
    m_captureBackends.at(index)->begin(m_requestId);
}

void Controller::onCaptureFinished(quint64 requestId, const CaptureResult &result)
{
    // Late answers of an earlier round must not create pins, write files or touch the clipboard.
    if (requestId != m_requestId || m_stage != Stage::Grabbing || sender() != m_captureBackends.value(m_backendIndex))
        return;

    const bool isKwin = m_captureBackends.at(m_backendIndex)->id() == QLatin1String("kwin");
    if (isKwin)
        m_kwinAuthorized = result.notAuthorized ? 0 : (result.status == CaptureResult::Status::Ok ? 1 : m_kwinAuthorized);

    if (!result.leftBehind.isEmpty()) {
        m_captureNotes.append(result.leftBehind);
        m_leftBehind = result.leftBehind;  // told when the capture is over
    }
    if (result.status == CaptureResult::Status::Cancelled) {
        endCapture(result.error);
        return;
    }
    if (result.status == CaptureResult::Status::Failed) {
        m_captureNotes.append(i18n("%1: %2").arg(result.backend, result.error));
        m_captureNotes.append(result.notes);
        if (m_backendIndex + 1 < m_captureBackends.size()) {
            grabWith(m_backendIndex + 1);
            return;
        }
        endCapture(i18n("The screen could not be captured. %1").arg(m_captureNotes.join(i18n("; "))), true);
#ifdef Q_OS_MACOS
        if (result.notAuthorized)
            QTimer::singleShot(0, this, &Controller::explainScreenPermission);
#endif
        return;
    }

    m_lastBackend = result.backend;
    m_captureNotes.append(result.notes);
    for (const ScreenFrame &frame : result.frames) {
        const QScreen *screen = screenByName(frame.screenName);
        if (screen && frame.exact && frame.logicalSize.width() > 0)
            m_screenScale.insert(frame.screenName, {frame.image.width() / frame.logicalSize.width(), screen->geometry().size(),
                                                    screen->devicePixelRatio()});
    }

    if (!result.preselected.isNull()) {
        // The system already returned a region: no selection step, default placement.
        const QImage image = result.preselected;
        const Mode mode = m_mode;
        endCapture();
        if (mode.copy)
            QGuiApplication::clipboard()->setImage(image);
        if (mode.pin)
            addPinFromImage(image, preferredScreen());
        return;
    }
    beginSelection(result);
}

void Controller::beginSelection(const CaptureResult &result)
{
    // With "include existing pins" the frame was frozen first and the pins leave now:
    // they are already part of the frozen picture and must not sit on top of it.
    setPinsConcealed(true);
    m_windowBackend->sync();

    m_session = new SelectionSession(result.frames, m_windowBackend.get(), this);
    connect(m_session, &SelectionSession::picked, this, &Controller::onPicked);
    connect(m_session, &SelectionSession::cancelled, this, [this] { endCapture(); });
    const int shown = m_session->start();
    reportWindowProblem();
    m_captureNotes.append(m_session->notes());
    if (shown == 0) {
        endCapture(i18n("There is no screen to select on. %1").arg(m_captureNotes.join(i18n("; "))), true);
        return;
    }
    m_stage = Stage::Selecting;
    for (const QString &note : std::as_const(m_captureNotes))
        qInfo().noquote() << "pindesk:" << note;
}

void Controller::onPicked(const ScreenFrame &frame, const QRect &px, bool copyOnly)
{
    if (m_stage != Stage::Selecting)
        return;
    const QRect bounded = px.intersected(frame.image.rect());
    if (bounded.isEmpty()) {
        endCapture();
        return;
    }
    // Only the crop survives; the full-screen frames are released with the session.
    const QImage crop = frame.image.copy(bounded);
    const bool doCopy = copyOnly || m_mode.copy;
    const bool doPin = !copyOnly && m_mode.pin;

    // The clipboard is set while the overlay still has keyboard focus (Wayland requires that).
    // A failure here must not cost the pin.
    if (doCopy)
        QGuiApplication::clipboard()->setImage(crop);

    PinState state;
    if (doPin) {
        const double lx = frame.logicalPerPixelX();
        const double ly = frame.logicalPerPixelY();
        state.image = crop;
        state.baseSize = QSizeF(bounded.width() * lx, bounded.height() * ly);
        state.screenName = frame.screenName;
        QScreen *screen = screenByName(frame.screenName);
        const QSize screenSize = screen ? screen->geometry().size() : frame.screenGeometry.size();
        const QRect area = screen ? workAreaInScreen(screen) : QRect(QPoint(0, 0), screenSize);
        // Same place as the selection, on the same screen.
        const QRect desired(QPoint(qRound(bounded.x() * lx), qRound(bounded.y() * ly)), pinWindowSize(state));
        state.pos = choosePlacement(desired, area, pinRectsOn(frame.screenName, QUuid()),
                                    m_settings.value(QStringLiteral("placement/alwaysInPlace"), false).toBool());
        state.hasPos = true;
        state.screenSize = screenSize;
        m_lastScreenName = frame.screenName;
    }

    endCapture();
    if (doPin)
        m_pins->add(state);
}

void Controller::endCapture(const QString &message, bool warning)
{
    m_guard.stop();
    if (m_stage == Stage::Grabbing && m_backendIndex < m_captureBackends.size())
        m_captureBackends.at(m_backendIndex)->cancel();
    if (m_session) {
        m_session->close();
        m_session->deleteLater();
        m_session = nullptr;
    }
    m_requestId = 0;
    m_stage = Stage::Idle;
    // Every way out of a round, success or not, restores the pins.
    setPinsConcealed(m_dialogs > 0);
    setPanelAside(false);
    if (!message.isEmpty())
        notify(message, warning);
    if (!m_leftBehind.isEmpty() && !m_toldAboutLeftBehind) {
        m_toldAboutLeftBehind = true;  // after that only in the report of `pindesk doctor`
        notify(m_leftBehind, true);
    }
    if (m_kwinAuthorized == 0 && !m_toldAboutAuthorization && !platform::desktopEntryPath().isEmpty()) {
        m_toldAboutAuthorization = true;
        notify(i18n("This time the picture was cut per monitor from the system's picture of the whole desktop. Run pindesk install once, "
                    "and KDE allows capturing screen by screen in the original resolution."));
    }
    refreshPanelStatus();
}

void Controller::setPinsConcealed(bool on)
{
    m_concealed = on;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it)
        it.value()->setConcealed(on);
}

// ---------------------------------------------------------------------------------------
// Pins

QSize Controller::pinWindowSize(const PinState &state) const
{
    return PinWindow::viewOf(state).window();
}

QList<QRect> Controller::pinRectsOn(const QString &screenName, const QUuid &except) const
{
    QList<QRect> rects;
    for (const QUuid &id : m_pins->ids()) {
        const PinState *s = m_pins->find(id);
        if (!s || id == except || !s->hasPos || s->screenName != screenName || m_pins->isUserHidden(id))
            continue;
        rects.append(QRect(s->pos, pinWindowSize(*s)));
    }
    return rects;
}

QScreen *Controller::screenByName(const QString &name) const
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (screen->name() == name)
            return screen;
    }
    return nullptr;
}

QScreen *Controller::preferredScreen() const
{
    // Where the pointer is, when the desktop tells us; otherwise the screen used last.
    if (!platform::sessionInfo().wayland) {
        if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
            return screen;
    }
    if (QScreen *screen = screenByName(m_lastScreenName))
        return screen;
    return QGuiApplication::primaryScreen();
}

double Controller::screenScale(QScreen *screen, bool *measured) const
{
    if (measured)
        *measured = false;
    if (!screen)
        return 1.0;
    const auto known = m_screenScale.constFind(screen->name());
    if (known != m_screenScale.constEnd() && known->screenSize == screen->geometry().size()
        && known->reported == screen->devicePixelRatio()) {
        if (measured)
            *measured = true;
        return known->scale;
    }
    return screen->devicePixelRatio();
}

QUuid Controller::addPinFromImage(const QImage &image, QScreen *screen)
{
    if (image.isNull())
        return {};
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    PinState state;
    state.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    state.image.setDevicePixelRatio(1.0);
    // Unknown origin: show at the screen's native pixels, fitted to the work area.
    const double dpr = screenScale(screen);
    QSizeF base(image.width() / dpr, image.height() / dpr);
    const QRect area = screen ? workAreaInScreen(screen) : QRect(0, 0, 1280, 720);
    const double fit = qMin(1.0, qMin(area.width() * 0.8 / base.width(), area.height() * 0.8 / base.height()));
    state.baseSize = base * fit;
    state.screenName = screen ? screen->name() : QString();
    state.screenSize = screen ? screen->geometry().size() : QSize();
    const QSize size = pinWindowSize(state);
    const QPoint centred = area.center() - QPoint(size.width() / 2, size.height() / 2);
    state.pos = choosePlacement(QRect(centred, size), area, pinRectsOn(state.screenName, QUuid()), false);
    state.hasPos = true;
    return m_pins->add(state);
}

void Controller::createWindow(const QUuid &id, bool flash)
{
    const PinState *s = m_pins->find(id);
    if (!s || m_windows.contains(id))
        return;
    if (QScreen *screen = settle(id))
        openView(id, screen, flash);
    // Without any screen the pin stays in the model until one appears.
}

void Controller::openView(const QUuid &id, QScreen *screen, bool flash)
{
    auto *window = new PinWindow(m_pins, id, m_windowBackend.get(), screen);
    connect(window, &PinWindow::closeRequested, this, [this](const QUuid &pin) { m_pins->close(pin); });
    connect(window, &PinWindow::closedByDesktop, this, &Controller::onPinClosedByDesktop);
    connect(window, &PinWindow::copyRequested, this, &Controller::copyPin);
    connect(window, &PinWindow::saveRequested, this, &Controller::savePinInteractive);
    connect(window, &PinWindow::moveToScreenRequested, this, &Controller::movePinToScreen, Qt::QueuedConnection);
    connect(window, &PinWindow::moveBesideRequested, this, &Controller::movePinBeside);
    connect(window, &PinWindow::hideAllRequested, this, [this] {
        if (!m_pins->anyUserHidden())
            m_pins->toggleAllHidden();
    });
    m_windows.insert(id, window);
    window->setConcealed(m_concealed);
    window->setWanted(!m_pins->isUserHidden(id));
    if (flash)
        window->flash();
    reportWindowProblem();
}

void Controller::destroyWindow(const QUuid &id)
{
    if (PinWindow *window = m_windows.take(id)) {
        window->closeMenu();
        window->hide();
        window->deleteLater();
    }
}

void Controller::applyVisibility()
{
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it)
        it.value()->setWanted(!m_pins->isUserHidden(it.key()));
}

// Something of the window system did not work as expected. Said once, and in the doctor report.
void Controller::reportWindowProblem()
{
    if (const QString problem = m_windowBackend->problem(); problem != m_windowProblem) {
        m_windowProblem = problem;
        notify(problem, true);
    }
}

void Controller::copyPin(const QUuid &id, bool closeAfter)
{
    const PinState *s = m_pins->find(id);
    if (!s)
        return;
    // Always the whole picture in its original pixels, also for a collapsed or translucent pin.
    QGuiApplication::clipboard()->setImage(s->picture());
    if (closeAfter)
        m_pins->close(id);
}

bool Controller::savePinTo(const QUuid &id, const QString &path, QString *error)
{
    const PinState *s = m_pins->find(id);
    if (!s) {
        if (error)
            *error = i18n("There is no such pin");
        return false;
    }
    return exportImage(s->picture(), path, error);
}

void Controller::savePinInteractive(const QUuid &id)
{
    if (!m_pins->find(id))
        return;
    QString dir = m_settings.value(QStringLiteral("export/lastDir")).toString();
    if (dir.isEmpty() || !QDir(dir).exists())
        dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString suggested = dir + QStringLiteral("/PinDesk-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))
        + QStringLiteral(".png");
    // The dialog adds the suffix itself, so it asks about the file that is really replaced.
    const QString png = i18n("PNG image (*.png)");
    const QString jpeg = i18n("JPEG image (*.jpg)");
    const PinsAside aside(this);  // first: a manage window that steps aside may be replaced meanwhile
    QFileDialog dialog(dialogParent(), i18n("Save as"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilters({png, jpeg, i18n("All files (*)")});
    dialog.setDefaultSuffix(QStringLiteral("png"));
    connect(&dialog, &QFileDialog::filterSelected, &dialog, [&dialog, jpeg](const QString &filter) {
        dialog.setDefaultSuffix(filter == jpeg ? QStringLiteral("jpg") : QStringLiteral("png"));
    });
    dialog.selectFile(suggested);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return;
    const QString path = dialog.selectedFiles().constFirst();
    QString error;
    if (savePinTo(id, path, &error))
        m_settings.setValue(QStringLiteral("export/lastDir"), QFileInfo(path).absolutePath());
    else
        QMessageBox::warning(dialogParent(), QStringLiteral("PinDesk"), error + i18n("\n"
                                                                                     "The pin is still there; you can save it somewhere "
                                                                                     "else."));
}

void Controller::movePinToScreen(const QUuid &id, const QString &screenName, const QPoint &pos, bool dropped)
{
    const PinState *s = m_pins->find(id);
    QScreen *screen = screenByName(screenName);
    PinWindow *old = m_windows.value(id);
    const GhostList ghosts = old ? old->takeGhosts() : GhostList();
    if (!s || !screen) {
        removeGhosts(ghosts);
        return;
    }
    const QSize target = screen->geometry().size();
    const QPoint clamped = clampTopLeft(pos, pinWindowSize(*s), QRect(QPoint(0, 0), target), PinWindow::kMinVisible);
    m_pins->modify(id, [&](PinState &st) {
        st.screenName = screenName;
        st.pos = clamped;
        st.hasPos = true;
        st.screenSize = target;
    });
    // A layer surface cannot change outputs: same pin, new view on the other screen.
    destroyWindow(id);
    createWindow(id, !dropped);
    if (PinWindow *window = m_windows.value(id))
        window->takeOverFrom(ghosts);
    else
        removeGhosts(ghosts);
    if (!dropped)
        keepInSight(id);
    m_lastScreenName = screenName;
}

void Controller::movePinBeside(const QUuid &id)
{
    const PinState *s = m_pins->find(id);
    QScreen *screen = s ? screenByName(s->screenName) : nullptr;
    if (!s || !screen)
        return;
    const QRect own(s->pos, pinWindowSize(*s));
    QList<QRect> occupied = pinRectsOn(s->screenName, id);
    occupied.append(own);  // its own place counts as taken, so a side position is chosen
    const QPoint pos = choosePlacement(own, workAreaInScreen(screen), occupied, false);
    m_pins->modify(id, [&](PinState &st) { st.pos = pos; });
    if (PinWindow *window = m_windows.value(id))
        window->applyGeometry();
}

// The window of a pin was closed from outside: Alt+F4, a task bar, a window list.
void Controller::onPinClosedByDesktop(const QUuid &id)
{
    if (m_quitting)
        return;  // the whole program is ending; its pins were saved already
    // A screen that goes away closes its layer surfaces too, and that may be heard of before
    // Qt says that the screen is gone. Then the pin moves to another screen instead.
    const QPointer<PinWindow> window(m_windows.value(id));
    QTimer::singleShot(m_windowBackend->layerShell() ? 400 : 0, this, [this, id, window] {
        if (m_quitting || !window || m_windows.value(id) != window)
            return;
        // Some desktops also close every window at the end of a session. That must not empty the
        // saved session: what changed before is written now, the closing itself only when the
        // program is still there a while later (or saves for another reason).
        if (m_saveTimer.isActive() && m_saveTimer.interval() == kSaveDelayMs)
            saveNow();
        m_saveTimer.stop();
        m_pins->close(id);
        if (m_saveTimer.isActive())
            m_saveTimer.start(kDesktopCloseSaveMs);
    });
}

// ---------------------------------------------------------------------------------------
// Screens
//
// A pin belongs to the place where the user left it. When that screen is missing or has become
// smaller, the pin gets a substitute place and goes back as soon as its own one is available
// again (a monitor that was switched off, a game that changed the resolution). Moving it by
// hand in the meantime makes the new place its own.

Controller::Place Controller::ownPlace(const QUuid &id) const
{
    const PinState *s = m_pins->find(id);
    if (!s)
        return {};
    const auto displaced = m_displaced.constFind(id);
    return displaced != m_displaced.constEnd() && displaced->now == placeOf(*s) ? displaced->own : placeOf(*s);
}

// Gives the pin a place that exists right now and returns its screen; null when there is none.
QScreen *Controller::settle(const QUuid &id, const QScreen *gone)
{
    const PinState *s = m_pins->find(id);
    if (!s)
        return nullptr;
    const Place own = ownPlace(id);
    QScreen *screen = nullptr;
    QScreen *substitute = nullptr;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *candidate : screens) {
        // Without any monitor Qt offers a nameless stand-in of no size.
        if (candidate == gone || candidate->name().isEmpty() || candidate->geometry().isEmpty())
            continue;
        if (candidate->name() == own.screenName)
            screen = candidate;
        if (!substitute || candidate == QGuiApplication::primaryScreen())
            substitute = candidate;
    }
    if (!screen)
        screen = substitute;
    if (!screen)
        return nullptr;

    const QSize size = screen->geometry().size();
    const Place next{screen->name(), carryOver(own.pos, pinWindowSize(*s), own.screenSize, size, PinWindow::kMinVisible), size};
    if (next == own)
        m_displaced.remove(id);
    else
        m_displaced.insert(id, {own, next});
    if (!(next == placeOf(*s))) {
        m_pins->modify(id, [&](PinState &st) {
            st.screenName = next.screenName;
            st.pos = next.pos;
            st.screenSize = next.screenSize;
        });
    }
    return screen;
}

void Controller::arrangePins(const QScreen *gone)
{
    for (const QUuid &id : m_pins->ids()) {
        PinWindow *window = m_windows.value(id);
        if (!m_windowBackend->canPosition()) {
            // The desktop places these windows, also when a screen comes or goes.
            if (!window)
                createWindow(id, false);
            continue;
        }
        QScreen *screen = settle(id, gone);
        if (window && (!screen || window->pinScreen() != screen)) {
            destroyWindow(id);  // a layer surface cannot change outputs
            window = nullptr;
        }
        if (window)
            window->applyGeometry();
        else if (screen)
            openView(id, screen, false);
    }
}

void Controller::watchScreen(QScreen *screen)
{
    connect(screen, &QScreen::geometryChanged, this, &Controller::onLayoutChanged);
}

void Controller::onLayoutChanged()
{
    // The frozen frames no longer match what is on the screens.
    if (m_stage != Stage::Idle)
        endCapture(i18n("The monitor layout changed; this capture was cancelled"), true);
    m_layoutTimer.start();
}

QUuid Controller::resolveTarget(const QString &target) const
{
    bool isNumber = false;
    const int index = target.toInt(&isNumber);
    const QList<QUuid> ids = m_pins->ids();
    if (isNumber)
        return index >= 1 && index <= ids.size() ? ids.at(index - 1) : QUuid();
    const QUuid id = QUuid::fromString(target);
    return m_pins->find(id) ? id : QUuid();
}

bool Controller::pasteFromClipboard(QString *why)
{
    const QClipboard *clipboard = QGuiApplication::clipboard();
    QImage image = clipboard->image();
    QString error = i18n("There is no image on the clipboard");
    if (image.isNull()) {
        // A copied image file.
        if (const QMimeData *mime = clipboard->mimeData()) {
            const QList<QUrl> urls = mime->urls();
            for (const QUrl &url : urls) {
                if (url.isLocalFile()) {
                    QString reason;
                    image = readImage(url.toLocalFile(), &reason);
                    error = i18n("Cannot read %1: %2").arg(url.fileName(), reason);
                    if (!image.isNull())
                        break;
                }
            }
        }
    }
    if (image.isNull()) {
        if (why)
            *why = error;
        return false;
    }
    addPinFromImage(image, preferredScreen());
    return true;
}

int Controller::pinFiles(const QStringList &files, const QString &workingDirectory, QStringList *errors)
{
    int count = 0;
    for (const QString &file : files) {
        const QString path = QDir(workingDirectory).absoluteFilePath(file);
        QString why;
        const QImage image = readImage(path, &why);
        if (image.isNull()) {
            if (errors)
                errors->append(i18n("%1: %2").arg(file, why));
            continue;
        }
        addPinFromImage(image, preferredScreen());
        ++count;
    }
    return count;
}

// ---------------------------------------------------------------------------------------
// Session

bool Controller::restoreEnabled() const
{
    return m_settings.value(QStringLiteral("session/restore"), false).toBool();
}

void Controller::scheduleSave()
{
    if (restoreEnabled() && !m_skipSaveThisRun && !m_quitting)
        m_saveTimer.start(kSaveDelayMs);
}

void Controller::saveNow()
{
    if (!restoreEnabled() || m_skipSaveThisRun)
        return;
    SessionStore::Snapshot snapshot;
    for (const QUuid &id : m_pins->ids()) {
        const PinState *s = m_pins->find(id);
        if (!s)
            continue;
        PinState saved = *s;
        const Place own = ownPlace(id);
        saved.screenName = own.screenName;
        saved.pos = own.pos;
        saved.screenSize = own.screenSize;
        snapshot.pins.append(saved);
    }
    snapshot.hidden = m_pins->hiddenSet();
    m_store->save(snapshot);
}

void Controller::restoreSession()
{
    if (!restoreEnabled())
        return;
    const SessionStore::LoadResult loaded = m_store->load();
    m_restoreWarnings = loaded.warnings;
    if (!loaded.warnings.isEmpty())
        notify(brief(loaded.warnings), true);
    // Only images and their final view state come back; no command is replayed.
    for (PinState state : loaded.snapshot.pins) {
        // A place outside its screen, which this program does not save, would never be seen again.
        if (state.hasPos) {
            if (state.screenSize.isEmpty()) {
                const QScreen *screen = screenByName(state.screenName);
                state.screenSize = (screen ? screen : preferredScreen())->geometry().size();
            }
            state.pos = clampTopLeft(state.pos, pinWindowSize(state), QRect(QPoint(0, 0), state.screenSize), PinWindow::kMinVisible);
        }
        m_pins->add(state);
    }
    m_pins->setHiddenSet(loaded.snapshot.hidden);
}

bool Controller::clearSession(QString *message)
{
    m_saveTimer.stop();
    QString error;
    const SessionStore::Cleared cleared = m_store->clear(&error);
    if (cleared == SessionStore::Cleared::Nothing) {
        *message = error;
        scheduleSave();  // nothing was lost, so nothing changes either
        return false;
    }
    m_restoreWarnings.clear();
    const bool all = cleared == SessionStore::Cleared::All;
    *message = all ? i18n("The saved session has been cleared") : error;
    if (restoreEnabled()) {
        // Otherwise the next change, or quitting, would write the same pins back.
        m_skipSaveThisRun = true;
        if (m_skipAction)
            m_skipAction->setChecked(true);
        *message += all ? i18n(". ") : QStringLiteral("\n");
        *message += i18n("The session is not saved any more during this run; saving resumes at the next start");
    }
    refreshPanelStatus();
    return all;
}

QStringList Controller::sessionProblems() const
{
    QStringList problems = m_restoreWarnings;
    if (const QString problem = m_store->lastError(); !problem.isEmpty())
        problems.prepend(problem);
    return problems;
}

void Controller::clearSessionInteractive()
{
    QString text = i18n("Delete the session saved by this program?\n"
                        "The pins on the desktop and the files you have exported are not affected.");
    if (restoreEnabled())
        text += i18n("\n"
                     "The session is not saved any more during this run either: after quitting, the pins now on the desktop are not "
                     "restored. Saving resumes at the next start.");
    const PinsAside aside(this);
    if (QMessageBox::question(dialogParent(), QStringLiteral("PinDesk"), text) != QMessageBox::Yes)
        return;
    QString message;
    if (clearSession(&message))
        notify(message);
    else
        QMessageBox::warning(dialogParent(), QStringLiteral("PinDesk"), message);
}

// Writes what is still pending; the answer says what would be lost by quitting now, and why.
QString Controller::saveBeforeQuit()
{
    if (!restoreEnabled() || m_skipSaveThisRun)
        return {};
    m_saveTimer.stop();
    saveNow();
    m_store->flush();
    const QString problem = m_store->lastError();
    if (problem.isEmpty())
        return {};
    if (m_pins->count() > 0)
        return i18n("Some pins have not been saved and are lost after quitting:\n%1").arg(problem);
    if (m_store->savedPins() > 0)
        return i18n("A closed pin could not be removed from the saved session and may come back at the next start:\n%1").arg(problem);
    return {};
}

void Controller::quitInteractive()
{
    if (const QString problem = saveBeforeQuit(); !problem.isEmpty()) {
        const PinsAside aside(this);
        const auto answer = QMessageBox::question(dialogParent(), QStringLiteral("PinDesk"),
                                                  i18n("%1\n\nQuit anyway?").arg(problem),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    quit();
}

// ---------------------------------------------------------------------------------------
// Tray, panel, notifications

void Controller::notify(const QString &text, bool warning)
{
    qInfo().noquote() << "pindesk:" << text;
    if (m_trayPending)
        m_earlyMessages.append(text);  // shown as soon as there is a tray icon
    else if (m_tray && m_tray->isVisible())
        m_tray->showMessage(QStringLiteral("PinDesk"), text, warning ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, 6000);
}

void Controller::buildTray()
{
    m_trayMenu = new QMenu;
    auto capture = [this](bool copyOnly) {
        Mode mode = defaultMode();
        mode.pin = !copyOnly;
        mode.copy = copyOnly;
        QString why;
        if (!beginCapture(mode, kMenuSettleMs, &why))
            notify(why, true);
    };
    m_trayMenu->addAction(i18n("Capture and pin"), this, [capture] { capture(false); });
    m_trayMenu->addAction(i18n("Capture to clipboard"), this, [capture] { capture(true); });
    m_trayMenu->addAction(i18n("Pin the image on the clipboard"), this, [this] {
        QString why;
        if (!pasteFromClipboard(&why))
            notify(why, true);
    });
    m_trayMenu->addSeparator();
    QAction *toggle = m_trayMenu->addAction(i18n("Hide all pins"), this, [this] { m_pins->toggleAllHidden(); });
    toggle->setObjectName(QStringLiteral("toggle"));
    QAction *undo = m_trayMenu->addAction(i18n("Undo close"), this, [this] { m_pins->restoreLastClosed(); });
    undo->setObjectName(QStringLiteral("undo"));
    m_trayMenu->addAction(i18n("Manage pins…"), this, &Controller::showPanel);
    m_trayMenu->addSeparator();

    QMenu *options = m_trayMenu->addMenu(i18n("Options"));
    auto addOption = [this, options](const QString &text, const QString &key, bool fallback) {
        QAction *action = options->addAction(text);
        action->setCheckable(true);
        action->setChecked(m_settings.value(key, fallback).toBool());
        connect(action, &QAction::toggled, this, [this, key](bool on) {
            m_settings.setValue(key, on);
            if (key == QLatin1String("session/restore") && on)
                scheduleSave();
        });
    };
    addOption(i18n("Keep existing pins in the picture when capturing"), QStringLiteral("capture/includePins"), false);
    addOption(i18n("Always place new pins where they were captured"), QStringLiteral("placement/alwaysInPlace"), false);
    addOption(i18n("Restore unclosed pins at the next start"), QStringLiteral("session/restore"), false);
    if (!platform::autostartEntryPath().isEmpty()) {
        QAction *autostart = options->addAction(i18n("Start at login"));
        autostart->setCheckable(true);
        autostart->setChecked(platform::autostartEnabled());
        connect(options, &QMenu::aboutToShow, autostart, [autostart] { autostart->setChecked(platform::autostartEnabled()); });
        connect(autostart, &QAction::triggered, this, [this](bool on) {
            QString message;
            if (!platform::setAutostart(on, &message))
                notify(message, true);
        });
    }
    m_skipAction = options->addAction(i18n("Do not save the session during this run"));
    m_skipAction->setCheckable(true);
    connect(m_skipAction, &QAction::toggled, this, [this](bool on) {
        m_skipSaveThisRun = on;
        if (!on)
            scheduleSave();
    });
    options->addAction(i18n("Clear local session…"), this, &Controller::clearSessionInteractive);
#ifdef PINDESK_OWN_HOTKEYS
    options->addAction(i18n("Global hotkeys…"), this, &Controller::configureHotkeysInteractive);
#endif

    m_trayMenu->addAction(i18n("Quit"), this, &Controller::quitInteractive);

    createTrayIcon(0);
    updateTrayMenu();
}

void Controller::createTrayIcon(int attempt)
{
#ifdef Q_OS_LINUX
    // Started at login, this program can be up before the panel that hosts the tray. Qt asks
    // only once whether a host exists and keeps the answer for the life of the process, so
    // the question is held back until the host is on the bus (or clearly is not coming).
    if (platform::sessionInfo().waylandSession && attempt < 20) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        const bool host = bus.isConnected() && bus.interface()
            && bus.interface()->isServiceRegistered(QStringLiteral("org.kde.StatusNotifierWatcher"));
        if (!host) {
            QTimer::singleShot(1500, this, [this, attempt] { createTrayIcon(attempt + 1); });
            return;
        }
    }
#else
    Q_UNUSED(attempt);
#endif
    m_trayPending = false;
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(makeIcon(), this);
        m_tray->setToolTip(i18n("PinDesk · Screenshot pins"));
        m_tray->setContextMenu(m_trayMenu);
#ifndef Q_OS_MACOS  // there a click opens the menu, and is reported as well
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger)
                showPanel();
        });
#endif
        m_tray->show();
        if (!m_earlyMessages.isEmpty())
            m_tray->showMessage(QStringLiteral("PinDesk"), m_earlyMessages.join(QLatin1Char('\n')), QSystemTrayIcon::Warning, 6000);
    } else {
        // No tray here: the launcher and the management window remain the entry points.
        const QString note = i18n("This desktop has no tray; open the management window with pindesk manage");
        m_startupNotes.append(note);
        if (attempt > 0)
            qInfo().noquote() << "pindesk:" << note;
    }
    m_earlyMessages.clear();
}

void Controller::updateTrayMenu()
{
    if (!m_trayMenu)
        return;
    if (auto *toggle = m_trayMenu->findChild<QAction *>(QStringLiteral("toggle"))) {
        toggle->setText(m_pins->anyUserHidden() ? i18n("Show the pins that were just hidden") : i18n("Hide all pins"));
        toggle->setEnabled(m_pins->count() > 0);
    }
    if (auto *undo = m_trayMenu->findChild<QAction *>(QStringLiteral("undo")))
        undo->setEnabled(m_pins->closedCount() > 0);
    refreshPanelStatus();
}

void Controller::refreshPanelStatus()
{
    if (!m_panel)
        return;
    QString text = i18n("Capture: %1 · Pin windows: %2").arg(
        m_lastBackend.isEmpty() ? m_captureBackends.first()->name() + i18n(" (not used yet)") : m_lastBackend,
        m_windowBackend->name());
    text += i18n("\nShortcuts: %1").arg(shortcutStatusText());
    if (const QStringList problems = sessionProblems(); !problems.isEmpty())
        text += i18n("\nSession: %1").arg(brief(problems));
    m_panel->setStatusText(text);
    m_panel->refresh();
}

// ---------------------------------------------------------------------------------------
// The manage window
//
// It must never be behind the pins. Where pins are layer surfaces it is one as well, on the layer
// above theirs, and stays on one screen: on another one it takes a new window. Elsewhere it is an
// ordinary window that stays on top like the pins.

void Controller::createPanel(QScreen *screen, const QSize &size)
{
    if (m_panel) {
        m_panel->hide();
        m_panel->deleteLater();  // perhaps in the middle of one of its own events
    }
    m_panel = new ManagePanel(m_pins, m_windowBackend.get(), screen, size);
    m_panel->setWindowIcon(makeIcon());
    connect(m_panel, &ManagePanel::captureRequested, this, [this] {
        QString why;
        if (!beginCapture(defaultMode(), kMenuSettleMs, &why))
            notify(why, true);
    });
    connect(m_panel, &ManagePanel::pasteRequested, this, [this] {
        QString why;
        if (!pasteFromClipboard(&why))
            notify(why, true);
    });
    connect(m_panel, &ManagePanel::openFileRequested, this, [this] {
        QStringList files;
        {
            const PinsAside aside(this);
            files = QFileDialog::getOpenFileNames(
                dialogParent(), i18n("Choose images"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                i18n("Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;All files (*)"));
        }
        QStringList errors;
        pinFiles(files, QDir::currentPath(), &errors);
        if (!errors.isEmpty())
            notify(errors.join(QLatin1Char('\n')), true);
    });
    connect(m_panel, &ManagePanel::toggleAllRequested, this, [this] { m_pins->toggleAllHidden(); });
    connect(m_panel, &ManagePanel::undoCloseRequested, this, [this] { m_pins->restoreLastClosed(); });
    connect(m_panel, &ManagePanel::closePinRequested, this, [this](const QUuid &id) { m_pins->close(id); });
    connect(m_panel, &ManagePanel::copyPinRequested, this, [this](const QUuid &id) { copyPin(id, false); });
    connect(m_panel, &ManagePanel::savePinRequested, this, &Controller::savePinInteractive);
    connect(m_panel, &ManagePanel::revealPinRequested, this, [this](const QUuid &id) {
        m_pins->reveal(id);
        keepInSight(id);
        if (PinWindow *window = m_windows.value(id)) {
            window->raise();
            window->flash();
        }
    });
    connect(m_panel, &ManagePanel::clearSessionRequested, this, &Controller::clearSessionInteractive);
    connect(m_panel, &ManagePanel::droppedOnScreen, this,
            [this](QScreen *to, const QPoint &pos, const GhostList &ghosts) {
                createPanel(to, m_panel->size());
                m_panel->moveInScreen(pos);
                m_panel->show();
                // They show the same picture in the same place until the new window is painted.
                QTimer::singleShot(100, this, [ghosts] { removeGhosts(ghosts); });
            });
    reportWindowProblem();
    refreshPanelStatus();
}

ManagePanel *Controller::showPanel()
{
    QScreen *screen = screenByName(platform::activeScreenName());
    if (!screen)
        screen = preferredScreen();
    if (!m_panel || (m_panel->hasOwnFrame() && m_panel->panelScreen() != screen))
        createPanel(screen, m_panel ? m_panel->size() : QSize());
    else if (!m_panel->hasOwnFrame() && screen && m_panel->panelScreen() != screen)
        m_panel->placeOnScreen(screen);
    if (m_stage != Stage::Idle || (m_dialogs > 0 && !panelStaysForDialogs())) {
        m_panelAfterwards = true;  // not on top of the selection or of a dialog
        return m_panel;
    }
    if (m_panel->hasOwnFrame() && m_panel->isVisible() && !m_panel->isActiveWindow())
        m_panel->hide();  // a layer surface gets the keyboard when it appears
    platform::activateProgram();
    m_panel->show();
    refreshPanelStatus();
    if (!m_panel->hasOwnFrame()) {
        m_panel->raise();
        m_panel->activateWindow();
    }
    return m_panel;
}

void Controller::setPanelAside(bool aside)
{
    if (aside) {
        m_panelAfterwards = m_panelAfterwards || (m_panel && m_panel->isVisible());
        if (m_panel)
            m_panel->hide();
    } else if (std::exchange(m_panelAfterwards, false) && m_panel) {
        m_panel->show();
    }
}

// Where the desktop alone decides about places, a window that hides comes back somewhere else.
// There it stays, and dialogs belong to it, which keeps them above it.
bool Controller::panelStaysForDialogs() const
{
    return !m_windowBackend->canPosition(m_panel);
}

QWidget *Controller::dialogParent() const
{
    return m_panel && m_panel->isVisible() ? m_panel.data() : nullptr;
}

// A pin that was just made or asked for must not end up out of sight behind the manage window:
// that one moves aside then.
void Controller::keepInSight(const QUuid &id)
{
    const PinState *s = m_pins->find(id);
    const PinWindow *window = m_windows.value(id);
    if (!s || !window || !m_panel || !m_panel->isVisible())
        return;
    QScreen *screen = m_panel->panelScreen();
    if (screen && screen == window->pinScreen() && m_windowBackend->canPosition(m_panel) && m_windowBackend->canPosition(window))
        m_panel->moveInScreen(makeRoom(m_panel->placeInScreen(), workAreaInScreen(screen), QRect(s->pos, pinWindowSize(*s))));
    if (!m_panel->hasOwnFrame())
        m_panel->raise();
}

// The screen is going away, and with it a manage window that belongs to it.
void Controller::leaveScreen(const QScreen *gone)
{
    if (!m_panel || !m_panel->hasOwnFrame() || (m_panel->panelScreen() && m_panel->panelScreen() != gone))
        return;
    QScreen *other = nullptr;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *candidate : screens) {
        if (candidate != gone && !candidate->name().isEmpty() && (!other || candidate == QGuiApplication::primaryScreen()))
            other = candidate;
    }
    const bool visible = m_panel->isVisible();
    if (other) {
        createPanel(other, m_panel->size());
        if (visible)
            m_panel->show();
    } else {
        m_panel->hide();
        m_panel->deleteLater();
        m_panel = nullptr;
    }
}

// On macOS an action has its default key until the user changes or clears it. On Windows it has none
// until the user names one: SETUNA2 and others may be using it.
QString Controller::hotkeySetting(const ShortcutAction &action) const
{
    QString unset;
#ifdef Q_OS_MACOS
    unset = action.defaultKeys;
#endif
    return m_settings.value(QStringLiteral("hotkeys/") + action.id, unset).toString().trimmed();
}

// The first time the system itself has just asked, with a button that leads to its settings.
void Controller::explainScreenPermission()
{
#ifdef Q_OS_MACOS
    const QString asked = QStringLiteral("capture/askedForPermission");
    if (!m_settings.value(asked, false).toBool()) {
        m_settings.setValue(asked, true);
        return;
    }
    if (m_dialogs > 0)
        return;
    const PinsAside aside(this);
    QMessageBox box(QMessageBox::Information, QStringLiteral("PinDesk"),
                    i18n("macOS does not allow PinDesk to record the screen yet, so there is nothing to select from.\n\n"
                         "Switch PinDesk on under Privacy & Security → Screen & System Audio Recording, then quit PinDesk from its menu and "
                         "start it again."),
                    QMessageBox::Close, dialogParent());
    const QAbstractButton *open = box.addButton(i18n("Open System Settings"), QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton() == open)
        QDesktopServices::openUrl(QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture")));
#endif
}

void Controller::setupHotkeys()
{
#ifdef PINDESK_OWN_HOTKEYS
    delete m_hotkeys;
    m_hotkeys = nullptr;
    m_hotkeyResults.clear();

    // A key that is already taken (on Windows for example by SETUNA2) is reported instead of fought over.
    const QList<ShortcutAction> actions = defaultShortcutActions();
    bool any = false;
    for (const ShortcutAction &action : actions) {
        if (!hotkeySetting(action).isEmpty()) {
            any = true;
            break;
        }
    }
    if (!any)
        return;
    m_hotkeys = new OwnHotkeys(this);
    connect(m_hotkeys, &OwnHotkeys::triggered, this, &Controller::onShortcut);
    QHash<QString, QString> claimedBy;
    QHash<OwnHotkeySpec, QString> claimedByNative;
    for (const ShortcutAction &action : actions) {
        const QString keys = hotkeySetting(action);
        if (keys.isEmpty())
            continue;
        const QKeySequence parsed(keys, QKeySequence::PortableText);
        const QString normalized = parsed.toString(QKeySequence::PortableText);
        const OwnHotkeySpec native = toOwnHotkey(parsed);
        HotkeyResult result{action.description, parsed.isEmpty() ? keys : shownKeys(parsed), {}};
        const QString owner = (!normalized.isEmpty() && claimedBy.contains(normalized))
            ? claimedBy.value(normalized)
            : ((native.valid() && claimedByNative.contains(native)) ? claimedByNative.value(native) : QString());
        if (!owner.isEmpty()) {
            result.error = i18n("%1 is already bound to “%2” in this program").arg(result.keys, owner);
            notify(result.error, true);
        } else {
            if (!normalized.isEmpty())
                claimedBy.insert(normalized, action.description);
            if (native.valid())
                claimedByNative.insert(native, action.description);
            if (!m_hotkeys->registerHotkey(action.id, parsed, &result.error))
                notify(result.error, true);
        }
        m_hotkeyResults.append(result);
    }
#endif
#ifdef Q_OS_LINUX
    // The desktop keeps the bindings: the defaults are only what it is asked for the first
    // time, and what the user changes in the desktop's shortcut settings wins from then on.
    if (!m_settings.value(QStringLiteral("shortcuts/enabled"), true).toBool())
        return;
    m_portalShortcuts = new PortalShortcuts(this);
    connect(m_portalShortcuts, &PortalShortcuts::activated, this, &Controller::onShortcut);
    connect(m_portalShortcuts, &PortalShortcuts::changed, this, [this] {
        if (m_portalShortcuts->state() == PortalShortcuts::State::Unavailable)
            qInfo().noquote() << "pindesk:" << i18n("No global shortcuts registered: %1").arg(m_portalShortcuts->reason());
        refreshPanelStatus();
    });
    m_portalShortcuts->start(shortcutActions());
#endif
}

void Controller::configureHotkeysInteractive()
{
#ifdef PINDESK_OWN_HOTKEYS
    if (m_dialogs > 0)
        return;
    const PinsAside aside(this);
    const QList<ShortcutAction> actions = defaultShortcutActions();
    QDialog dialog(dialogParent());
    dialog.setWindowTitle(i18n("PinDesk · Global hotkeys"));
    dialog.setMinimumWidth(420);

    auto *form = new QFormLayout(&dialog);
#ifdef Q_OS_WIN
    auto *hint = new QLabel(i18n("Leave a field empty for no hotkey. Changes take effect when saved. The keys can also be edited in the "
                                 "registry under %1\\hotkeys.").arg(platform::settingsLocation()));
#else
    auto *hint = new QLabel(i18n("Leave a field empty for no hotkey. Changes take effect when saved."));
#endif
    hint->setWordWrap(true);
    form->addRow(hint);

    auto *conflictHint = new QLabel;
    conflictHint->setWordWrap(true);
    conflictHint->hide();
    form->addRow(conflictHint);
    const auto tell = [&dialog, conflictHint](const QString &text) {
        conflictHint->setText(text);
        conflictHint->setVisible(!text.isEmpty());
        dialog.adjustSize();  // room for all of its lines
    };

    QList<QKeySequenceEdit *> edits;
    QHash<QString, QString> seen;
    QHash<OwnHotkeySpec, QString> seenNative;
    QStringList dupNotes;
    for (const ShortcutAction &action : actions) {
        auto *row = new QHBoxLayout;
        auto *edit = new QKeySequenceEdit;
        edit->setMaximumSequenceLength(1);
        const QString current = hotkeySetting(action);
        if (!current.isEmpty()) {
            const QKeySequence parsed(current, QKeySequence::PortableText);
            const QString normalized = parsed.toString(QKeySequence::PortableText);
            const OwnHotkeySpec native = toOwnHotkey(parsed);
            const QString owner = (!normalized.isEmpty() && seen.contains(normalized))
                ? seen.value(normalized)
                : ((native.valid() && seenNative.contains(native)) ? seenNative.value(native) : QString());
            if (!owner.isEmpty()) {
                dupNotes.append(i18n("%1 is used twice: “%2” keeps it, and the other field was cleared")
                                    .arg(shownKeys(parsed), owner));
            } else {
                if (!normalized.isEmpty())
                    seen.insert(normalized, action.description);
                if (native.valid())
                    seenNative.insert(native, action.description);
                edit->setKeySequence(parsed);
            }
        }
        auto *clearButton = new QPushButton(i18n("Clear"));
        connect(clearButton, &QPushButton::clicked, edit, &QKeySequenceEdit::clear);
        row->addWidget(edit, 1);
        row->addWidget(clearButton);
        form->addRow(i18n("%1:").arg(action.description), row);
        edits.append(edit);
    }
    if (!dupNotes.isEmpty())
        tell(dupNotes.join(QLatin1Char('\n')));
    for (int i = 0; i < edits.size(); ++i) {
        connect(edits.at(i), &QKeySequenceEdit::keySequenceChanged, &dialog, [i, &actions, &edits, tell](const QKeySequence &seq) {
            if (seq.isEmpty())
                return;
            const OwnHotkeySpec native = toOwnHotkey(seq);
            QStringList cleared;
            for (int j = 0; j < edits.size(); ++j) {
                if (j == i)
                    continue;
                const QKeySequence other = edits.at(j)->keySequence();
                const bool same = other == seq || (native.valid() && toOwnHotkey(other) == native);
                if (!same)
                    continue;
                const QSignalBlocker blocker(edits.at(j));
                edits.at(j)->clear();
                cleared.append(actions.at(j).description);
            }
            if (!cleared.isEmpty()) {
                tell(i18n("%1 was moved from “%2” to “%3” (“Cancel” undoes this)")
                         .arg(shownKeys(seq), cleared.join(i18n(", ")), actions.at(i).description));
            }
        });
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(i18n("Save"));
    buttons->button(QDialogButtonBox::Cancel)->setText(i18n("Cancel"));
    auto *defaultsButton = buttons->addButton(i18n("Use recommended keys"), QDialogButtonBox::ResetRole);
    connect(defaultsButton, &QPushButton::clicked, &dialog, [&actions, &edits, tell] {
        for (int i = 0; i < actions.size(); ++i) {
            const QSignalBlocker blocker(edits.at(i));
            edits.at(i)->setKeySequence(QKeySequence(actions.at(i).defaultKeys, QKeySequence::PortableText));
        }
        tell({});
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&actions, &edits, &dialog, tell] {
        QStringList problems;
        for (int i = 0; i < edits.size(); ++i) {
            const QString problem = edits.at(i)->keySequence().isEmpty() ? QString() : ownKeyProblem(edits.at(i)->keySequence());
            if (!problem.isEmpty())
                problems.append(i18n("%1: %2").arg(actions.at(i).description, problem));
        }
        if (problems.isEmpty())
            dialog.accept();
        else
            tell(problems.join(QLatin1Char('\n')));
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);

    // Release active hotkeys while the user records new ones so pressing a bound key does not fire it.
    delete m_hotkeys;
    m_hotkeys = nullptr;
    m_hotkeyResults.clear();

    if (dialog.exec() == QDialog::Accepted) {
        for (int i = 0; i < actions.size(); ++i) {
            const QString key = QStringLiteral("hotkeys/") + actions.at(i).id;
            const QString seq = edits.at(i)->keySequence().toString(QKeySequence::PortableText).trimmed();
#ifdef Q_OS_MACOS
            m_settings.setValue(key, seq);  // empty: no key, not the default one
#else
            if (seq.isEmpty())
                m_settings.remove(key);
            else
                m_settings.setValue(key, seq);
#endif
        }
        m_settings.sync();
    }
    setupHotkeys();
    refreshPanelStatus();
#endif
}

QList<ShortcutAction> Controller::shortcutActions() const
{
    // shortcuts/<id> in the settings file replaces a default key; "none" asks for no key.
    QList<ShortcutAction> actions = defaultShortcutActions();
    for (ShortcutAction &action : actions) {
        const QString key = QStringLiteral("shortcuts/") + action.id;
        if (!m_settings.contains(key))
            continue;
        const QString keys = m_settings.value(key).toString().trimmed();
        action.defaultKeys = keys.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0 ? QString() : keys;
    }
    return actions;
}

void Controller::onShortcut(const QString &id)
{
    // Same path as the command line and the tray, so a key behaves exactly like the command.
    Command command;
    if (id == QLatin1String("capture")) {
        command.kind = Command::Kind::Capture;
    } else if (id == QLatin1String("capture_copy")) {
        command.kind = Command::Kind::Capture;
        command.copyOnly = true;
    } else if (id == QLatin1String("toggle")) {
        command.kind = Command::Kind::Toggle;
    } else if (id == QLatin1String("paste")) {
        command.kind = Command::Kind::Paste;
    } else if (id == QLatin1String("undo_close")) {
        command.kind = Command::Kind::UndoClose;
    } else if (id == QLatin1String("manage")) {
        command.kind = Command::Kind::Manage;
    } else {
        return;
    }
    const ipc::Reply reply = execute(command, QDir::homePath());
    // Pressing the capture key during a capture is not worth a message.
    if (reply.code != 0 && reply.code != 4 && !reply.err.isEmpty())
        notify(reply.err, true);
}

QString Controller::shortcutState() const
{
#ifdef Q_OS_LINUX
    if (!m_portalShortcuts)
        return QStringLiteral("off");
    switch (m_portalShortcuts->state()) {
    case PortalShortcuts::State::Starting:
        return QStringLiteral("starting");
    case PortalShortcuts::State::Active:
        return QStringLiteral("active");
    case PortalShortcuts::State::Unavailable:
        return QStringLiteral("unavailable");
    default:
        return QStringLiteral("off");
    }
#else
    if (!m_hotkeys)
        return QStringLiteral("off");
    return m_hotkeys->registered().isEmpty() ? QStringLiteral("unavailable") : QStringLiteral("active");
#endif
}

QString Controller::shortcutStatusText() const
{
#ifdef Q_OS_LINUX
    if (!m_settings.value(QStringLiteral("shortcuts/enabled"), true).toBool())
        return i18n("Switched off in the settings (shortcuts/enabled=false). ") + platform::shortcutStatus();
    if (!m_portalShortcuts)
        return i18n("The background process registers them with the desktop when it starts; this answer does not come from it");
    switch (m_portalShortcuts->state()) {
    case PortalShortcuts::State::Starting:
        return i18n("Registering with the desktop…");
    case PortalShortcuts::State::Unavailable:
        return i18n("Not registered (%1). Commands can still be bound in the desktop's shortcut settings").arg(m_portalShortcuts->reason());
    case PortalShortcuts::State::Active: {
        QStringList bound;
        QStringList unbound;
        for (const PortalShortcuts::Binding &binding : m_portalShortcuts->bindings()) {
            if (binding.trigger.isEmpty())
                unbound.append(binding.description);
            else
                bound.append(QStringLiteral("%1 %2").arg(binding.description, binding.trigger));
        }
        QString text = i18n("Registered with the desktop; change the keys in its shortcut settings");
        if (!bound.isEmpty())
            text += QStringLiteral("\n  ") + bound.join(QStringLiteral("\n  "));
        if (!unbound.isEmpty())
            text += i18n("\n  No key yet: ") + unbound.join(i18n(", "));
        return text;
    }
    default:
        break;
    }
#else
    if (m_hotkeys)
        return hotkeyReport(m_hotkeyResults);
#endif
    return platform::shortcutStatus();
}

void Controller::reloadIntegration()
{
    // After `install` wrote the launcher entry while this process was already running:
    // KWin may allow the direct capture now, and the desktop knows whose shortcuts these are.
    m_kwinAuthorized = -1;
    m_toldAboutAuthorization = false;
#ifdef PINDESK_OWN_HOTKEYS
    m_settings.sync();
    setupHotkeys();
#endif
#ifdef Q_OS_LINUX
    if (m_portalShortcuts) {
        m_portalShortcuts->stop();
        portal::reset();
        m_portalShortcuts->start(shortcutActions());
    }
#endif
    refreshPanelStatus();
}

void Controller::quit()
{
    if (m_stage != Stage::Idle)
        endCapture();
    // Commit the set of open pins first, then tear the windows down.
    m_saveTimer.stop();
    saveNow();
    m_quitting = true;
    m_store->flush();
    if (m_tray)
        m_tray->hide();
    QCoreApplication::quit();
}

// ---------------------------------------------------------------------------------------
// Commands

ipc::Reply Controller::execute(const Command &command, const QString &workingDirectory)
{
    ipc::Reply reply;
    reply.delivered = true;
    reply.code = 0;

    switch (command.kind) {
    case Command::Kind::Background:
        reply.out = i18n("pindesk is already running");
        break;
    case Command::Kind::Capture: {
        Mode mode = defaultMode();
        mode.pin = !command.copyOnly;
        mode.copy = command.copy || command.copyOnly;
        mode.includePins = mode.includePins || command.includePins;
        QString why;
        if (!beginCapture(mode, 0, &why)) {
            reply.code = 4;
            reply.err = why;
        }
        break;
    }
    case Command::Kind::Pin: {
        QStringList errors;
        const int count = pinFiles(command.files, workingDirectory, &errors);
        reply.out = i18n("Pinned: %1").arg(count);
        if (!errors.isEmpty()) {
            reply.code = 1;
            reply.err = errors.join(QLatin1Char('\n'));
        }
        break;
    }
    case Command::Kind::Paste: {
        QString why;
        if (pasteFromClipboard(&why)) {
            reply.out = i18n("The image on the clipboard has been pinned");
        } else if (platform::sessionInfo().wayland) {
            // Wayland hands the clipboard only to a focused window.
            showPanel()->requestPasteWhenActive();
            reply.out = i18n("The management window is open: the clipboard is read when it gets the focus");
        } else {
            reply.code = 1;
            reply.err = why;
        }
        break;
    }
    case Command::Kind::Toggle:
        if (m_pins->count() == 0)
            reply.out = i18n("No pins");
        else
            reply.out = m_pins->toggleAllHidden() ? i18n("All pins are hidden") : i18n("The hidden pins are back");
        break;
    case Command::Kind::UndoClose:
        if (m_pins->restoreLastClosed()) {
            reply.out = i18n("The last closed pin is back");
        } else {
            reply.code = 1;
            reply.err = i18n("There is no closed pin to reopen");
        }
        break;
    case Command::Kind::Manage:
        showPanel();
        break;
    case Command::Kind::Cancel:
        if (m_stage == Stage::Idle) {
            reply.out = i18n("No capture is in progress");
        } else {
            endCapture();
            reply.out = i18n("Cancelled");
        }
        break;
    case Command::Kind::Quit:
        reply.out = i18n("Quitting");
        if (const QString problem = saveBeforeQuit(); !problem.isEmpty())
            reply.err = problem;
        QTimer::singleShot(0, this, &Controller::quit);
        break;
    case Command::Kind::List:
        if (command.json) {
            reply.out = QString::fromUtf8(QJsonDocument(stateJson()).toJson(QJsonDocument::Indented));
        } else {
            QStringList lines;
            int index = 0;
            for (const QUuid &id : m_pins->ids()) {
                const PinState *s = m_pins->find(id);
                lines.append(i18n("%1  %2×%3 pixels  %4 (%5,%6)  %7%8")
                                 .arg(++index).arg(s->pictureSize().width()).arg(s->pictureSize().height()).arg(s->screenName)
                                 .arg(s->pos.x()).arg(s->pos.y())
                                 .arg(m_pins->isUserHidden(id) ? i18n("hidden") : i18n("shown"),
                                      s->compact ? i18n("  folded") : QString()));
            }
            reply.out = lines.isEmpty() ? i18n("No pins") : lines.join(QLatin1Char('\n'));
        }
        break;
    case Command::Kind::Save: {
        const QUuid id = resolveTarget(command.target);
        QString error;
        if (id.isNull()) {
            reply.code = 1;
            reply.err = i18n("There is no such pin: %1").arg(command.target);
        } else if (!savePinTo(id, QDir(workingDirectory).absoluteFilePath(command.files.value(0)), &error)) {
            reply.code = 1;
            reply.err = error;
        }
        break;
    }
    case Command::Kind::Close:
        if (command.target == QLatin1String("all")) {
            for (const QUuid &id : m_pins->ids())
                m_pins->close(id);
        } else if (const QUuid id = resolveTarget(command.target); !id.isNull()) {
            m_pins->close(id);
        } else {
            reply.code = 1;
            reply.err = i18n("There is no such pin: %1").arg(command.target);
        }
        break;
    case Command::Kind::Doctor:
        reply.out = command.json ? QString::fromUtf8(QJsonDocument(doctorJson()).toJson(QJsonDocument::Indented)) : doctorText();
        break;
    case Command::Kind::ClearSession: {
        QString message;
        if (clearSession(&message)) {
            reply.out = message;
        } else {
            reply.code = 1;
            reply.err = message;
        }
        break;
    }
    case Command::Kind::Reload:
        reloadIntegration();
        break;
    default:
        reply.code = 2;
        reply.err = i18n("The background process cannot carry out this command");
        break;
    }
    return reply;
}

QJsonObject Controller::stateJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("stage"), stageName(int(m_stage)));
    root.insert(QStringLiteral("lastBackend"), m_lastBackend);
    root.insert(QStringLiteral("closed"), m_pins->closedCount());
    root.insert(QStringLiteral("notes"), QJsonArray::fromStringList(m_captureNotes));

    QJsonArray overlays;
    if (m_session) {
        for (SelectionOverlay *overlay : m_session->overlays()) {
            QJsonObject o;
            o.insert(QStringLiteral("screen"), overlay->frame().screenName);
            o.insert(QStringLiteral("width"), overlay->width());
            o.insert(QStringLiteral("height"), overlay->height());
            o.insert(QStringLiteral("frameWidth"), overlay->frame().image.width());
            o.insert(QStringLiteral("frameHeight"), overlay->frame().image.height());
            o.insert(QStringLiteral("exact"), overlay->frame().exact);
            o.insert(QStringLiteral("visible"), overlay->isVisible());
            const QRect sel = overlay->selectionPx();
            o.insert(QStringLiteral("selection"), QJsonArray{sel.x(), sel.y(), sel.width(), sel.height()});
            o.insert(QStringLiteral("adjusting"), overlay->state() == SelectionOverlay::State::Adjust);
            overlays.append(o);
        }
    }
    root.insert(QStringLiteral("overlays"), overlays);

    QJsonArray pins;
    for (const QUuid &id : m_pins->ids()) {
        const PinState *s = m_pins->find(id);
        const PinWindow *window = m_windows.value(id);
        const QSize size = pinWindowSize(*s);
        QJsonObject o;
        o.insert(QStringLiteral("id"), id.toString(QUuid::WithoutBraces));
        o.insert(QStringLiteral("screen"), s->screenName);
        o.insert(QStringLiteral("x"), s->pos.x());
        o.insert(QStringLiteral("y"), s->pos.y());
        o.insert(QStringLiteral("width"), size.width());
        o.insert(QStringLiteral("height"), size.height());
        o.insert(QStringLiteral("imageWidth"), s->pictureSize().width());
        o.insert(QStringLiteral("imageHeight"), s->pictureSize().height());
        const QRect part = s->part();
        o.insert(QStringLiteral("crop"), QJsonArray{part.x(), part.y(), part.width(), part.height()});
        o.insert(QStringLiteral("rotation"), s->orientation.rotation);
        o.insert(QStringLiteral("mirrored"), s->orientation.mirrored);
        QJsonArray boxes;
        for (const Box &box : s->boxes)
            boxes.append(QJsonArray{box.rect.x(), box.rect.y(), box.rect.width(), box.rect.height(), box.line});
        o.insert(QStringLiteral("boxes"), boxes);
        o.insert(QStringLiteral("zoom"), s->zoom);
        o.insert(QStringLiteral("opacity"), s->opacity);
        o.insert(QStringLiteral("compact"), s->compact);
        o.insert(QStringLiteral("hidden"), m_pins->isUserHidden(id));
        o.insert(QStringLiteral("shown"), window && window->isShownToUser());
        if (const QRect frame = window ? window->cropFrame() : QRect(); !frame.isEmpty())
            o.insert(QStringLiteral("cropFrame"), QJsonArray{frame.x(), frame.y(), frame.width(), frame.height()});
        if (window && window->isDrawingBoxes())
            o.insert(QStringLiteral("drawingBoxes"), true);
        pins.append(o);
    }
    root.insert(QStringLiteral("pins"), pins);

    if (m_panel && m_panel->isVisible()) {
        QJsonObject panel;
        const QScreen *screen = m_panel->panelScreen();
        const QRect place = m_panel->placeInScreen();
        panel.insert(QStringLiteral("aboveThePins"), m_panel->hasOwnFrame());
        panel.insert(QStringLiteral("active"), m_panel->isActiveWindow());
        panel.insert(QStringLiteral("screen"), screen ? screen->name() : QString());
        panel.insert(QStringLiteral("x"), place.x());
        panel.insert(QStringLiteral("y"), place.y());
        panel.insert(QStringLiteral("width"), place.width());
        panel.insert(QStringLiteral("height"), place.height());
        root.insert(QStringLiteral("panel"), panel);
    }
    return root;
}

QJsonObject Controller::doctorJson() const
{
    const platform::SessionInfo info = platform::sessionInfo();
    QJsonObject root;
    root.insert(QStringLiteral("version"), QCoreApplication::applicationVersion());
    root.insert(QStringLiteral("qt"), QString::fromLatin1(qVersion()));
    root.insert(QStringLiteral("platform"), info.qtPlatform);
    root.insert(QStringLiteral("sessionType"), info.sessionType);
    root.insert(QStringLiteral("desktop"), info.desktop);

    QJsonArray screens;
    for (QScreen *screen : QGuiApplication::screens()) {
        const QRect g = screen->geometry();
        QJsonObject o;
        o.insert(QStringLiteral("name"), screen->name());
        o.insert(QStringLiteral("x"), g.x());
        o.insert(QStringLiteral("y"), g.y());
        o.insert(QStringLiteral("width"), g.width());
        o.insert(QStringLiteral("height"), g.height());
        bool measured = false;
        o.insert(QStringLiteral("scale"), screenScale(screen, &measured));
        o.insert(QStringLiteral("scaleMeasured"), measured);
        o.insert(QStringLiteral("primary"), screen == QGuiApplication::primaryScreen());
        screens.append(o);
    }
    root.insert(QStringLiteral("screens"), screens);

    QJsonArray capture;
    for (CaptureBackend *backend : m_captureBackends) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), backend->id());
        o.insert(QStringLiteral("name"), backend->name());
        capture.append(o);
    }
    root.insert(QStringLiteral("captureBackends"), capture);
    root.insert(QStringLiteral("lastCaptureBackend"), m_lastBackend);
    root.insert(QStringLiteral("kwinAuthorized"),
                m_kwinAuthorized < 0 ? QStringLiteral("unknown") : (m_kwinAuthorized ? QStringLiteral("yes") : QStringLiteral("no")));

    QJsonObject window;
    window.insert(QStringLiteral("name"), m_windowBackend->name());
    window.insert(QStringLiteral("layerShell"), m_windowBackend->layerShell());
    window.insert(QStringLiteral("canPosition"), m_windowBackend->canPosition());
    window.insert(QStringLiteral("keepsAbove"), m_windowBackend->keepsAbove());
    root.insert(QStringLiteral("pinWindows"), window);

    bool hasTray = m_tray != nullptr;
    if (!hasTray && !m_trayMenu) {
#ifdef Q_OS_LINUX
        if (info.waylandSession) {
            QDBusConnection bus = QDBusConnection::sessionBus();
            hasTray = bus.isConnected() && bus.interface()
                && bus.interface()->isServiceRegistered(QStringLiteral("org.kde.StatusNotifierWatcher"))
                && QSystemTrayIcon::isSystemTrayAvailable();
        } else
#endif
        {
            hasTray = QSystemTrayIcon::isSystemTrayAvailable();
        }
    }
    root.insert(QStringLiteral("tray"), hasTray);
    root.insert(QStringLiteral("shortcuts"), shortcutStatusText());
    root.insert(QStringLiteral("shortcutState"), shortcutState());
    QJsonArray bindings;
    bool justBound = false;
#ifdef Q_OS_LINUX
    if (m_portalShortcuts) {
        justBound = m_portalShortcuts->boundThisRun() && m_portalShortcuts->state() == PortalShortcuts::State::Active;
        for (const PortalShortcuts::Binding &binding : m_portalShortcuts->bindings()) {
            QJsonObject o;
            o.insert(QStringLiteral("id"), binding.id);
            o.insert(QStringLiteral("description"), binding.description);
            o.insert(QStringLiteral("trigger"), binding.trigger);
            bindings.append(o);
        }
    }
#endif
    root.insert(QStringLiteral("shortcutBindings"), bindings);
    root.insert(QStringLiteral("shortcutsJustBound"), justBound);
    root.insert(QStringLiteral("sessionRestore"), restoreEnabled());
    root.insert(QStringLiteral("sessionPath"), m_store->indexPath());
    root.insert(QStringLiteral("sessionSkippedThisRun"), m_skipSaveThisRun);
    root.insert(QStringLiteral("sessionProblem"), sessionProblems().join(QLatin1Char('\n')));
    root.insert(QStringLiteral("desktopEntry"), platform::installedDesktopEntry());
    root.insert(QStringLiteral("autostart"), platform::autostartEnabled());
    QStringList notes = m_startupNotes;
    if (const QString problem = m_windowBackend->problem(); !problem.isEmpty())
        notes.append(problem);
    if (!m_leftBehind.isEmpty())
        notes.append(m_leftBehind);
    root.insert(QStringLiteral("notes"), QJsonArray::fromStringList(notes));
    return root;
}

QString Controller::doctorText() const
{
    const QJsonObject d = doctorJson();
    const platform::SessionInfo info = platform::sessionInfo();
    QStringList lines;
    lines.append(i18n("pindesk %1 (Qt %2)").arg(d.value(QStringLiteral("version")).toString(), d.value(QStringLiteral("qt")).toString()));
    QStringList env;
    if (const QString desktop = d.value(QStringLiteral("desktop")).toString(); !desktop.isEmpty())
        env.append(desktop);
    if (const QString session = d.value(QStringLiteral("sessionType")).toString(); !session.isEmpty())
        env.append(session);
    lines.append(i18n("Desktop: %1, Qt platform plugin %2")
                     .arg(env.isEmpty() ? i18n("unknown") : env.join(QStringLiteral(" / ")),
                          d.value(QStringLiteral("platform")).toString()));
    lines.append(i18n("Monitors:"));
    const QJsonArray screens = d.value(QStringLiteral("screens")).toArray();
    for (const QJsonValue &value : screens) {
        const QJsonObject s = value.toObject();
        const bool rough = info.wayland && !s.value(QStringLiteral("scaleMeasured")).toBool()
            && s.value(QStringLiteral("scale")).toDouble() > 1.5;
        lines.append(i18n("  %1  at %2,%3  logical size %4×%5  scale %6%7%8")
                         .arg(s.value(QStringLiteral("name")).toString())
                         .arg(s.value(QStringLiteral("x")).toInt()).arg(s.value(QStringLiteral("y")).toInt())
                         .arg(s.value(QStringLiteral("width")).toInt()).arg(s.value(QStringLiteral("height")).toInt())
                         .arg(s.value(QStringLiteral("scale")).toDouble())
                         .arg(rough ? i18n(" (rounded by Qt; the exact value is shown after a capture)") : QString())
                         .arg(s.value(QStringLiteral("primary")).toBool() ? i18n("  primary") : QString()));
    }
    QStringList chain;
    for (CaptureBackend *backend : m_captureBackends)
        chain.append(backend->name());
    lines.append(i18n("Capture methods (tried in this order): %1").arg(chain.join(QStringLiteral(" → "))));
    lines.append(i18n("Last method used: %1").arg(m_lastBackend.isEmpty() ? i18n("no capture yet") : m_lastBackend));
    const QString authorized = d.value(QStringLiteral("kwinAuthorized")).toString();
    if (authorized == QLatin1String("no"))
        lines.append(i18n("KWin capture screen by screen: not allowed (run pindesk install once)"));
    else if (authorized == QLatin1String("yes"))
        lines.append(i18n("KWin capture screen by screen: allowed"));
    lines.append(i18n("Pin windows: %1").arg(m_windowBackend->name()));
    const bool kde = info.desktop.contains(QLatin1String("KDE"), Qt::CaseInsensitive);
    const QString above = m_windowBackend->keepsAbove()
        ? i18n("yes")
        : (kde ? i18n("no (the KWin rule has to be imported)")
               : i18n("no (switch it on in the window menu, for example with Alt+Space)"));
    lines.append(i18n("  Can be positioned: %1; on top without configuration: %2")
                     .arg(m_windowBackend->canPosition() ? i18n("yes") : i18n("no"), above));
    lines.append(i18n("Tray: %1").arg(d.value(QStringLiteral("tray")).toBool()
                                          ? i18n("available")
                                          : i18n("none (open the management window with the manage command)")));
    lines.append(i18n("Shortcuts: %1").arg(shortcutStatusText()));
    const QString entry = d.value(QStringLiteral("desktopEntry")).toString();
    if (!platform::desktopEntryPath().isEmpty())
        lines.append(i18n("Launcher entry: %1").arg(entry.isEmpty() ? i18n("none (run pindesk install)") : entry));
    if (!platform::autostartEntryPath().isEmpty())
        lines.append(i18n("Start at login: %1").arg(d.value(QStringLiteral("autostart")).toBool() ? i18n("yes") : i18n("no")));
    lines.append(i18n("Restore unclosed pins: %1 (%2)")
                     .arg(!restoreEnabled()        ? i18n("off")
                              : m_skipSaveThisRun ? i18n("on, but not saved during this run")
                                                  : i18n("on"),
                          m_store->indexPath()));
    const QStringList problems = sessionProblems();
    for (const QString &problem : problems)
        lines.append(i18n("Note: %1").arg(problem));
    const QJsonArray notes = d.value(QStringLiteral("notes")).toArray();
    for (const QJsonValue &note : notes)
        lines.append(i18n("Note: %1").arg(note.toString()));
    return lines.join(QLatin1Char('\n'));
}

}  // namespace pd
