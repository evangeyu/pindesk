// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Test helper: covers every screen with a pattern whose colour says which screen and
// which cell a pixel belongs to. Cells are 80 x 80 device pixels:
//   red   = 8 + 15 * column
//   green = 8 + 25 * row
//   blue  = 60 + 120 * screen index (in QGuiApplication::screens() order)
// With --alt the palette changes (red = 247 - 15 * column, green = 247 - 25 * row,
// blue = 100 + 120 * screen index) and the window goes one layer up, so a second instance
// replaces what is on screen: a pin taken before still shows the first palette.
// The windows sit below pins and selection overlays.
#include <LayerShellQt/Window>

#include <QApplication>
#include <QPainter>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#include <cmath>
#include <cstdio>

class Pattern : public QWidget
{
public:
    Pattern(int index, QScreen *screen, bool alt) : m_index(index), m_alt(alt)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setScreen(screen);
        setGeometry(screen->geometry());
        winId();
        windowHandle()->setScreen(screen);
        auto *layer = LayerShellQt::Window::get(windowHandle());
#ifdef LAYERSHELLQTINTERFACE_DEPRECATED_VERSION_6_6
        layer->setWantsToBeOnActiveScreen(false);
#else
        layer->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
#endif
        layer->setLayer(alt ? LayerShellQt::Window::LayerBottom : LayerShellQt::Window::LayerBackground);
        layer->setScope(alt ? QStringLiteral("pattern-alt") : QStringLiteral("pattern"));
        layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                        | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
        layer->setExclusiveZone(-1);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const double dpr = devicePixelRatioF();
        p.scale(1.0 / dpr, 1.0 / dpr);  // paint in device pixels
        const int w = int(std::ceil(width() * dpr)), h = int(std::ceil(height() * dpr));
        for (int row = 0; row * 80 < h; ++row) {
            for (int col = 0; col * 80 < w; ++col)
                p.fillRect(col * 80, row * 80, 80, 80,
                           m_alt ? QColor(247 - 15 * col, 247 - 25 * row, 100 + 120 * m_index)
                                 : QColor(8 + 15 * col, 8 + 25 * row, 60 + 120 * m_index));
        }
    }

private:
    int m_index;
    bool m_alt;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const bool alt = app.arguments().contains(QStringLiteral("--alt"));
    const QList<QScreen *> screens = app.screens();
    for (int i = 0; i < screens.size(); ++i) {
        (new Pattern(i, screens.at(i), alt))->show();
        std::printf("%d %s\n", i, qPrintable(screens.at(i)->name()));
    }
    std::fflush(stdout);
    return app.exec();
}
