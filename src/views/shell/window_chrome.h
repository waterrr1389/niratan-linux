// SPDX-License-Identifier: GPL-3.0-or-later
//
// Whether the main, reader and video windows draw their own title bar. They
// are frameless by default: the main window's toolbar row and a strip along
// the top of the reader and video windows move the window, a double click
// there toggles maximised, and a band along every edge resizes it, all
// through the window manager (ChromeWindow), which ends the press it hands over
// with releasePress.
//
// NIRATAN_SYSTEM_TITLEBAR is the escape hatch for a desktop where the
// frameless window misbehaves: any non-empty value other than `0` (`1`,
// `true`, `yes`) restores the desktop's title bar;
// unset, empty or `0` keeps the windows frameless. The variable is read once,
// when the singleton is created, so once per QML engine: a test sets it before
// creating its engine.

#pragma once

#include <QObject>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

namespace niratan::ui {

class WindowChrome : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool systemTitleBar READ systemTitleBar CONSTANT)

   public:
    explicit WindowChrome(QObject* parent = nullptr);

    bool systemTitleBar() const { return system_title_bar_; }

    // Ends the press the window's item holds. A window manager that takes over
    // a move or resize may keep the button's release to itself; the item would
    // stay pressed and swallow the window's next click.
    Q_INVOKABLE static void releasePress(QQuickWindow* window);

   private:
    bool system_title_bar_ = false;
};

}  // namespace niratan::ui
