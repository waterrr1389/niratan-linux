// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tells QML how an item got the keyboard. Qt Quick Controls have a
// `focusReason` for this; a plain Item keeps the reason but does not show it
// to QML.

#pragma once

#include <QObject>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

namespace niratan::ui {

class KeyboardFocus : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    using QObject::QObject;

    // Whether the last change of `item`'s focus was a Tab or Shift+Tab.
    Q_INVOKABLE static bool cameByTab(const QQuickItem* item);
};

}  // namespace niratan::ui
