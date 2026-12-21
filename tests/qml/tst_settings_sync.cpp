// SPDX-License-Identifier: GPL-3.0-or-later

#include "../viewmodels/data_root.h"
#include "services/storage/app_paths.h"
#include "services/sync/oauth_credentials.h"
#include "../support/qml_test_app.h"

#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QPointer>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>

namespace {

QStringList warnings;
QtMessageHandler previous_handler = nullptr;

void collect_qml_messages(QtMsgType type, const QMessageLogContext& context,
                          const QString& message) {
    if ((type == QtWarningMsg || type == QtCriticalMsg) &&
        (QString::fromUtf8(context.category).startsWith("qml") || message.contains(".qml"))) {
        warnings.append(message);
    }
    if (previous_handler) {
        previous_handler(type, context, message);
    }
}

QString take_warnings() {
    QCoreApplication::processEvents();
    const auto report = warnings.join('\n');
    warnings.clear();
    return report;
}

}  // namespace

class SettingsSyncTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase() {
        QVERIFY(root_.isValid());
        qunsetenv("NIRATAN_GDRIVE_CLIENT_ID");
        previous_handler = qInstallMessageHandler(collect_qml_messages);
        const auto root = niratan::storage::data_root();
        QVERIFY(niratan::sync::CredentialsStore(root / "sync/credentials.json")
                    .save({"access", "refresh", "123-fixture.apps.googleusercontent.com", {}}));
        QFile settings(QString::fromStdString((root / "settings.json").string()));
        QVERIFY(settings.open(QIODevice::WriteOnly));
        const QByteArray data =
            "{\"googleClientId\":\"123-fixture.apps.googleusercontent.com\",\"enableSync\":true,"
            "\"enableStatistics\":true,\"enableSasayaki\":true,\"enableAutoSync\":true,"
            "\"statisticsEnableSync\":true,\"sasayakiEnableSync\":true}";
        QCOMPARE(settings.write(data), data.size());
    }

    void cleanupTestCase() { qInstallMessageHandler(previous_handler); }

    void init() { QVERIFY(show_page("SyncSettings")); }

    void cleanup() {
        window_.reset();
        const auto report = take_warnings();
        QVERIFY2(report.isEmpty(), qPrintable(report));
    }

    // Sync follows Move, as an item in Auto mode and an Import/Export submenu in
    // Manual mode; reopening keeps it intact.
    void book_menu_sync_entry() {
        auto* sync = engine_.singletonInstance<QObject*>("Niratan", "SyncSettingsViewModel");
        QVERIFY(sync);
        QCOMPARE(sync->property("provider").toString(), QStringLiteral("ttu"));
        QQmlComponent component(&engine_);
        component.setData("import Niratan\nLibraryDialogs { model: LibraryViewModel {} }",
                          QUrl(QStringLiteral("qrc:/book_menu_test.qml")));
        QTRY_VERIFY(!component.isLoading());
        std::unique_ptr<QObject> dialogs(component.create());
        QVERIFY2(dialogs, qPrintable(component.errorString()));
        qobject_cast<QQuickItem*>(dialogs.get())->setParentItem(window_->contentItem());
        auto* menu = dialogs->findChild<QObject*>("bookMenu");
        QVERIFY(menu);
        const auto row_at = [menu](int index) {
            QQuickItem* row = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", qReturnArg(row), index);
            return row;
        };
        const auto open = [&] {
            QVERIFY(QMetaObject::invokeMethod(dialogs.get(), "showBookMenu",
                                              QVariant(QStringLiteral("book")),
                                              QVariant(QStringLiteral("Title"))));
            QTRY_VERIFY(menu->property("opened").toBool());
        };
        QSignalSpy words(dialogs.get(), SIGNAL(wordsRequested(QString)));
        open();
        QVERIFY(QMetaObject::invokeMethod(dialogs->findChild<QObject*>("bookWordsItem"), "click"));
        QCOMPARE(words.value(0).value(0).toString(), QStringLiteral("Title"));
        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        for (const auto& mode :
             {QStringLiteral("Auto"), QStringLiteral("Manual"), QStringLiteral("Manual"),
              QStringLiteral("Auto"), QStringLiteral("Auto")}) {
            QVERIFY(sync->setProperty("syncMode", mode));
            open();
            QCOMPARE(menu->property("count").toInt(), 6);
            auto* row = row_at(1);
            QVERIFY(row);
            QCOMPARE(row->property("text").toString(), QStringLiteral("Sync"));
            auto* sub = row->property("subMenu").value<QObject*>();
            QCOMPARE(sub != nullptr, mode == QStringLiteral("Manual"));
            if (sub) {
                QCOMPARE(sub->property("count").toInt(), 2);
            }
            QVERIFY(QMetaObject::invokeMethod(menu, "close"));
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        // Reopening the menu, as for another book, keeps the Sync row live:
        // the pointer passing down from Move highlights it, and Down from
        // Move selects it and then the next action.
        const auto hover = [&](QQuickItem* row) {
            QTest::mouseMove(
                window_.get(),
                row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
            QTRY_VERIFY(row->property("hovered").toBool());
        };
        const auto key_down = [&] {
            QTest::keyClick(window_.get(), Qt::Key_Down);
            return row_at(menu->property("currentIndex").toInt());
        };
        for (const auto& mode : {QStringLiteral("Auto"), QStringLiteral("Auto"),
                                 QStringLiteral("Manual"), QStringLiteral("Auto")}) {
            QVERIFY(sync->setProperty("syncMode", mode));
            open();
            auto* move = row_at(0);
            auto* row = row_at(1);
            auto* next = row_at(2);
            QVERIFY(move && row && next);
            QVERIFY(row->y() > move->y() && next->y() > row->y());
            hover(move);
            hover(row);
            QVERIFY2(row->property("hovered").toBool(), qPrintable(mode));
            hover(next);
            QVERIFY(next->property("hovered").toBool());
            menu->setProperty("currentIndex", 0);
            QCOMPARE(key_down(), row);
            // The next enabled action after Sync.
            QQuickItem* after = nullptr;
            for (int i = 2; i < menu->property("count").toInt() && !after; ++i) {
                auto* candidate = row_at(i);
                if (candidate && candidate->property("enabled").toBool()) {
                    after = candidate;
                }
            }
            QVERIFY(after);
            QCOMPARE(key_down(), after);
            QVERIFY(QMetaObject::invokeMethod(menu, "close"));
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        // Reopening for another book while the Manual submenu is open closes
        // that submenu and shows the new entry.
        // A pointer resting on a row would take the selection from the keys.
        QTest::mouseMove(window_.get(), QPoint(window_->width() - 1, window_->height() - 1));
        QVERIFY(sync->setProperty("syncMode", QStringLiteral("Manual")));
        open();
        menu->setProperty("currentIndex", 0);
        QVERIFY(key_down());
        QPointer<QObject> previous = row_at(1)->property("subMenu").value<QObject*>();
        QVERIFY(previous);
        QTest::keyClick(window_.get(), Qt::Key_Right);
        QTRY_VERIFY(previous->property("visible").toBool());
        QVERIFY(sync->setProperty("syncMode", QStringLiteral("Auto")));
        QVERIFY(QMetaObject::invokeMethod(dialogs.get(), "showBookMenu",
                                          QVariant(QStringLiteral("other")),
                                          QVariant(QStringLiteral("Other"))));
        QTRY_VERIFY(previous.isNull() || !previous->property("visible").toBool());
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(row_at(1));
        QCOMPARE(row_at(1)->property("text").toString(), QStringLiteral("Sync"));
        QVERIFY(row_at(1)->property("subMenu").value<QObject*>() == nullptr);
        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        QVERIFY(sync->setProperty("enabled", false));
        open();
        QCOMPARE(menu->property("count").toInt(), 5);
        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
        QVERIFY(sync->setProperty("enabled", true));
    }

   private:
    bool show_page(const char* module) {
        window_ = std::make_unique<QQuickWindow>();
        window_->resize(960, 640);
        QQmlComponent component(&engine_);
        component.loadFromModule("Niratan", module);
        for (int waited = 0; waited < 200 && component.isLoading(); waited += 10) {
            QTest::qWait(10);
        }
        if (component.isLoading()) {
            return false;
        }
        auto* page = component.beginCreate(engine_.rootContext());
        if (page == nullptr) {
            return false;
        }
        page->setParent(window_.get());
        auto* item = qobject_cast<QQuickItem*>(page);
        if (item == nullptr) {
            return false;
        }
        item->setParentItem(window_->contentItem());
        item->setSize(QSizeF(window_->size()));
        component.completeCreate();
        if (component.isError()) {
            return false;
        }
        window_->show();
        return QTest::qWaitForWindowExposed(window_.get());
    }
    niratan::test::TempDataRoot root_;
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
};

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    SettingsSyncTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_settings_sync.moc"
