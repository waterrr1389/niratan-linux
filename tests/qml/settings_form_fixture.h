// SPDX-License-Identifier: GPL-3.0-or-later
//
// Window loaders shared by the settings form tests: one settings form alone
// in a window of its own, and MainWindow opened on a section. Each returns
// the object that owns the window and sets `window`, or returns null when a
// step failed; the test checks the result.

#pragma once

#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QTest>
#include <QUrl>

#include <memory>

namespace niratan::test {

// The settings form at `url`, filling a window of `size` that owns it.
inline std::unique_ptr<QObject> create_settings_form(QQmlApplicationEngine& engine, const QUrl& url,
                                                     QSize size, QQuickWindow*& window) {
    auto host = std::make_unique<QQuickWindow>();
    host->resize(size);
    QQmlComponent component(&engine, url);
    std::unique_ptr<QObject> object(component.beginCreate(engine.rootContext()));
    auto* form = qobject_cast<QQuickItem*>(object.get());
    if (form) {
        form->setParentItem(host->contentItem());
        form->setSize(QSizeF(host->size()));
    }
    if (object) {
        component.completeCreate();
    }
    if (!form || component.isError()) {
        return {};
    }
    object.release()->setParent(host.get());
    host->show();
    if (!QTest::qWaitForWindowExposed(host.get())) {
        return {};
    }
    window = host.get();
    return host;
}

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
