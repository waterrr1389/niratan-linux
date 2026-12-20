// SPDX-License-Identifier: GPL-3.0-or-later
//
// The wheel glide (src/views/motion/wheel_glide.h) in the real MainWindow,
// installed as every window test installs it (tests/support/qml_test_app.h):
// a notch over the Settings form glides it by exactly
// wheelScrollLines() * 24 px, notches mid-glide add up, a notch at the end
// moves nothing in the window, and the library grid glides without any card
// running an entrance (the design file's Smooth wheel scrolling section and
// its rule that delegates created by scrolling never run an entrance).

#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

#include <QGuiApplication>
#include <QList>
#include <QPointF>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSize>
#include <QStyleHints>
#include <QWheelEvent>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <algorithm>
#include <memory>
#include <string>

#include "data_root.h"
#include "settings_form_fixture.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

namespace {

using niratan::books::BookMetadata;
using niratan::books::BookStorage;

constexpr int kSettingsSection = 4;
constexpr int kLibrarySection = 1;
constexpr int kBooks = 60;

// One notch's distance, as Qt's Flickable computes it.
double notch_distance() {
    return QGuiApplication::styleHints()->wheelScrollLines() * 24.0;
}

double content_y(const QQuickItem* flickable) {
    return flickable->property("contentY").toDouble();
}

// The last contentY the flickable can rest at, margins included.
double end_of(const QQuickItem* flickable) {
    const double end = flickable->property("originY").toDouble() +
        flickable->property("contentHeight").toDouble() +
        flickable->property("bottomMargin").toDouble() - flickable->height();
    return std::max(end,
                    flickable->property("originY").toDouble() -
                        flickable->property("topMargin").toDouble());
}

bool moving(const QQuickItem* flickable) {
    return flickable->property("moving").toBool();
}

// Sends one notch down to the window over the centre of `item`; returns
// whether the window accepted it.
bool notch_over(QQuickWindow* window, const QQuickItem* item) {
    static ulong stamp = 200000;
    const QPointF at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    QWheelEvent event(at, window->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    event.setTimestamp(stamp += 120);
    QCoreApplication::sendEvent(window, &event);
    return event.isAccepted();
}

// Every Flickable in the window.
QList<QQuickItem*> flickables(QQuickWindow* window) {
    QList<QQuickItem*> found;
    for (QQuickItem* item : niratan::test::visual_items(window->contentItem()))
        if (item->inherits("QQuickFlickable"))
            found.append(item);
    return found;
}

// The contentY of `flickable` once per rendered frame while it lives.
struct FrameTrace {
    QList<double> values;
    QMetaObject::Connection connection;

    FrameTrace(QQuickWindow* window, QQuickItem* flickable) {
        connection = QObject::connect(window, &QQuickWindow::afterAnimating, flickable,
                                      [this, flickable] { values.append(content_y(flickable)); });
    }
    ~FrameTrace() { QObject::disconnect(connection); }

    // How many frames showed a position strictly between `from` and `to`.
    qsizetype between(double from, double to) const {
        return std::count_if(values.begin(), values.end(), [from, to](double value) {
            return value > std::min(from, to) && value < std::max(from, to);
        });
    }
};

bool add_books(int count) {
    const BookStorage storage(niratan::storage::data_root());
    for (int index = 0; index < count; ++index) {
        BookMetadata book;
        book.folder = "book-" + std::to_string(index);
        book.id = "ID-" + book.folder;
        book.title = "Book " + std::to_string(index);
        if (!storage.save_metadata(book))
            return false;
    }
    return true;
}

}  // namespace

class WheelGlideWindowTest : public QObject {
    Q_OBJECT

   private slots:
    void init();
    void cleanup();

    void notch_glides_the_settings_form();
    void notches_mid_glide_add_up();
    void notch_at_the_end_moves_nothing();
    void library_grid_glides_without_entrances();

   private:
    // Opens MainWindow on `section`; false when a step failed.
    bool open(int section);
    // Opens MainWindow on Settings and returns the form's Flickable once it
    // overflows by more than one notch and rests; null otherwise.
    QQuickItem* open_settings_form();

    std::unique_ptr<niratan::test::TempDataRoot> data_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    std::unique_ptr<QObject> object_;
    QQuickWindow* window_ = nullptr;
};

void WheelGlideWindowTest::init() {
    data_ = std::make_unique<niratan::test::TempDataRoot>();
    QVERIFY(data_->isValid());
}

void WheelGlideWindowTest::cleanup() {
    object_.reset();
    window_ = nullptr;
    engine_.reset();
    data_.reset();
}

bool WheelGlideWindowTest::open(int section) {
    engine_ = std::make_unique<QQmlApplicationEngine>();
    object_ = niratan::test::create_main_window(*engine_, section, QSize(1000, 640), window_);
    return object_ != nullptr;
}

QQuickItem* WheelGlideWindowTest::open_settings_form() {
    if (!open(kSettingsSection))
        return nullptr;
    QQuickItem* form = niratan::test::named(window_, QStringLiteral("settings-appearance"));
    QQuickItem* flickable =
        form ? qvariant_cast<QQuickItem*>(form->property("flickable")) : nullptr;
    const bool ready = flickable && QTest::qWaitFor([flickable] {
                           return end_of(flickable) > content_y(flickable) + notch_distance() &&
                               !moving(flickable);
                       });
    return ready ? flickable : nullptr;
}

// One notch moves at once, passes through intermediate positions and
// settles exactly one notch further down (or at the end).
void WheelGlideWindowTest::notch_glides_the_settings_form() {
    QQuickItem* form = open_settings_form();
    QVERIFY2(form, "the Settings form did not open overflowing and at rest");

    const double start = content_y(form);
    const double expected = std::min(start + notch_distance(), end_of(form));
    FrameTrace frames(window_, form);
    notch_over(window_, form);
    QVERIFY(moving(form));
    QTRY_VERIFY(!moving(form));

    QCOMPARE(content_y(form), expected);
    QVERIFY2(frames.between(start, expected) >= 2, "the form jumped instead of gliding");
}

// A second notch 30 ms after the first adds a whole distance.
void WheelGlideWindowTest::notches_mid_glide_add_up() {
    QQuickItem* form = open_settings_form();
    QVERIFY2(form, "the Settings form did not open overflowing and at rest");

    const double start = content_y(form);
    const double expected = std::min(start + 2 * notch_distance(), end_of(form));
    notch_over(window_, form);
    QTest::qWait(30);
    notch_over(window_, form);
    QTRY_VERIFY(!moving(form));

    QCOMPARE(content_y(form), expected);
}

// At the end, a notch leaves the form there and moves no other
// Flickable in the window.
void WheelGlideWindowTest::notch_at_the_end_moves_nothing() {
    QQuickItem* form = open_settings_form();
    QVERIFY2(form, "the Settings form did not open overflowing and at rest");
    form->setProperty("contentY", end_of(form));
    QTRY_VERIFY(form->property("atYEnd").toBool());

    const QList<QQuickItem*> all = flickables(window_);
    QList<double> before;
    for (const QQuickItem* flickable : all)
        before.append(content_y(flickable));
    const double end = content_y(form);

    notch_over(window_, form);
    QTest::qWait(400);
    QCOMPARE(content_y(form), end);
    for (qsizetype index = 0; index < all.size(); ++index)
        QCOMPARE(content_y(all[index]), before[index]);
}

// The library grid glides one notch; no card fades in while it moves.
void WheelGlideWindowTest::library_grid_glides_without_entrances() {
    QVERIFY(add_books(kBooks));
    QVERIFY(open(kLibrarySection));
    QQuickItem* grid = nullptr;
    QTRY_VERIFY((grid = niratan::test::named(window_, QStringLiteral("libraryBookGrid"))) &&
                grid->property("count").toInt() == kBooks);
    QTRY_VERIFY(end_of(grid) > content_y(grid) + notch_distance());
    const auto cards_at_rest = [this] {
        const auto cards =
            niratan::test::items_named(window_->contentItem(), QStringLiteral("libraryBookCard"));
        return !cards.isEmpty() && std::all_of(cards.begin(), cards.end(), [](QQuickItem* card) {
            return card->parentItem() && card->parentItem()->opacity() == 1.0;
        });
    };
    QTRY_VERIFY(cards_at_rest());

    bool faded = false;
    const QMetaObject::Connection watch =
        QObject::connect(window_, &QQuickWindow::afterAnimating, grid, [&] {
            const auto cards = niratan::test::items_named(window_->contentItem(),
                                                          QStringLiteral("libraryBookCard"));
            for (QQuickItem* card : cards)
                if (card->isVisible() && card->parentItem() && card->parentItem()->opacity() != 1.0)
                    faded = true;
        });
    const double start = content_y(grid);
    const double expected = std::min(start + notch_distance(), end_of(grid));
    FrameTrace frames(window_, grid);
    notch_over(window_, grid);
    QVERIFY(moving(grid));
    QTRY_VERIFY(!moving(grid));
    QObject::disconnect(watch);

    QCOMPARE(content_y(grid), expected);
    QVERIFY2(frames.between(start, expected) >= 2, "the grid jumped instead of gliding");
    QVERIFY2(!faded, "a card ran an entrance while the grid scrolled");
}

int main(int argc, char* argv[]) {
    // The glide is measured at the real motion speed.
    qunsetenv("NIRATAN_MOTION_SCALE");
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    WheelGlideWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_wheel_glide_window.moc"
