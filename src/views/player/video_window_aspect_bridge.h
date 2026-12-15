// SPDX-License-Identifier: GPL-3.0-or-later
//
// QML access to models/video_window_aspect.h. The pure arithmetic lives in
// the model; this class only maps QML's strings and numbers onto it, so the
// Video window and the player page can share one implementation with the C++
// tests. A ratio of zero (or NaN) means that no ratio is known.
//
// It also hands the Video window what QML's Screen attached type lacks: the
// available area of one screen (Screen only reports the whole virtual
// desktop's), and a way to drop a maximized or full-screen state while the
// window is hidden, so a reopened window starts normal before it is shown.
// It reads and stores whether the window was maximized when it last closed,
// settings.json's videoWindowMaximized through services/player/video_settings.
//
// QML name: VideoWindowAspect, a singleton in the Niratan module.

#pragma once

#include <QObject>
#include <QRect>
#include <QSizeF>
#include <QVariant>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class VideoWindowAspectBridge : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoWindowAspect)
    QML_SINGLETON

   public:
    explicit VideoWindowAspectBridge(QObject* parent = nullptr);

    // QVariant wraps an invalid QVariant when no ratio is known.
    Q_INVOKABLE QVariant videoAspectRatio(const QSizeF& displaySize, const QString& overrideValue,
                                          int rotation) const;
    Q_INVOKABLE QSizeF fittedContentSize(const QSizeF& currentContentSize, qreal videoAspectRatio,
                                         qreal sidebarWidth,
                                         const QSizeF& visibleContentFrame) const;
    Q_INVOKABLE qreal aspectFittingSidebarWidth(const QSizeF& contentSize, qreal videoAspectRatio,
                                                qreal proposedWidth, qreal minWidth,
                                                qreal maxWidth) const;
    // "width", "height" or an empty string when the delta is negligible.
    Q_INVOKABLE QString resizeDriver(const QSizeF& currentFrameSize,
                                     const QSizeF& proposedFrameSize, qreal videoAspectRatio) const;
    Q_INVOKABLE QSizeF constrainedFrameSize(const QSizeF& currentFrameSize,
                                            const QSizeF& proposedFrameSize,
                                            const QSizeF& frameDecorationSize,
                                            qreal videoAspectRatio, qreal sidebarWidth,
                                            const QSizeF& minimumFrameSize,
                                            const QString& resizeDriver) const;
    // QScreen::availableGeometry of the window's screen; an empty rectangle
    // without a window or screen.
    Q_INVOKABLE QRect availableGeometry(QWindow* window) const;
    // The part of that area the window's content may take so that its frame,
    // title bar included, stays on the screen.
    Q_INVOKABLE QRect availableContentGeometry(QWindow* window) const;
    // Clears maximized, full-screen and minimized states without showing the
    // window.
    Q_INVOKABLE void clearWindowStates(QWindow* window) const;
    // videoWindowMaximized in the data root's settings.json; storing leaves
    // every other key as it is and reports whether the file was written.
    Q_INVOKABLE bool storedWindowMaximized() const;
    Q_INVOKABLE bool storeWindowMaximized(bool maximized) const;
};
