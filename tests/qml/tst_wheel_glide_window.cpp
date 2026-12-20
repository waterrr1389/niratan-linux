// SPDX-License-Identifier: GPL-3.0-or-later
//
// The wheel glide (src/views/motion/wheel_glide.h) in the real MainWindow,
// installed as every window test installs it (tests/support/qml_test_app.h):
// a notch over the Settings form glides it by exactly
// wheelScrollLines() * 24 px, notches mid-glide add up, a notch at the end
// moves nothing in the window, and the library grid glides without any card
// running an entrance (the design file's Smooth wheel scrolling section and
// its rule that delegates created by scrolling never run an entrance). A
// touchpad swipe over the library grid keeps moving after the fingers lift
// and a click in the window stops it where it is.

#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

#include <QGuiApplication>
#include <QList>
#include <QPointingDevice>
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
#include <cmath>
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

const QPointingDevice* touchpad() {
    static const QPointingDevice device(
        QStringLiteral("test touchpad"), 9004, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger,
        QInputDevice::Capability::Position | QInputDevice::Capability::Scroll |
            QInputDevice::Capability::PixelScroll,
        2, 0);
    return &device;
}

// Sends one touchpad frame of `pixel` over `at`, `step` ms after the last.
void touchpad_frame(QQuickWindow* window, QPointF at, Qt::ScrollPhase phase, QPoint pixel,
                    ulong step) {
    static ulong stamp = 400000;
    QWheelEvent event(at, window->mapToGlobal(at), pixel, pixel, Qt::NoButton, Qt::NoModifier,
                      phase, false, Qt::MouseEventSynthesizedBySystem, touchpad());
    event.setTimestamp(stamp += step);
    QCoreApplication::sendEvent(window, &event);
    // On Wayland the begin and end of a swipe, which nothing accepts, reach
    // the item twice.
    if (!event.isAccepted() && (phase == Qt::ScrollBegin || phase == Qt::ScrollEnd))
        QCoreApplication::sendEvent(window, &event);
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
    void touchpad_swipe_coasts_until_a_click();

   private:
    // Opens MainWindow on `section`; false when a step failed.
    bool open(int section);
    // Opens MainWindow on Settings and returns the form's Flickable once it
    // overflows by more than one notch and rests; null otherwise.
    QQuickItem* open_settings_form();
    // Opens MainWindow on the library with kBooks books and returns its
    // grid once it holds them all; null otherwise.
    QQuickItem* open_library_grid();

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

QQuickItem* WheelGlideWindowTest::open_library_grid() {
    if (!add_books(kBooks) || !open(kLibrarySection))
        return nullptr;
    QQuickItem* grid = nullptr;
    const bool ready = QTest::qWaitFor([this, &grid] {
        grid = niratan::test::named(window_, QStringLiteral("libraryBookGrid"));
        return grid && grid->property("count").toInt() == kBooks;
    });
    return ready ? grid : nullptr;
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
    QQuickItem* grid = open_library_grid();
    QVERIFY2(grid, "the library grid did not open with every book");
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

// A swipe of 10 px frames 10 ms apart lifts at 2000 px/s of content: the
// grid moves on after the lift, and a click stops it where it is.
void WheelGlideWindowTest::touchpad_swipe_coasts_until_a_click() {
    QQuickItem* grid = open_library_grid();
    QVERIFY2(grid, "the library grid did not open with every book");
    QTRY_VERIFY(end_of(grid) > content_y(grid) + 600 && !moving(grid));

    const QPointF over = grid->mapToScene(QPointF(grid->width() / 2, grid->height() / 2));
    touchpad_frame(window_, over, Qt::ScrollBegin, QPoint(), 1000);
    for (int update = 0; update < 6; ++update)
        touchpad_frame(window_, over, Qt::ScrollUpdate, QPoint(0, -10), 10);
    const double lifted = content_y(grid);
    touchpad_frame(window_, over, Qt::ScrollEnd, QPoint(), 10);
    QVERIFY2(moving(grid), "the grid stopped when the fingers lifted");
    QTRY_VERIFY(content_y(grid) > lifted + 100);

    // The middle button, which opens nothing on a card.
    QTest::mousePress(window_, Qt::MiddleButton, {}, over.toPoint());
    const double stopped = content_y(grid);
    QTest::mouseRelease(window_, Qt::MiddleButton, {}, over.toPoint());
    QTRY_VERIFY(!moving(grid));
    QTest::qWait(200);
    QVERIFY(std::abs(content_y(grid) - stopped) < 1);
    QVERIFY(content_y(grid) < lifted + 2000 * 0.2 - 50);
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
