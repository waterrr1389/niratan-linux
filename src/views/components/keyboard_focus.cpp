// SPDX-License-Identifier: GPL-3.0-or-later

#include "keyboard_focus.h"

#include <QtQuick/private/qquickitem_p.h>

namespace niratan::ui {

bool KeyboardFocus::cameByTab(const QQuickItem* item) {
    if (item == nullptr) {
        return false;
    }
    const Qt::FocusReason reason = QQuickItemPrivate::get(item)->lastFocusChangeReason();
    return reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason;
}

}  // namespace niratan::ui
