// SPDX-License-Identifier: GPL-3.0-or-later
//
// The frame state of a frameless ChromeWindow and its compositor shadow.
//
// `framed` holds while the window wants its own frame (`wanted`, the
// ChromeWindow's customChrome), is visible, windowed (not maximised, not
// minimised, not full screen) and not tiled. ChromeWindow rounds its corners,
// draws its hairline and makes its colour transparent only while framed.
//
// The shadow is the compositor's, through KWindowShadow (KF6 KWindowSystem):
// on Wayland it is KWin's org_kde_kwin_shadow protocol, under X11 the
// _KDE_NET_WM_SHADOW property; KWin draws the tiles around the window outside
// its geometry, so the window keeps its exact size and still snaps and
// tiles. Only KDE Plasma is supported; elsewhere the shadow does not show.
// `color` gives the shadow's hue and `activeOpacity` or `inactiveOpacity` its
// strength. The eight tiles are built once per look (colour, opacity, device
// pixel ratio) from the tokens and kept; the active and the inactive window
// use their own set. `shadowRequested` is true exactly while the frame has
// asked KWindowShadow to attach, whether or not the platform could, so a test
// sees the decision without KWin.
//
// Tiled: Qt has no public tiled state. On Wayland the xdg-shell tiled edges
// come from QtWaylandClient's private QWaylandWindow; any tiled edge counts.
// Under X11 KWin's tiling is not known and the window keeps its frame.

#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QSharedPointer>
#include <QtQml/qqmlregistration.h>

#include <memory>

class KWindowShadow;
class KWindowShadowTile;

namespace niratan::ui {

class WindowFrame : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickWindow* window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY wantedChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(qreal radius MEMBER radius_ NOTIFY lookChanged)
    Q_PROPERTY(qreal blur MEMBER blur_ NOTIFY lookChanged)
    Q_PROPERTY(qreal offset MEMBER offset_ NOTIFY lookChanged)
    Q_PROPERTY(QColor color MEMBER color_ NOTIFY lookChanged)
    Q_PROPERTY(qreal activeOpacity MEMBER active_opacity_ NOTIFY lookChanged)
    Q_PROPERTY(qreal inactiveOpacity MEMBER inactive_opacity_ NOTIFY lookChanged)
    Q_PROPERTY(bool tiled READ tiled NOTIFY tiledChanged)
    Q_PROPERTY(bool framed READ framed NOTIFY framedChanged)
    Q_PROPERTY(bool shadowRequested READ shadowRequested NOTIFY shadowRequestedChanged)

   public:
    explicit WindowFrame(QObject* parent = nullptr);
    ~WindowFrame() override;

    QQuickWindow* window() const { return window_; }
    void setWindow(QQuickWindow* window);
    bool wanted() const { return wanted_; }
    void setWanted(bool wanted);
    bool active() const { return active_; }
    void setActive(bool active);
    bool tiled() const { return tiled_; }
    bool framed() const { return framed_; }
    bool shadowRequested() const { return shadow_requested_; }

   signals:
    void windowChanged();
    void wantedChanged();
    void activeChanged();
    void lookChanged();
    void tiledChanged();
    void framedChanged();
    void shadowRequestedChanged();

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    using Tiles = QList<QSharedPointer<KWindowShadowTile>>;

    void update();
    void readTiled();
    void attachShadow();
    void detachShadow();
    Tiles tilesFor(qreal opacity, qreal ratio);
    int extent() const;
    int reach() const;

    QPointer<QQuickWindow> window_;
    bool wanted_ = false;
    bool active_ = true;
    qreal radius_ = 0;
    qreal blur_ = 0;
    qreal offset_ = 0;
    QColor color_;
    qreal active_opacity_ = 0;
    qreal inactive_opacity_ = 0;
    bool tiled_ = false;
    bool framed_ = false;
    bool shadow_requested_ = false;
    std::unique_ptr<KWindowShadow> shadow_;
    QHash<QString, Tiles> tiles_;
};

}  // namespace niratan::ui
