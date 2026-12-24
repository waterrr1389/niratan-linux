// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads the QML layer offscreen: the application window and every page from
// src/views/pages, each with the state it needs from an empty data root. Any
// QML warning, binding error or creation failure fails the test; a page that
// cannot load without real data is reported rather than silenced.
//
// The process mirrors src/main.cpp: URL schemes are registered and
// QtWebEngineQuick initialized before the application object, and the Niratan
// style is selected before a component is created. Pages are parented to a
// window before they complete, because Overlay.overlay and Window.window only
// resolve inside one, as in the application.

#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "models/profiles/dictionary_settings.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"

#include "../viewmodels/data_root.h"
#include "../support/quick_items.h"
#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"

#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QScopedPointer>
#include <QTemporaryDir>
#include <QUrl>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::error_text;
using niratan::test::g_previous_handler;
using niratan::test::g_warnings;
using niratan::test::warnings_after;

QStringList visual_page_texts(QQuickItem* page) {
    return niratan::test::visual_texts(page);
}

using niratan::test::visual_items;

}  // namespace

class QmlLoadTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void main_window_loads();
    void page_components_load();
    void profile_delete_confirms_with_its_button();
    void shared_components_load();
    void inspector_font_picker_stores_the_chosen_family();
    void kept_appearance_form_rereads_the_active_profile();
    void an_imported_font_becomes_the_reading_font();

   private:
    // Empty when the component loaded without a QML warning.

    // Creates a page from src/views/pages inside window; null with error set.
    std::unique_ptr<QObject> create_page(const QString& page, QQuickWindow& window, QString& error);

    QObject* main_window();
    QQmlApplicationEngine engine_;
};

void QmlLoadTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

QObject* QmlLoadTest::main_window() {
    if (engine_.rootObjects().isEmpty()) {
        engine_.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    }
    return engine_.rootObjects().value(0);
}

void QmlLoadTest::main_window_loads() {
    QVERIFY2(main_window(), "MainWindow was not created");
    const QString warnings = warnings_after(QStringLiteral("MainWindow"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

void QmlLoadTest::page_components_load() {
    const QStringList pages{
        QStringLiteral("AnkiSettingsPage"),
        QStringLiteral("DictionaryPage"),
        QStringLiteral("DictionarySettingsPage"),
        QStringLiteral("LibraryPage"),
        QStringLiteral("PlayerPage"),
        QStringLiteral("ProfilesPage"),
        QStringLiteral("ReaderPage"),
        QStringLiteral("SettingsPage"),
        QStringLiteral("StatisticsPage"),
        QStringLiteral("VideoLibraryPage"),
    };

    QQuickWindow window;
    window.resize(960, 640);

    for (const QString& page : pages) {
        QString error;
        std::unique_ptr<QObject> object = create_page(page, window, error);
        QVERIFY2(object != nullptr, qPrintable(error));

        const QString warnings = warnings_after(page);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
        object.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

std::unique_ptr<QObject> QmlLoadTest::create_page(const QString& page, QQuickWindow& window,
                                                  QString& error) {
    const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/%1.qml").arg(page));
    QQmlComponent component(&engine_, url);
    if (component.isError()) {
        error = page + QStringLiteral(": ") + error_text(component);
        return {};
    }

    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    if (!object) {
        error = page + QStringLiteral(": ") + error_text(component);
        return {};
    }

    auto* item = qobject_cast<QQuickItem*>(object.get());
    if (item == nullptr) {
        error = page + QStringLiteral(" is not an Item");
        return {};
    }
    item->setParentItem(window.contentItem());
    item->setWidth(960);
    item->setHeight(640);
    component.completeCreate();
    return object;
}

// Delete confirmation, driven as a user does: right-click the row, choose
// Delete, and confirm in the alert. Return does not confirm and Escape
// cancels; only the Delete button removes the profile.
void QmlLoadTest::profile_delete_confirms_with_its_button() {
    QTemporaryDir profile_root;
    QVERIFY(profile_root.isValid());
    const auto previous_root = qgetenv("XDG_DATA_HOME");
    const auto restore_root = qScopeGuard([&] { qputenv("XDG_DATA_HOME", previous_root); });
    QVERIFY(qputenv("XDG_DATA_HOME", profile_root.path().toUtf8()));

    QQuickWindow window;
    window.resize(960, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QString error;
    const auto page = create_page(QStringLiteral("ProfilesPage"), window, error);
    QVERIFY2(page, qPrintable(error));

    auto* create = page->findChild<QObject*>(QStringLiteral("createProfileButton"));
    auto* editor = page->findChild<QObject*>(QStringLiteral("profileEditor"));
    auto* name = page->findChild<QObject*>(QStringLiteral("profileNameField"));
    auto* save = page->findChild<QObject*>(QStringLiteral("saveProfileButton"));
    auto* alert = page->findChild<QObject*>(QStringLiteral("profileDeleteAlert"));
    QVERIFY(create && editor && name && save && alert);
    QVERIFY(QMetaObject::invokeMethod(create, "click"));
    QTRY_VERIFY(editor->property("opened").toBool());
    QVERIFY(name->setProperty("text", QStringLiteral("Demo Reader")));
    QVERIFY(QMetaObject::invokeMethod(save, "click"));
    QTRY_VERIFY(!editor->property("visible").toBool());

    const auto active_id = [] {
        return niratan::profiles::ProfileRepository{niratan::storage::data_root()}
            .active_profile()
            .id;
    };
    // A new profile becomes the active one.
    const std::string created = active_id();
    QVERIFY(created != "default-ja");
    const auto index = niratan::storage::data_root() / "Profiles" / "profiles.json";
    const auto stored = [&] {
        QFile file(QString::fromStdString(index.string()));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };
    QVERIFY(stored().contains(QStringLiteral("Demo Reader")));

    const auto shown_with_text = [&](const QString& text) -> QQuickItem* {
        for (QQuickItem* item : visual_items(window.contentItem())) {
            if (item->isVisible() && item->property("text").toString() == text) {
                return item;
            }
        }
        return nullptr;
    };
    const auto click = [&](QQuickItem* item, Qt::MouseButton button) {
        QTest::mouseClick(&window, button, Qt::NoModifier,
                          item->mapToScene(item->boundingRect().center()).toPoint());
    };
    const auto open_delete = [&] {
        QQuickItem* row = shown_with_text(QStringLiteral("Demo Reader"));
        QVERIFY(row != nullptr);
        click(row, Qt::RightButton);
        QQuickItem* entry = nullptr;
        QTRY_VERIFY((entry = shown_with_text(QStringLiteral("Delete"))) != nullptr);
        click(entry, Qt::LeftButton);
        QTRY_VERIFY(alert->property("opened").toBool());
    };

    open_delete();
    QTest::keyClick(&window, Qt::Key_Return);
    QTest::qWait(50);
    QVERIFY(alert->property("visible").toBool());
    QTest::keyClick(&window, Qt::Key_Escape);
    QTRY_VERIFY(!alert->property("visible").toBool());
    QVERIFY(stored().contains(QStringLiteral("Demo Reader")));
    QCOMPARE(active_id(), created);

    open_delete();
    QQuickItem* confirm = nullptr;
    for (QQuickItem* item : visual_items(
             qobject_cast<QQuickItem*>(alert->property("contentItem").value<QObject*>()))) {
        if (item->isVisible() && item->property("text").toString() == QStringLiteral("Delete")) {
            confirm = item;
        }
    }
    QVERIFY(confirm != nullptr);
    click(confirm, Qt::LeftButton);
    QTRY_VERIFY(!stored().contains(QStringLiteral("Demo Reader")));
    QTRY_VERIFY(!visual_page_texts(window.contentItem()).contains(QStringLiteral("Demo Reader")));
    QCOMPARE(active_id(), std::string("default-ja"));
    const QString warnings = warnings_after(QStringLiteral("Profile delete"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// The shared surfaces carry the geometry and behaviour the pages rely on, and
// the search bar clears its text and returns focus to the field.
void QmlLoadTest::shared_components_load() {
    QQuickWindow window;
    window.resize(960, 640);

    auto create = [this, &window](const QString& component_name,
                                  QString& error) -> std::unique_ptr<QObject> {
        const QUrl url(
            QStringLiteral("qrc:/qt/qml/Niratan/src/views/components/%1.qml").arg(component_name));
        QQmlComponent component(&engine_, url);
        if (component.isError()) {
            error = component_name + QStringLiteral(": ") + error_text(component);
            return {};
        }
        std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
        if (!object) {
            error = component_name + QStringLiteral(": ") + error_text(component);
            return {};
        }
        auto* item = qobject_cast<QQuickItem*>(object.get());
        if (item == nullptr) {
            error = component_name + QStringLiteral(" is not an Item");
            return {};
        }
        item->setParentItem(window.contentItem());
        component.completeCreate();
        return object;
    };

    QString error;
    std::unique_ptr<QObject> surface = create(QStringLiteral("GlassSurface"), error);
    QVERIFY2(surface != nullptr, qPrintable(error));
    auto* surface_item = qobject_cast<QQuickItem*>(surface.get());
    QVERIFY2(surface_item != nullptr, "GlassSurface is not an Item");
    surface_item->setWidth(240);
    surface_item->setHeight(120);
    QCOMPARE(surface_item->property("cornerRadius").toInt(), 18);
    QCOMPARE(surface_item->property("borderWidth").toInt(), 1);

    std::unique_ptr<QObject> capsule = create(QStringLiteral("GlassCapsule"), error);
    QVERIFY2(capsule != nullptr, qPrintable(error));
    auto* capsule_item = qobject_cast<QQuickItem*>(capsule.get());
    QVERIFY2(capsule_item != nullptr, "GlassCapsule is not an Item");
    capsule_item->setWidth(240);
    capsule_item->setHeight(44);
    QCOMPARE(capsule_item->property("radius").toReal(), 22.0);
    QCOMPARE(capsule_item->property("borderWidth").toInt(), 1);

    std::unique_ptr<QObject> icon_button = create(QStringLiteral("IconButton"), error);
    QVERIFY2(icon_button != nullptr, qPrintable(error));
    auto* icon_button_item = qobject_cast<QQuickItem*>(icon_button.get());
    QVERIFY2(icon_button_item != nullptr, "IconButton is not an Item");
    icon_button_item->setProperty("icon", QStringLiteral("xmark.circle.fill"));
    QCOMPARE(icon_button_item->property("diameter").toReal(), 38.0);
    QCOMPARE(icon_button_item->implicitWidth(), 38.0);
    QCOMPARE(icon_button_item->implicitHeight(), 38.0);
    icon_button_item->setProperty("diameter", 44);
    QCOMPARE(icon_button_item->implicitWidth(), 44.0);
    QCOMPARE(icon_button_item->implicitHeight(), 44.0);

    std::unique_ptr<QObject> search_bar = create(QStringLiteral("SearchBar"), error);
    QVERIFY2(search_bar != nullptr, qPrintable(error));
    auto* search_bar_item = qobject_cast<QQuickItem*>(search_bar.get());
    QVERIFY2(search_bar_item != nullptr, "SearchBar is not an Item");
    search_bar_item->setWidth(620);
    search_bar_item->setHeight(48);

    QQuickItem* clear = search_bar_item->findChild<QQuickItem*>(QStringLiteral("clearButton"));
    QVERIFY2(clear != nullptr, "SearchBar has no clear control");
    QQuickItem* field = search_bar_item->findChild<QQuickItem*>(QStringLiteral("field"));
    QVERIFY2(field != nullptr, "SearchBar has no field");
    QVERIFY(field->property("placeholderText").toString().isEmpty());

    QCOMPARE(search_bar_item->property("text").toString(), QString());
    QVERIFY(!clear->isVisible());

    search_bar_item->setProperty("text", QStringLiteral("星"));
    QVERIFY(clear->isVisible());

    QVERIFY(QMetaObject::invokeMethod(clear, "clicked"));
    QCOMPARE(search_bar_item->property("text").toString(), QString());
    QVERIFY(field->hasFocus());

    const QString warnings = warnings_after(QStringLiteral("shared components"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// System Default comes first, then the sorted families; a named family is
// stored as is and System Default as the empty string. An unavailable stored
// name shows System Default and stays stored until the user chooses.
void QmlLoadTest::inspector_font_picker_stores_the_chosen_family() {
    QQmlComponent component(&engine_);
    component.setData(R"(
import QtQuick
import Niratan

Window {
    width: 480
    height: 640
    visible: true

    property alias fake: fake

    QtObject {
        id: fake

        property var videoSettings: ({ videoSubtitleFontFamily: "Niratan Missing Family" })
        property var writes: []

        function changeVideoSetting(key, value) {
            writes = writes.concat([[key, value]])
            const next = Object.assign({}, videoSettings)
            next[key] = value
            videoSettings = next
        }

        function resetSubtitleAppearance() {}
    }

    VideoInspectorSubtitleAppearance {
        width: parent.width
        engine: fake
    }
}
)",
                      QUrl(QStringLiteral("qrc:/inspector_font_fixture.qml")));
    std::unique_ptr<QObject> object(component.create(engine_.rootContext()));
    QVERIFY2(object != nullptr, qPrintable(error_text(component)));
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto* fake = qvariant_cast<QObject*>(window->property("fake"));
    QVERIFY(fake != nullptr);
    const auto writes = [fake] { return fake->property("writes").toList(); };
    const auto stored = [fake] {
        return fake->property("videoSettings")
            .toMap()
            .value(QStringLiteral("videoSubtitleFontFamily"));
    };

    QQuickItem* picker = window->findChild<QQuickItem*>(QStringLiteral("inspectorFontFamily"));
    QVERIFY(picker != nullptr);
    QVERIFY(picker->property("largeList").toBool());
    auto* menu = qvariant_cast<QObject*>(picker->property("menu"));
    auto* popup = qvariant_cast<QObject*>(picker->property("listMenu"));
    QVERIFY(menu != nullptr && popup != nullptr);
    auto* list = qvariant_cast<QObject*>(popup->property("listView"));
    QVERIFY(list != nullptr);
    QCOMPARE(menu->property("count").toInt(), 0);
    QCOMPARE(list->property("count").toInt(), 0);

    const QStringList model = picker->property("model").toStringList();
    QVERIFY(model.size() >= 2);
    QCOMPARE(model.first(), QStringLiteral("System Default"));
    QCOMPARE(picker->property("currentIndex").toInt(), 0);
    const auto open = [&] {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          picker->mapToScene(picker->boundingRect().center()).toPoint());
        QTRY_VERIFY(popup->property("opened").toBool());
    };

    open();
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!popup->property("visible").toBool());
    QTest::qWait(20);
    QCOMPARE(writes().size(), 0);
    QCOMPARE(stored().toString(), QStringLiteral("Niratan Missing Family"));

    open();
    QCOMPARE(list->property("currentIndex").toInt(), 0);
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(writes().size(), 1);
    QCOMPARE(writes().at(0).toList(),
             QVariantList({QStringLiteral("videoSubtitleFontFamily"), model.at(1)}));
    QTRY_COMPARE(picker->property("currentIndex").toInt(), 1);
    QTRY_VERIFY(!popup->property("visible").toBool());

    open();
    QCOMPARE(list->property("currentIndex").toInt(), 1);
    QQuickItem* first = nullptr;
    QVERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, first),
                                      Q_ARG(int, 0)));
    QVERIFY(first != nullptr);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      first->mapToScene(first->boundingRect().center()).toPoint());
    QTRY_COMPARE(writes().size(), 2);
    QCOMPARE(writes().at(1).toList(),
             QVariantList({QStringLiteral("videoSubtitleFontFamily"), QString()}));
    QTRY_COMPARE(picker->property("currentIndex").toInt(), 0);
}

// The kept Appearance form shows the active profile's current reader settings
// each time it appears, whether Settings is re-entered or Appearance is
// selected again inside Settings.
void QmlLoadTest::kept_appearance_form_rereads_the_active_profile() {
    QQmlComponent component(&engine_);
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    std::unique_ptr<QObject> object(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 4}}));
    QVERIFY2(object != nullptr, qPrintable(error_text(component)));
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    QVERIFY(window);
    window->resize(960, 640);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QQuickItem* appearance = window->findChild<QQuickItem*>(QStringLiteral("settings-appearance"));
    QTRY_VERIFY(appearance);
    auto* model = qvariant_cast<QObject*>(appearance->property("settingsModel"));
    QVERIFY(model);

    const auto write_font_size = [](int size) {
        auto store = niratan::settings::SettingsStore::create();
        if (!store) {
            return false;
        }
        auto reader = store->active_reader().settings;
        reader.font_size = size;
        return store->save_active_reader(reader) == niratan::settings::StoreError::none;
    };
    const int original = model->property("fontSize").toInt();
    const int changed = original == 30 ? 31 : 30;

    window->setProperty("sectionIndex", 1);
    QVERIFY(write_font_size(changed));
    window->setProperty("sectionIndex", 4);
    QTRY_VERIFY(appearance->isVisible());
    QCOMPARE(model->property("fontSize").toInt(), changed);

    QQuickItem* row = nullptr;
    for (QQuickItem* item : visual_items(window->contentItem())) {
        if (item->objectName() == QStringLiteral("settingsRow-profiles")) {
            row = item;
        }
    }
    QVERIFY(row);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      row->mapToScene(row->boundingRect().center()).toPoint());
    QTRY_VERIFY(!appearance->isVisible());
    QVERIFY(write_font_size(original));
    QTest::keyClick(window, Qt::Key_Down);
    QTRY_VERIFY(appearance->isVisible());
    QCOMPARE(model->property("fontSize").toInt(), original);
}

void QmlLoadTest::an_imported_font_becomes_the_reading_font() {
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QString path = files.filePath(QStringLiteral("明朝 100% #2.ttf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write("font") == 4);
    file.close();

    QQuickWindow window;
    QQmlComponent component(&engine_);
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("AppearanceSettings"));
    std::unique_ptr<QObject> form(component.create());
    QVERIFY2(form != nullptr, qPrintable(error_text(component)));
    qobject_cast<QQuickItem*>(form.get())->setParentItem(window.contentItem());
    auto* dialog = form->findChild<QObject*>(QStringLiteral("appearanceFontDialog"));
    QVERIFY(dialog);
    const auto stored = [] {
        return niratan::settings::SettingsStore::create()->active_reader().settings.selected_font;
    };
    const auto import_file = [&](const QString& source) {
        QVERIFY(dialog->setProperty("selectedFile", QUrl::fromLocalFile(source)));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
    };
    import_file(path);
    QCOMPARE(QString::fromStdString(stored()), QStringLiteral("明朝 100% #2"));
    // A failed import keeps the font.
    import_file(files.filePath(QStringLiteral("missing.ttf")));
    QCOMPARE(QString::fromStdString(stored()), QStringLiteral("明朝 100% #2"));
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();

    // Keep profile, cache, settings and temp paths out of the user's home.
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    QmlLoadTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_qml_load.moc"
