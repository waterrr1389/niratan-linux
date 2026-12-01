// SPDX-License-Identifier: GPL-3.0-or-later
//
// DictionaryView.swift: RecommendedDictionarySelectionSheet,
// DictionaryBehaviorSettingsSections and CollapsedDictionariesSheet.

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>

#include "../viewmodels/data_root.h"
#include "services/dictionary/dictionary_store.h"
#include "services/storage/app_paths.h"
#include "viewmodels/settings/settings_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "yomitan_fixture.h"

namespace {

QQuickItem* item_named(QQuickItem* root, const QString& name) {
    if (root->objectName() == name) {
        return root;
    }
    for (auto* child : root->childItems()) {
        if (auto* result = item_named(child, name)) {
            return result;
        }
    }
    return nullptr;
}

void click(QQuickWindow* window, QQuickItem* item) {
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
}

void reveal(QQuickItem* page, QQuickItem* item) {
    auto* flick = page->property("flickable").value<QQuickItem*>();
    QVERIFY(flick);
    const qreal delta = item->mapToItem(flick, QPointF()).y() - flick->height() / 2;
    const qreal top = flick->property("originY").toReal();
    const qreal bottom = top + flick->property("contentHeight").toReal() - flick->height();
    flick->setProperty(
        "contentY", qBound(top, flick->property("contentY").toReal() + delta, qMax(top, bottom)));
}

std::unique_ptr<QObject> open_settings(QQmlComponent& component) {
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    return std::unique_ptr<QObject>(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 3}}));
}

}  // namespace

class DictionaryManagementTest : public QObject {
    Q_OBJECT

   private slots:
    void recommended_selection_starts_selected_and_can_be_cleared() {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = open_settings(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* content = window->contentItem();
        auto* rail = item_named(content, QStringLiteral("settingsRow-dictionaries"));
        QVERIFY(rail);
        click(window, rail);
        QQuickItem* open = nullptr;
        QTRY_VERIFY((open = item_named(content, QStringLiteral("recommendedDictionariesButton"))));
        QTRY_VERIFY(open->isEnabled());
        click(window, open);
        QQuickItem* download = nullptr;
        QTRY_VERIFY(
            (download = item_named(content, QStringLiteral("downloadRecommendedDictionaries"))));
        auto* row = item_named(content, QStringLiteral("recommendedDictionaryRow"));
        QVERIFY(row);
        QVERIFY(!row->property("recommendationId").toString().isEmpty());
        auto* toggle = item_named(row, QStringLiteral("toggleRecommendedDictionary"));
        QVERIFY(toggle);
        QVERIFY(toggle->property("checked").toBool());
        QVERIFY(download->isEnabled());
        auto* select = item_named(content, QStringLiteral("selectAllRecommended"));
        QVERIFY(select);
        click(window, select);
        QTRY_VERIFY(!download->isEnabled());
        click(window, select);
        QTRY_VERIFY(download->isEnabled());
    }

    void collapse_and_pitch_controls_write_the_current_profile() {
        using namespace niratan::test;
        TempDataRoot data;
        QVERIFY(data.isValid());
        const auto archive = std::filesystem::path(data.path().toStdString()) / "probe.zip";
        write_stored_zip(archive,
                         {{"index.json", minimal_index(QStringLiteral("Probe"))},
                          {"term_bank_1.json", minimal_term_bank()}});
        QVERIFY(niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
                    .import_zip(archive)
                    .ok);
        niratan::viewmodels::SettingsViewModel prefs;
        prefs.setCollapseMode(QStringLiteral("Custom"));
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = open_settings(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* content = window->contentItem();
        auto* rail = item_named(content, QStringLiteral("settingsRow-dictionaries"));
        QVERIFY(rail);
        click(window, rail);
        QQuickItem* page = nullptr;
        QTRY_VERIFY((page = item_named(content, QStringLiteral("settings-dictionaries"))));
        auto* hidden_updates = item_named(page, QStringLiteral("dictionaryUpdatesCard"));
        QVERIFY(hidden_updates);
        QVERIFY(!hidden_updates->isVisible());
        auto* first = item_named(page, QStringLiteral("expandFirstDictionarySwitch"));
        auto* configure = item_named(page, QStringLiteral("configureCollapsedDictionaries"));
        auto* pitch = item_named(page, QStringLiteral("pitchDedupeSwitch"));
        QVERIFY(first);
        QVERIFY(configure);
        QVERIFY(pitch);
        auto* mode = item_named(page, QStringLiteral("dictionaryCollapseModePicker"));
        QVERIFY(mode);
        QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 0)));
        QTRY_VERIFY(!first->isVisible());
        QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 2)));
        QTRY_VERIFY_WITH_TIMEOUT(first->isVisible(), 1000);
        reveal(page, first);
        QVERIFY(first->isVisible());
        click(window, first);
        QTRY_VERIFY(first->property("checked").toBool());
        reveal(page, pitch);
        click(window, pitch);
        QTRY_VERIFY(pitch->property("checked").toBool());
        prefs.reload();
        QVERIFY(prefs.expandFirstDictionary());
        QVERIFY(prefs.deduplicatePitchAccents());
        reveal(page, configure);
        QVERIFY(configure->isVisible());
        click(window, configure);
        QQuickItem* row = nullptr;
        QTRY_VERIFY((row = item_named(content, QStringLiteral("collapsedDictionaryRow"))));
        QCOMPARE(row->property("dictionaryTitle").toString(), QStringLiteral("Probe"));
        QVERIFY(!row->property("collapsed").toBool());
        click(window, row);
        QQuickItem* toggled = nullptr;
        QTRY_VERIFY((toggled = item_named(content, QStringLiteral("collapsedDictionaryRow"))));
        QTRY_VERIFY(toggled->property("collapsed").toBool());
    }

    void updates_card_and_check_flow_follow_the_catalog() {
        using namespace niratan::test;
        TempDataRoot data;
        QVERIFY(data.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QByteArray remote_index;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            while (auto* socket = server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                    const QByteArray request =
                        socket->property("request").toByteArray() + socket->readAll();
                    if (!request.contains("\r\n\r\n")) {
                        socket->setProperty("request", request);
                        return;
                    }
                    socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                                  QByteArray::number(remote_index.size()) + "\r\n\r\n" +
                                  remote_index);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        const QByteArray base = "http://127.0.0.1:" + QByteArray::number(server.serverPort());
        const auto archive = std::filesystem::path(data.path().toStdString()) / "probe.zip";
        write_stored_zip(archive,
                         {{"index.json", minimal_index(QStringLiteral("Probe"))},
                          {"term_bank_1.json", minimal_term_bank()}});
        QVERIFY(niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
                    .import_zip(archive)
                    .ok);
        const auto index = [&](const QString& revision) {
            return QJsonDocument(QJsonObject{{"title", "Probe"},
                                             {"revision", revision},
                                             {"format", 3},
                                             {"isUpdatable", false},
                                             {"indexUrl", QString::fromLatin1(base) + "/index"},
                                             {"downloadUrl", ""}})
                .toJson(QJsonDocument::Compact);
        };
        remote_index = index(QStringLiteral("1"));
        QFile file(QString::fromStdString(
            (niratan::storage::dictionaries_root() / "Term/Probe/index.json").string()));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(remote_index), remote_index.size());
        file.close();
        QQmlEngine engine;
        QQmlComponent component(&engine);
        const auto object = open_settings(component);
        QVERIFY2(object, qPrintable(component.errorString()));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto* content = window->contentItem();
        auto* rail = item_named(content, QStringLiteral("settingsRow-dictionaries"));
        QVERIFY(rail);
        click(window, rail);
        QQuickItem* page = nullptr;
        QTRY_VERIFY((page = item_named(content, QStringLiteral("settings-dictionaries"))));
        QQuickItem* card = nullptr;
        QTRY_VERIFY((card = item_named(page, QStringLiteral("dictionaryUpdatesCard"))));
        QTRY_VERIFY_WITH_TIMEOUT(card->isVisible(), 1000);
        // The card turns visible once the library loads, and its column only
        // places it on its next polish; until then it lies at the top, where
        // a click on its button lands on another row.
        QTRY_VERIFY(card->y() > 0);
        QQuickItem* check = item_named(page, QStringLiteral("checkDictionaryUpdates"));
        QVERIFY(check);
        QVERIFY(check->isEnabled());
        click(window, check);
        QObject* no_updates = page->findChild<QObject*>(QStringLiteral("noDictionaryUpdatesAlert"));
        QVERIFY(no_updates);
        QTRY_VERIFY(no_updates->property("visible").toBool());
        no_updates->setProperty("visible", false);
        remote_index = index(QStringLiteral("2"));
        QTRY_VERIFY(check->isEnabled());
        click(window, check);
        QObject* dialog = page->findChild<QObject*>(QStringLiteral("dictionaryUpdatesDialog"));
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->property("visible").toBool());
        QQuickItem* candidate = nullptr;
        QTRY_VERIFY((candidate = item_named(content, QStringLiteral("updateCandidateRow"))));
        QCOMPARE(candidate->property("candidateTitle").toString(), QStringLiteral("Probe"));
        QCOMPARE(candidate->property("candidateRevision").toString(), QStringLiteral("1"));
        QQuickItem* update = item_named(content, QStringLiteral("updateSelectedDictionaries"));
        QVERIFY(update);
        QVERIFY(update->isEnabled());
        QQuickItem* all = item_named(content, QStringLiteral("selectAllUpdateCandidates"));
        QVERIFY(all);
        click(window, all);
        QTRY_VERIFY(!update->isEnabled());
        click(window, all);
        QTRY_VERIFY(update->isEnabled());
    }
};

int main(int argc, char* argv[]) {
    niratan::test::TempDataRoot root;
    if (!root.isValid()) {
        return 1;
    }
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    DictionaryManagementTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dictionary_management.moc"
