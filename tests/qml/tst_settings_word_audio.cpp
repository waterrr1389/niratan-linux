// SPDX-License-Identifier: GPL-3.0-or-later
//
// AudioView.swift: Add Source and the row's enable toggle.

#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QUrl>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <memory>

#include "../viewmodels/data_root.h"
#include "services/settings/global_settings.h"
#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

namespace {

QQuickItem* visual_item(QQuickItem* item, const QString& name, const QString& url = {}) {
    if (item->objectName() == name &&
        (url.isEmpty() || item->property("sourceUrl").toString() == url)) {
        return item;
    }
    for (auto* child : item->childItems()) {
        if (auto* found = visual_item(child, name, url)) {
            return found;
        }
    }
    return nullptr;
}

QPoint center(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

void click(QQuickWindow* window, QQuickItem* item) {
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(item));
}

std::unique_ptr<QObject> settings_window(QQmlComponent& component) {
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    return std::unique_ptr<QObject>(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 3}}));
}

void select_word_audio(QQuickWindow* window) {
    auto* row = visual_item(window->contentItem(), QStringLiteral("settingsRow-wordAudio"));
    QVERIFY(row);
    click(window, row);
}

}  // namespace

class SettingsWordAudioTest : public QObject {
    Q_OBJECT

   private slots:
    void adds_a_trimmed_source_and_toggles_its_row() {
        niratan::test::TempDataRoot root;
        QVERIFY(root.isValid());
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = settings_window(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        window->resize(1100, 760);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* content = window->contentItem();
        select_word_audio(window);
        QTRY_VERIFY(visual_item(content, QStringLiteral("settings-wordAudio")));
        auto* name = visual_item(content, QStringLiteral("audioSourceName"));
        auto* url = visual_item(content, QStringLiteral("audioSourceUrl"));
        auto* add = visual_item(content, QStringLiteral("addAudioSource"));
        QVERIFY(name);
        QVERIFY(url);
        QVERIFY(add);
        QVERIFY(!add->isEnabled());
        QVERIFY(name->setProperty("text", QStringLiteral("  Studio  ")));
        QVERIFY(!add->isEnabled());
        QVERIFY(url->setProperty("text", QStringLiteral("  studio/template  ")));
        QTRY_VERIFY_WITH_TIMEOUT(add->isEnabled(), 1000);
        click(window, add);
        QTRY_COMPARE(name->property("text").toString(), QString());
        QCOMPARE(url->property("text").toString(), QString());
        auto* row = visual_item(content, QStringLiteral("audioSourceRow"),
                                QStringLiteral("studio/template"));
        QVERIFY(row);
        auto* toggle = visual_item(row, QStringLiteral("audioSourceEnabledSwitch"));
        QVERIFY(toggle);
        QVERIFY(toggle->property("checked").toBool());
        click(window, toggle);
        QTRY_COMPARE(niratan::settings::GlobalSettings::at_data_root().audio_settings().sources,
                     (std::vector<niratan::dictionary::AudioSource>{
                         niratan::dictionary::default_audio_source(),
                         {"Studio", "studio/template", false, false}}));
        auto* custom = visual_item(content, QStringLiteral("audioSourceRow"),
                                   QStringLiteral("studio/template"));
        QVERIFY(custom);
        auto* nameLabel = visual_item(custom, QStringLiteral("audioSourceNameLabel"));
        auto* urlLabel = visual_item(custom, QStringLiteral("audioSourceUrlLabel"));
        QVERIFY(nameLabel);
        QCOMPARE(nameLabel->property("text").toString(), QStringLiteral("Studio"));
        QVERIFY(urlLabel);
        QVERIFY(urlLabel->isVisible());
        QCOMPARE(urlLabel->property("text").toString(), QStringLiteral("studio/template"));
        auto* defaultRow =
            visual_item(content, QStringLiteral("audioSourceRow"),
                        QString::fromStdString(niratan::dictionary::default_audio_source().url));
        QVERIFY(defaultRow);
        auto* defaultUrl = visual_item(defaultRow, QStringLiteral("audioSourceUrlLabel"));
        QVERIFY(defaultUrl == nullptr || !defaultUrl->isVisible());
        // The toggle rebuilt the rows; the Column places them on its next
        // polish, so until then both rows lie at the top and a click on one
        // lands on the other.
        QTRY_VERIFY(custom->y() > defaultRow->y());
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, center(defaultRow));
        QVERIFY(!visual_item(content, QStringLiteral("deleteAudioSourceAction")));
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, center(custom));
        QQuickItem* deleteAction = nullptr;
        QTRY_VERIFY(
            (deleteAction = visual_item(content, QStringLiteral("deleteAudioSourceAction"))));
        QVERIFY(deleteAction->isVisible());
        click(window, deleteAction);
        QTRY_VERIFY(!visual_item(content, QStringLiteral("audioSourceRow"),
                                 QStringLiteral("studio/template")));
        QCOMPARE(niratan::settings::GlobalSettings::at_data_root().audio_settings().sources,
                 (std::vector<niratan::dictionary::AudioSource>{
                     niratan::dictionary::default_audio_source()}));
    }

    void drags_a_source_below_another_row() {
        niratan::test::TempDataRoot root;
        QVERIFY(root.isValid());
        using namespace niratan::dictionary;
        using namespace niratan::settings;
        auto store = GlobalSettings::at_data_root();
        const AudioSource first{"One", "one"};
        const AudioSource second{"Two", "two"};
        QCOMPARE(store.save_audio_sources({first, second}), StoreError::none);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = settings_window(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        window->resize(1100, 760);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        select_word_audio(window);
        auto* content = window->contentItem();
        QTRY_VERIFY(visual_item(content, QStringLiteral("settings-wordAudio")));
        auto* source =
            visual_item(content, QStringLiteral("audioSourceRow"), QStringLiteral("one"));
        auto* target =
            visual_item(content, QStringLiteral("audioSourceRow"), QStringLiteral("two"));
        QVERIFY(source);
        QVERIFY(target);
        auto* handle = visual_item(source, QStringLiteral("audioSourceReorderHandle"));
        QVERIFY(handle);
        const auto from = center(handle);
        const QPoint to(from.x(), center(target).y());
        QTest::mouseMove(window, from);
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
        for (int index = 1; index <= 12; ++index)
            QTest::mouseMove(window, from + (to - from) * index / 12);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
        QTRY_COMPARE(store.audio_settings().sources, (std::vector<AudioSource>{second, first}));
    }

    void local_toggle_controls_the_reader_server() {
        niratan::test::TempDataRoot root;
        QVERIFY(root.isValid());
        auto store = niratan::settings::GlobalSettings::at_data_root();
        auto* reader = niratan::viewmodels::ReaderViewModel::instance();
        QVERIFY(!reader->localAudioEnabled());
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = settings_window(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        window->resize(1100, 760);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        select_word_audio(window);
        auto* content = window->contentItem();
        QQuickItem* detail = nullptr;
        QTRY_VERIFY((detail = visual_item(content, QStringLiteral("settings-wordAudio"))));
        auto* toggle = visual_item(content, QStringLiteral("enableLocalAudioSwitch"));
        auto* import = visual_item(content, QStringLiteral("importAudioDatabase"));
        auto* remove = visual_item(content, QStringLiteral("deleteAudioDatabase"));
        QVERIFY(toggle);
        QVERIFY(import);
        QVERIFY(remove);
        QVERIFY(!import->isVisible());
        const QPoint position = center(toggle);
        QVERIFY(QRect(QPoint(), window->size()).contains(position));
        click(window, toggle);
        QTRY_VERIFY_WITH_TIMEOUT(reader->localAudioEnabled(), 1000);
        QVERIFY(reader->media_port() != 0);
        QVERIFY(store.audio_settings().enable_local_audio);
        QVERIFY(!store.audio_settings().sources.empty());
        QCOMPARE(store.audio_settings().sources.front(), niratan::dictionary::local_audio_source());
        auto* localRow =
            visual_item(content, QStringLiteral("audioSourceRow"),
                        QString::fromStdString(niratan::dictionary::local_audio_source().url));
        QVERIFY(localRow);
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, center(localRow));
        QVERIFY(!visual_item(content, QStringLiteral("deleteAudioSourceAction")));
        auto* localUrl = visual_item(localRow, QStringLiteral("audioSourceUrlLabel"));
        QVERIFY(localUrl == nullptr || !localUrl->isVisible());
        QVERIFY(import->isVisible());
        QVERIFY(!remove->isVisible());
        QObject* audioModel = detail->property("settings").value<QObject*>();
        QVERIFY(audioModel);
        const QString fixture = root.path() + QStringLiteral("/import.db");
        QFile db(fixture);
        QVERIFY(db.open(QIODevice::WriteOnly));
        QCOMPARE(db.write("db"), qint64(2));
        db.close();
        QVERIFY(QMetaObject::invokeMethod(audioModel, "importAudioDatabase",
                                          Q_ARG(QUrl, QUrl::fromLocalFile(fixture))));
        QTRY_VERIFY(remove->isVisible());
        QVERIFY2(
            remove->property("text").toString().startsWith(QStringLiteral("Delete android.db (")),
            qPrintable(remove->property("text").toString()));
        click(window, toggle);
        QTRY_VERIFY(!reader->localAudioEnabled());
        QCOMPARE(reader->media_port(), 0);
        QVERIFY(!store.audio_settings().enable_local_audio);
        for (const auto& source : store.audio_settings().sources)
            QVERIFY(source.url != niratan::dictionary::local_audio_source().url);
        QVERIFY(
            !visual_item(content, QStringLiteral("audioSourceRow"),
                         QString::fromStdString(niratan::dictionary::local_audio_source().url)));
        QVERIFY(!import->isVisible());
    }

    void playback_controls_reflect_and_write_the_stored_values() {
        niratan::test::TempDataRoot root;
        QVERIFY(root.isValid());
        auto store = niratan::settings::GlobalSettings::at_data_root();
        QCOMPARE(store.save_audio_autoplay(true), niratan::settings::StoreError::none);
        QCOMPARE(store.save_audio_playback_mode("duck"), niratan::settings::StoreError::none);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = settings_window(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        window->resize(1100, 760);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        select_word_audio(window);
        auto* content = window->contentItem();
        QTRY_VERIFY(visual_item(content, QStringLiteral("settings-wordAudio")));
        auto* picker = visual_item(content, QStringLiteral("audioPlaybackModePicker"));
        auto* autoplay = visual_item(content, QStringLiteral("audioAutoplaySwitch"));
        QVERIFY(picker);
        QVERIFY(autoplay);
        QCOMPARE(picker->property("model").toStringList(),
                 (QStringList{QStringLiteral("Interrupt"), QStringLiteral("Lower Volume"),
                              QStringLiteral("Keep Volume")}));
        QCOMPARE(picker->property("currentIndex").toInt(), 1);
        QVERIFY(autoplay->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 2)));
        QTRY_COMPARE(store.audio_settings().playback_mode, std::string("mix"));
        click(window, autoplay);
        QTRY_VERIFY(!store.audio_settings().autoplay);
    }
};

int main(int argc, char* argv[]) {
    niratan::test::TempDataRoot root;
    if (!root.isValid())
        return 1;
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    niratan::viewmodels::ReaderViewModel::instance(0);
    SettingsWordAudioTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settings_word_audio.moc"
