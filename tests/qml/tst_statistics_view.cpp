// SPDX-License-Identifier: GPL-3.0-or-later
//
// The statistics dashboard page. Only the controls' wiring is asserted; no
// pixel size or colour is. The data root is temporary and written directly in
// the stored format, so no test reads the user's library.
//
// The dashboard's StatisticsViewModel is a process singleton, so one temporary
// root lives for the whole executable and every page shares it.

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"

#include "services/books/book_storage.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "viewmodels/statistics/statistics_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "../support/quick_items.h"
#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <functional>
#include <memory>

namespace {

using niratan::viewmodels::StatisticsViewModel;

constexpr int kWindowWidth = 960;
constexpr int kWindowHeight = 640;
// The default window minus the 240-wide section sidebar; the dashboard page
// itself is this wide, which is below the 840 two-column breakpoint.
constexpr int kDetailWidth = 720;

using niratan::test::collect_qml_messages;
using niratan::test::error_text;
using niratan::test::g_previous_handler;
using niratan::test::g_warnings;
using niratan::test::visual_texts;

// Qt.formatDate and QLocale agree on the numeric day form in ordinary locales;
// accept the plain numeric fallback too so the test does not depend on locale
// digits.
bool has_day_title(const QStringList& texts, const QDate& start) {
    const QStringList forms{
        QLocale().toString(start, QStringLiteral("M/d")),
        start.toString(QStringLiteral("M/d")),
        QStringLiteral("%1/%2").arg(start.month()).arg(start.day()),
    };
    for (const QString& form : forms) {
        if (texts.contains(form)) {
            return true;
        }
    }
    return false;
}

using niratan::test::item_named;
using niratan::test::shown;

QQuickItem* shown_control(QQuickItem* item, const char* type, const QString& text) {
    if (item->inherits(type) && item->property("text").toString() == text && shown(item)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = shown_control(child, type, text)) {
            return found;
        }
    }
    return nullptr;
}

void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(item, "clicked"));
}

// The first kit StepperControl under root: the item exposing `upButton`.
QQuickItem* stepper_control(QQuickItem* root) {
    if (root->property("upButton").value<QQuickItem*>() != nullptr) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = stepper_control(child)) {
            return found;
        }
    }
    return nullptr;
}

bool write_bytes(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == static_cast<qint64>(bytes.size());
}

bool write_json(const QString& path, const QJsonDocument& document) {
    return write_bytes(path, document.toJson(QJsonDocument::Indented));
}

// A one-pixel PNG so the ranking cover loads instead of warning.
QByteArray cover_png() {
    return QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YA"
        "AAAASUVORK5CYII=");
}

qint64 noon_ms(const QDate& date) {
    return QDateTime(date, QTime(12, 0), QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
}

QJsonObject daily_row(const QString& title, const QDate& date, int characters, double seconds,
                      int speed) {
    return {
        {QStringLiteral("title"), title},
        {QStringLiteral("dateKey"), date.toString(QStringLiteral("yyyy-MM-dd"))},
        {QStringLiteral("charactersRead"), characters},
        {QStringLiteral("readingTime"), seconds},
        {QStringLiteral("minReadingSpeed"), speed},
        {QStringLiteral("altMinReadingSpeed"), speed},
        {QStringLiteral("lastReadingSpeed"), speed},
        {QStringLiteral("maxReadingSpeed"), speed},
        {QStringLiteral("lastStatisticModified"), static_cast<double>(noon_ms(date))},
    };
}

bool write_book(const QString& books_directory, const QString& folder, const QString& title,
                const QJsonArray& rows) {
    const QString directory = books_directory + QLatin1Char('/') + folder;
    const QJsonObject metadata{
        {QStringLiteral("id"),
         QStringLiteral("00000000-0000-4000-8000-") +
             QString::number(qHash(folder), 16).rightJustified(12, QLatin1Char('0'))},
        {QStringLiteral("title"), title},
        {QStringLiteral("folder"), folder},
        {QStringLiteral("bookLanguage"), QStringLiteral("ja")},
        {QStringLiteral("characterCount"), 50000},
        {QStringLiteral("lastAccess"), 0.0},
        {QStringLiteral("cover"), QStringLiteral("Books/") + folder + QStringLiteral("/cover.png")},
    };
    return write_json(directory + QStringLiteral("/metadata.json"), QJsonDocument(metadata)) &&
        write_json(directory + QStringLiteral("/statistics.json"), QJsonDocument(rows)) &&
        write_bytes(directory + QStringLiteral("/cover.png"), cover_png());
}

// The fixture holds two recent days in two books: enough for the trend chart,
// the calendar and the ranking cards without depending on the calendar year.
bool ensure_fixture() {
    const auto books_directory =
        niratan::books::BookStorage(niratan::storage::data_root()).books_directory();
    const QString books = QString::fromStdString(books_directory.string());
    const QDate first = QDate::currentDate().addDays(-1);
    const QDate second = QDate::currentDate().addDays(-2);
    const QJsonArray first_rows{
        daily_row(QStringLiteral("統計の本"), first, 1200, 600.0, 120),
        daily_row(QStringLiteral("統計の本"), second, 800, 300.0, 160),
    };
    const QJsonArray second_rows{
        daily_row(QStringLiteral("Second Book"), first, 600, 300.0, 100),
    };
    return write_book(books, QStringLiteral("statistics-one"), QStringLiteral("統計の本"),
                      first_rows) &&
        write_book(books, QStringLiteral("statistics-two"), QStringLiteral("Second Book"),
                   second_rows);
}

}  // namespace

class StatisticsViewTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void controls_write_the_view_model();
    void trend_card_fits_again_after_the_page_narrows();

   private:
    std::unique_ptr<QObject> create_page(QQuickWindow& window, const QSize& page_size,
                                         QString& error);
    // The page at the detail size in `window`.
    void open_page(QQuickWindow& window, std::unique_ptr<QObject>& object, QQuickItem*& page);

    std::unique_ptr<niratan::test::TempDataRoot> root_;
    QQmlApplicationEngine engine_;
};

void StatisticsViewTest::initTestCase() {
    root_ = std::make_unique<niratan::test::TempDataRoot>();
    QVERIFY(root_->isValid());
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
    // Construct the singleton while this execution's data root is active; its
    // storage paths are fixed for the rest of the process.
    QVERIFY(StatisticsViewModel::instance() != nullptr);
}

void StatisticsViewTest::open_page(QQuickWindow& window, std::unique_ptr<QObject>& object,
                                   QQuickItem*& page) {
    QString error;
    object = create_page(window, QSize(kDetailWidth, kWindowHeight), error);
    QVERIFY2(object != nullptr, qPrintable(error));
    page = qobject_cast<QQuickItem*>(object.get());
    QVERIFY(page != nullptr);
}

std::unique_ptr<QObject> StatisticsViewTest::create_page(QQuickWindow& window,
                                                         const QSize& page_size, QString& error) {
    window.resize(kWindowWidth, kWindowHeight);
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) {
        error = QStringLiteral("the test window was not exposed");
        return {};
    }
    window.requestActivate();
    if (!QTest::qWaitForWindowActive(&window)) {
        error = QStringLiteral("the test window was not activated");
        return {};
    }

    const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/StatisticsPage.qml"));
    QQmlComponent component(&engine_, url);
    if (component.isError()) {
        error = QStringLiteral("StatisticsPage: ") + error_text(component);
        return {};
    }

    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    if (!object) {
        error = QStringLiteral("StatisticsPage: ") + error_text(component);
        return {};
    }

    auto* item = qobject_cast<QQuickItem*>(object.get());
    if (item == nullptr) {
        error = QStringLiteral("StatisticsPage is not an Item");
        return {};
    }
    item->setParentItem(window.contentItem());
    item->setWidth(page_size.width());
    item->setHeight(page_size.height());
    component.completeCreate();
    return object;
}

// Representative controls still write the view model and its settings.
void StatisticsViewTest::controls_write_the_view_model() {
    QVERIFY(ensure_fixture());
    auto* model = StatisticsViewModel::instance();
    model->setTargetType(0);
    model->refresh();

    QQuickWindow window;
    std::unique_ptr<QObject> object;
    QQuickItem* page = nullptr;
    NIRATAN_SETUP(open_page(window, object, page));
    QTRY_VERIFY(model->has_statistics());

    QQuickItem* range = item_named(page, QStringLiteral("rangeSegments"));
    QVERIFY2(range != nullptr, "the Range segments are missing");
    // The range picker is the kit SegmentedPicker; a segment carries its
    // title as `text` and a `clicked` signal.
    QQuickItem* day = shown_control(range, "QQuickItem", QStringLiteral("Day"));
    QVERIFY2(day != nullptr, "the Day range segment is missing");
    click(day);
    QTRY_COMPARE(model->range_mode(), 3);

    QQuickItem* header = item_named(page, QStringLiteral("statisticsHeader"));
    QVERIFY(header != nullptr);
    const QDate range_start = model->range_start();
    QTRY_VERIFY2(has_day_title(visual_texts(header), range_start),
                 "the header subtitle did not switch to the day form");

    QQuickItem* stepper = item_named(page, QStringLiteral("characterTargetStepper"));
    QVERIFY2(stepper != nullptr, "the Character Target stepper is missing");
    const int before = model->character_target();
    QQuickItem* control = stepper_control(stepper);
    QVERIFY2(control != nullptr && shown(control),
             "the Character Target stepper control is missing");
    auto* increase = control->property("upButton").value<QQuickItem*>();
    QVERIFY2(increase != nullptr && shown(increase) && increase->isEnabled(),
             "the Character Target increase half is missing or disabled");

    // Scroll the stepper into the dashboard viewport, then press its
    // increase half with the mouse.
    QQuickItem* scroll = item_named(page, QStringLiteral("statisticsScroll"));
    QVERIFY(scroll != nullptr);
    auto* flickable = qobject_cast<QQuickItem*>(scroll->property("contentItem").value<QObject*>());
    QVERIFY(flickable != nullptr);
    const QPointF in_content =
        increase->mapToItem(flickable->property("contentItem").value<QQuickItem*>(),
                            QPointF(increase->width() / 2, increase->height() / 2));
    const qreal maximum =
        qMax(0.0, flickable->property("contentHeight").toReal() - flickable->height());
    flickable->setProperty("contentY",
                           qBound(0.0, in_content.y() - flickable->height() / 2, maximum));
    const QPoint centre =
        increase->mapToScene(QPointF(increase->width() / 2, increase->height() / 2)).toPoint();
    QVERIFY2(QRect(QPoint(0, 0), window.size()).contains(centre),
             "the increase half is outside the window after scrolling");
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, centre);
    QTRY_COMPARE(model->character_target(), before + 500);

    object.reset();
    QString error;
    std::unique_ptr<QObject> recreated =
        create_page(window, QSize(kDetailWidth, kWindowHeight), error);
    QVERIFY2(recreated != nullptr, qPrintable(error));
    QTRY_COMPARE(model->character_target(), before + 500);
    const auto targets = niratan::settings::GlobalSettings::at_data_root().statistics_targets();
    QCOMPARE(targets.daily_character_target, before + 500);
}

// The pickers' single row must not hold the card's content at the width it
// had when the row first fitted.
void StatisticsViewTest::trend_card_fits_again_after_the_page_narrows() {
    QVERIFY(ensure_fixture());
    QQuickWindow window;
    std::unique_ptr<QObject> object;
    QQuickItem* page = nullptr;
    NIRATAN_SETUP(open_page(window, object, page));
    QTRY_VERIFY(StatisticsViewModel::instance()->has_statistics());

    QQuickItem* card = item_named(page, QStringLiteral("trendCard"));
    QQuickItem* chart = item_named(page, QStringLiteral("trendChart"));
    QVERIFY(card != nullptr && chart != nullptr);
    const auto overhang = [card, chart] {
        return chart->mapToItem(card, QPointF(chart->width(), 0)).x() - card->width();
    };
    page->setWidth(kWindowWidth);
    QTRY_VERIFY(card->width() > kDetailWidth);
    page->setWidth(kDetailWidth);
    QTRY_VERIFY(card->width() < kDetailWidth);
    QTRY_VERIFY2(overhang() < 0, "the trend card's content is wider than the card");
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    StatisticsViewTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_statistics_view.moc"
