// SPDX-License-Identifier: GPL-3.0-or-later
//
// Drags of a ChromeWindow by its title strip with real mouse events. The
// offscreen platform moves no window, so a drag counts as a move once the
// window has asked for one (systemMoveRequested).

#pragma once

#include <QPoint>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

namespace niratan::test {

// Presses at `from` and moves well past the drag distance; the button's release
// follows unless the window manager keeps it. Whether the window asked to move.
inline bool drag_moves_window(QQuickWindow* window, QPoint from, bool released = true) {
    QSignalSpy moves(window, SIGNAL(systemMoveRequested()));
    const QPoint to = from + QPoint(60, 4);
    QTest::mouseMove(window, from);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, from + QPoint(30, 2));
    QTest::mouseMove(window, to);
    if (released) {
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    }
    return moves.size() == 1;
}

}  // namespace niratan::test
