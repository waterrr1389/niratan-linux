// SPDX-License-Identifier: GPL-3.0-or-later
//
// Brings a window to the front, also from minimised, with the activation token
// of the launch that asked for it. Wayland lets a window come forward only with
// such a token; without one KWin marks it in the task bar instead.

#pragma once

#include <QByteArray>

class QWindow;

namespace niratan::ui {

void raise_window(QWindow* window, const QByteArray& activation_token);

}  // namespace niratan::ui
