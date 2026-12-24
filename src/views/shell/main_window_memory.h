// SPDX-License-Identifier: GPL-3.0-or-later
//
// How large the main window opens: as it last closed, kept by
// services/settings/global_settings. A place is not kept, because Wayland
// neither tells a window where it is nor lets it choose.

#pragma once

#include <QObject>
#include <QSize>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

namespace niratan::ui {

class MainWindowMemory : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    using QObject::QObject;

    // The stored normal size, or `standard` when there is none or it does not
    // fit between `minimum` and the room on the window's screen.
    Q_INVOKABLE QSize size(QWindow* window, const QSize& standard, const QSize& minimum) const;
    Q_INVOKABLE bool maximized() const;
    Q_INVOKABLE void store(const QSize& normal, bool maximized) const;
};

}  // namespace niratan::ui
