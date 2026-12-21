// SPDX-License-Identifier: GPL-3.0-or-later
//
// ContinuousRectangle (src/views/components/continuous_rectangle.h) keeps a
// small image of its shape and stretches the straight part between the
// corners. The image must not depend on the length of a sliced side, and
// stretching it must give the shape painted whole: a difference there is a
// seam or a line of another weight between the slices on screen.

#include "views/components/continuous_rectangle.h"

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QTest>

#include <algorithm>
#include <cstdlib>

using niratan::ui::continuous_image;
using niratan::ui::continuous_slices;
using niratan::ui::continuous_whole;
using niratan::ui::ContinuousRectangle;
using niratan::ui::ContinuousSlices;
using niratan::ui::ContinuousStyle;

Q_DECLARE_METATYPE(ContinuousStyle)

class ContinuousRectangleTest : public QObject {
    Q_OBJECT

   private slots:
    void the_image_does_not_depend_on_the_length_of_a_sliced_side();
    void a_side_too_short_for_its_corners_is_in_the_image_whole();

    void stretched_slices_give_the_shape_painted_whole_data();
    void stretched_slices_give_the_shape_painted_whole();

    void the_item_paints_at_every_size_it_is_given();
};

namespace {

const ContinuousStyle kCard{12, QColor(0xf4, 0xf4, 0xf4), 1, QColor(0, 0, 0, 0x40), false};

// Where pixel `at` of a side `length` pixels long reads the sliced image:
// the corners as they are, everything between them from the one stretched
// pixel.
int source(int at, int length, int pixels, int corner) {
    if (corner == 0 || at < corner) {
        return at;
    }
    return at >= length - corner ? pixels - (length - at) : corner;
}

int difference(QRgb a, QRgb b) {
    return std::max({std::abs(qAlpha(a) - qAlpha(b)), std::abs(qRed(a) - qRed(b)),
                     std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}

}  // namespace

void ContinuousRectangleTest::the_image_does_not_depend_on_the_length_of_a_sliced_side() {
    for (const double ratio : {1.0, 1.5, 1.7, 1.75, 2.0}) {
        const ContinuousSlices slices = continuous_slices(QSizeF(300, 200), kCard, ratio);
        QVERIFY(slices.corner_x > 0);
        QVERIFY(slices.corner_y > 0);
        // A resize, to a fraction of a pixel too, repaints nothing.
        QCOMPARE(continuous_slices(QSizeF(911.3, 64.25), kCard, ratio), slices);
    }
    // A capsule is sliced along its length only: its caps depend on its
    // thickness.
    const ContinuousStyle capsule{18, Qt::white, 0, QColor(), false};
    const ContinuousSlices slices = continuous_slices(QSizeF(120, 36), capsule, 1.75);
    QVERIFY(slices.corner_x > 0);
    QCOMPARE(slices.corner_y, 0);
    QCOMPARE(continuous_slices(QSizeF(400, 36), capsule, 1.75), slices);
    QVERIFY(continuous_slices(QSizeF(400, 40), capsule, 1.75) != slices);
}

void ContinuousRectangleTest::a_side_too_short_for_its_corners_is_in_the_image_whole() {
    QCOMPARE(continuous_slices(QSizeF(20, 20), kCard, 1.5), continuous_whole(QSizeF(20, 20), 1.5));
    QCOMPARE(continuous_whole(QSizeF(20, 20), 1.5).pixels, QSize(30, 30));
    // Never an empty image.
    QCOMPARE(continuous_slices(QSizeF(0.2, 0.2), kCard, 1.0).pixels, QSize(1, 1));
}

void ContinuousRectangleTest::stretched_slices_give_the_shape_painted_whole_data() {
    QTest::addColumn<ContinuousStyle>("style");
    QTest::addColumn<QSizeF>("size");

    const QColor fill(0x2a, 0x6f, 0xd0, 0xc0);
    const QColor line(0x10, 0x20, 0x30, 0x70);
    QTest::newRow("fill") << ContinuousStyle{12, fill, 0, QColor(), false} << QSizeF(120, 80);
    QTest::newRow("hairline") << ContinuousStyle{12, fill, 1, line, false} << QSizeF(120, 80);
    QTest::newRow("thick border") << ContinuousStyle{6.5, fill, 8, line, false} << QSizeF(120, 80);
    QTest::newRow("border alone") << ContinuousStyle{12, Qt::transparent, 2.5, line, false}
                                  << QSizeF(120, 80);
    QTest::newRow("square border") << ContinuousStyle{0, fill, 2, line, false} << QSizeF(60, 44);
    // The corner's span is capped by half the height here, and the pen's
    // join at its end is what reaches furthest along the side.
    QTest::newRow("capped corner") << ContinuousStyle{17, fill, 1, line, false} << QSizeF(100, 36);
    QTest::newRow("capsule") << ContinuousStyle{18, fill, 1, line, false} << QSizeF(100, 36);
    QTest::newRow("upright capsule")
        << ContinuousStyle{1000, fill, 0, QColor(), false} << QSizeF(36, 100);
    QTest::newRow("inverted") << ContinuousStyle{24, fill, 0, QColor(), true} << QSizeF(120, 80);
}

void ContinuousRectangleTest::stretched_slices_give_the_shape_painted_whole() {
    QFETCH(ContinuousStyle, style);
    QFETCH(QSizeF, size);

    // Sizes are multiples of 4, a whole number of pixels at each ratio.
    for (const double ratio : {1.0, 1.5, 1.75, 2.0}) {
        const ContinuousSlices slices = continuous_slices(size, style, ratio);
        QVERIFY(slices.corner_x > 0 || slices.corner_y > 0);
        const QImage sliced = continuous_image(slices, style);
        const QImage whole = continuous_image(continuous_whole(size, ratio), style);
        int worst = 0;
        for (int y = 0; y < whole.height(); ++y) {
            const int from_y = source(y, whole.height(), sliced.height(), slices.corner_y);
            for (int x = 0; x < whole.width(); ++x) {
                const int from_x = source(x, whole.width(), sliced.width(), slices.corner_x);
                worst =
                    std::max(worst, difference(whole.pixel(x, y), sliced.pixel(from_x, from_y)));
            }
        }
        // One level is the rasteriser's rounding.
        QVERIFY2(
            worst <= 1,
            qPrintable(QStringLiteral("ratio %1: differs by %2 levels").arg(ratio).arg(worst)));
    }
}

void ContinuousRectangleTest::the_item_paints_at_every_size_it_is_given() {
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(200, 120);
    ContinuousRectangle item;
    item.setParentItem(window.contentItem());
    item.setRadius(12);
    item.setColor(Qt::red);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // A size with room for the corners, sizes without, none at all, and
    // back.
    const QSizeF sizes[] = {{160, 100}, {20, 20}, {3, 3}, {0, 40}, {90, 30}};
    for (const QSizeF& size : sizes) {
        item.setSize(size);
        const QImage image = window.grabWindow();
        const QPointF centre =
            QPointF(size.width() / 2, size.height() / 2) * image.devicePixelRatio();
        const QColor middle = image.pixelColor(int(centre.x()), int(centre.y()));
        QCOMPARE(middle, size.isEmpty() ? QColor(Qt::black) : QColor(Qt::red));
        // Outside the item nothing is left of the size before.
        QCOMPARE(image.pixelColor(image.width() - 2, image.height() - 2), QColor(Qt::black));
    }
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    ContinuousRectangleTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_continuous_rectangle.moc"
