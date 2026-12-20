// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared by the tests that drive the Appearance settings form in a window of
// its own (tst_settings_appearance, tst_motion_speed): the window, the
// searches its cases make, the warning check and the program setup.
//
// - take_warnings: lets queued work run, then returns and clears the QML
//   warnings collected so far.
// - visible_item: the first item named `name` below `root` when it is
//   visible, else null.
// - text_top: the scene top of the first visible item whose text is `text`,
//   or -1 when there is none.
// - theme_picker: the Theme card's reader-theme picker, found by its labels
//   because the segmented control carries its name only as an accessibility
//   property.
// - open_appearance: AppearanceSettings in a 720 wide window `height` tall,
//   its detail found and settled; fails the calling case otherwise (use it
//   through NIRATAN_SETUP).
// - run_appearance_test: the program a form test runs, offscreen like
//   tests/qml/tst_qml_load.cpp: URL schemes registered and QtWebEngineQuick
//   initialized before the application object, the data root moved out of
//   the user's home, then the Test object executed.

#pragma once

#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "../viewmodels/data_root.h"
#include "settings_form_fixture.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSize>
#include <QString>
#include <QTest>
#include <QUrl>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <memory>

namespace niratan::test {

inline QString take_warnings() {
    QTest::qWait(50);
    const QString report = g_warnings.join('\n');
    g_warnings.clear();
    return report;
}

inline QQuickItem* visible_item(QQuickItem* root, const QString& name) {
    QQuickItem* item = item_named(root, name);
    return item != nullptr && item->isVisible() ? item : nullptr;
}

inline double text_top(QQuickItem* root, const QString& text) {
    for (QQuickItem* item : visual_items(root)) {
        if (item->isVisible() && item->property("text").toString() == text) {
            return item->mapRectToScene(item->boundingRect()).top();
        }
    }
    return -1;
}

inline QQuickItem* theme_picker(QQuickItem* root) {
    for (QQuickItem* item : visual_items(root)) {
        const QVariant labels = item->property("model");
        if (labels.isValid() && labels.toStringList().contains(QStringLiteral("Custom"))) {
            return item;
        }
    }
    return nullptr;
}

inline QQuickItem* appearance_detail(QQuickWindow* window) {
    return window->findChild<QQuickItem*>(QStringLiteral("settings-appearance"));
}

inline void open_appearance(QQmlApplicationEngine& engine, int height, QQuickWindow*& window,
                            std::unique_ptr<QObject>& object, QQuickItem*& appearance) {
    object = create_settings_form(
        engine,
        QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/settings/AppearanceSettings.qml")),
        QSize(720, height), window);
    QVERIFY2(object != nullptr, "AppearanceSettings was not created");
    appearance = appearance_detail(window);
    QVERIFY(appearance);
    QTest::qWait(50);
}

template <typename Test> int run_appearance_test(int argc, char* argv[]) {
    ui::register_popup_url_schemes();
    ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();

    // Keep profile, cache, settings and temp paths out of the user's home.
    TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    QGuiApplication app(argc, argv);
    configure_qml_test_app();

    Test test;
    return QTest::qExec(&test, argc, argv);
}

}  // namespace niratan::test
