// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shell's reader and video windows for tests that use them: created at
// once, as a first use creates them (MainWindow's requireReaderWindow and
// requireVideoWindow), rather than waited for from the start-up warm-up,
// whose order tst_flow_startup covers.

#pragma once

#include <QMetaObject>
#include <QQuickWindow>
#include <QString>

namespace niratan::test {

// `name` is "readerWindow" or "videoWindow"; null when the shell has no such
// window.
inline QQuickWindow* shell_window(QQuickWindow* main, const QString& name) {
    const char* require =
        name == QLatin1String("readerWindow") ? "requireReaderWindow" : "requireVideoWindow";
    if (main == nullptr || !QMetaObject::invokeMethod(main, require)) {
        return nullptr;
    }
    return main->findChild<QQuickWindow*>(name);
}

}  // namespace niratan::test
