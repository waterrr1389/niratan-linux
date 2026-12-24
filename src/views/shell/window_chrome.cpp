// SPDX-License-Identifier: GPL-3.0-or-later

#include "window_chrome.h"

#include <QByteArray>
#include <QQuickItem>
#include <QtGlobal>

namespace niratan::ui {

WindowChrome::WindowChrome(QObject* parent) : QObject(parent) {
    const QByteArray value = qgetenv("NIRATAN_SYSTEM_TITLEBAR");
    system_title_bar_ = !value.isEmpty() && value != "0";
}

void WindowChrome::releasePress(QQuickWindow* window) {
    if (window == nullptr) {
        return;
    }
    if (QQuickItem* grabber = window->mouseGrabberItem()) {
        grabber->ungrabMouse();
    }
}

}  // namespace niratan::ui
