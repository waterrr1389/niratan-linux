// SPDX-License-Identifier: GPL-3.0-or-later

#include "raise_window.h"

#include <KWindowSystem>

#include <QString>
#include <QWindow>

namespace niratan::ui {

void raise_window(QWindow* window, const QByteArray& activation_token) {
    // The window manager restores a minimised window as it activates it, with
    // the maximised state Qt no longer knows.
    KWindowSystem::setCurrentXdgActivationToken(QString::fromUtf8(activation_token));
    window->raise();
    KWindowSystem::activateWindow(window);
}

}  // namespace niratan::ui
