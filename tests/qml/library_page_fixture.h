// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared setup for the bookshelf page tests: LibraryPage.qml created in its
// own 1100x680 window, sized to it, with its LibraryViewModel found. A test
// runs create(), does what it needs before the window shows (finding items,
// choosing a sort), then show(). Both steps check themselves with the test's
// own assertions; a test calls them through NIRATAN_SETUP so a failed step
// ends it.

#pragma once

#include "../viewmodels/setup_step.h"

#include "viewmodels/library/library_view_model.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QTest>
#include <QUrl>

#include <memory>

namespace niratan::test {

struct LibraryPageWindow {
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQmlComponent> component;
    std::unique_ptr<QObject> object;
    QQuickItem* page = nullptr;
    viewmodels::LibraryViewModel* model = nullptr;

    // Creates the page inside the window at the window's size and finds its
    // view model; the window is not shown yet.
    void create() {
        window.resize(1100, 680);
        const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml"));
        component = std::make_unique<QQmlComponent>(&engine, url);
        QVERIFY2(!component->isError(), qPrintable(component->errorString()));
        object.reset(component->beginCreate(engine.rootContext()));
        QVERIFY(object);
        page = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(page);
        page->setParentItem(window.contentItem());
        page->setWidth(window.width());
        page->setHeight(window.height());
        component->completeCreate();
        model = page->findChild<viewmodels::LibraryViewModel*>();
        QVERIFY(model);
    }

    // Shows the window and waits until it is exposed.
    void show() {
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
    }
};

}  // namespace niratan::test
