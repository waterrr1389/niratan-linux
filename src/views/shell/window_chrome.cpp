// SPDX-License-Identifier: GPL-3.0-or-later

#include "window_chrome.h"

#include <QByteArray>
#include <QtGlobal>

namespace niratan::ui {

WindowChrome::WindowChrome(QObject* parent) : QObject(parent) {
    const QByteArray value = qgetenv("NIRATAN_SYSTEM_TITLEBAR");
    system_title_bar_ = !value.isEmpty() && value != "0";
}

}  // namespace niratan::ui
