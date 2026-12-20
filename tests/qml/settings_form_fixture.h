// SPDX-License-Identifier: GPL-3.0-or-later
//
// The MainWindow loader shared by the settings tests. It returns the object
// that owns the window and sets `window`, or returns null when a step failed;
// the test checks the result.

#pragma once

#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QSize>
#include <QString>
#include <QTest>

#include <memory>

namespace niratan::test {

// MainWindow opened on the sidebar section `section_index`, resized to `size`.
inline std::unique_ptr<QObject> create_main_window(QQmlApplicationEngine& engine, int section_index,
                                                   QSize size, QQuickWindow*& window) {
    QQmlComponent component(&engine);
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    if (component.isError()) {
        return {};
    }
    std::unique_ptr<QObject> object(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), section_index}}));
    window = qobject_cast<QQuickWindow*>(object.get());
    if (window == nullptr) {
        return {};
    }
    window->resize(size);
    if (!QTest::qWaitForWindowExposed(window)) {
        return {};
    }
    return object;
}

}  // namespace niratan::test
