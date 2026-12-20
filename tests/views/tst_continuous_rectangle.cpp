// SPDX-License-Identifier: GPL-3.0-or-later
//
// The continuous-corner outline (src/views/components/continuous_rectangle.h)
// where a mistake would show: the outline the window and its KWin shadow
// share, round capsule ends, the square maximised window, and what
// ContinuousRectangle paints.

#include "views/components/continuous_rectangle.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QTest>

#include <cmath>

using niratan::ui::continuous_corner_span;
using niratan::ui::continuous_rounded_rect;
using niratan::ui::ContinuousRectangle;

namespace {

// The outline's vertices.
QList<QPointF> vertices(const QPainterPath& path) {
    QList<QPointF> points;
    for (int i = 0; i < path.elementCount(); ++i) {
        points.append(path.elementAt(i));
    }
    return points;
}

// Whether the outline has a vertex at `point`, to rounding.
bool has_vertex(const QPainterPath& path, QPointF point) {
    for (const QPointF& vertex : vertices(path)) {
        if (std::abs(vertex.x() - point.x()) < 1e-6 && std::abs(vertex.y() - point.y()) < 1e-6) {
            return true;
        }
    }
    return false;
}

}  // namespace

class ContinuousRectangleTest : public QObject {
    Q_OBJECT

   private slots:
    void outline_fills_its_rectangle();
    void narrow_shape_keeps_round_ends();
    void no_radius_is_a_plain_rectangle();
    void item_paints_fill_border_and_clear_corners();
};

void ContinuousRectangleTest::outline_fills_its_rectangle() {
    const QRectF rect(5, 7, 200, 120);
    const QPainterPath path = continuous_rounded_rect(rect, 18);
    const QRectF bounds = path.boundingRect();
    QVERIFY(std::abs(bounds.left() - rect.left()) < 1e-9);
    QVERIFY(std::abs(bounds.top() - rect.top()) < 1e-9);
    QVERIFY(std::abs(bounds.right() - rect.right()) < 1e-9);
    QVERIFY(std::abs(bounds.bottom() - rect.bottom()) < 1e-9);
    // The straight edges start where each corner's span ends.
    const double span = continuous_corner_span(18);
    QVERIFY(path.contains(rect.center()));
    QVERIFY(has_vertex(path, QPointF(rect.left() + span, rect.top())));
    QVERIFY(has_vertex(path, QPointF(rect.right(), rect.top() + span)));
    QVERIFY(!path.contains(QPointF(rect.left() + 1, rect.top() + 1)));
    QVERIFY(!path.contains(QPointF(rect.right() - 1, rect.bottom() - 1)));
}

void ContinuousRectangleTest::narrow_shape_keeps_round_ends() {
    // A capsule (radius half the height, as the window buttons' and the
    // search fields' are) has round ends, lying either way: near its tips the
    // outline is a half circle of the radius, and its straight edges stop
    // where the ends ease out of them, 1.5 radii from each end.
    for (const bool upright : {false, true}) {
        const QRectF rect = upright ? QRectF(0, 0, 20, 120) : QRectF(0, 0, 120, 20);
        const QPainterPath path = continuous_rounded_rect(rect, 10);
        QCOMPARE(path.boundingRect(), rect);
        const auto along = [upright](QPointF point) { return upright ? point.y() : point.x(); };
        const auto across = [upright](QPointF point) { return upright ? point.x() : point.y(); };
        for (const QPointF& point : vertices(path)) {
            if (std::abs(across(point) - 10) < 3 && (along(point) > 100 || along(point) < 20)) {
                const double centre = along(point) > 100 ? 110 : 10;
                const double distance = std::hypot(along(point) - centre, across(point) - 10);
                QVERIFY2(std::abs(distance - 10) < 0.05,
                         qPrintable(QStringLiteral("(%1, %2) is %3 from the end's centre")
                                        .arg(point.x())
                                        .arg(point.y())
                                        .arg(distance)));
            }
        }
        const QPointF edge_start = upright ? QPointF(0, 15) : QPointF(15, 0);
        const QPointF edge_end = upright ? QPointF(0, 105) : QPointF(105, 0);
        QVERIFY(has_vertex(path, edge_start));
        QVERIFY(has_vertex(path, edge_end));
    }
    // A radius past half the shorter side is limited to it.
    QCOMPARE(continuous_rounded_rect(QRectF(0, 0, 120, 20), 40),
             continuous_rounded_rect(QRectF(0, 0, 120, 20), 10));
}

void ContinuousRectangleTest::no_radius_is_a_plain_rectangle() {
    const QRectF rect(1, 2, 30, 40);
    const QPainterPath path = continuous_rounded_rect(rect, 0);
    QCOMPARE(path.boundingRect(), rect);
    QVERIFY(path.contains(QPointF(rect.left() + 0.5, rect.top() + 0.5)));
}

void ContinuousRectangleTest::item_paints_fill_border_and_clear_corners() {
    ContinuousRectangle item;
    item.setSize(QSizeF(100, 60));
    item.setRadius(18);
    item.setColor(QColor(0, 0, 255));
    item.border()->setWidth(2);
    item.border()->setColor(QColor(255, 0, 0));

    QImage image(100, 60, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    item.paint(&painter);
    painter.end();

    QCOMPARE(image.pixelColor(50, 30), QColor(0, 0, 255));
    QCOMPARE(image.pixelColor(50, 0), QColor(255, 0, 0));
    QCOMPARE(image.pixelColor(0, 30), QColor(255, 0, 0));
    QCOMPARE(image.pixelColor(1, 1).alpha(), 0);
    QCOMPARE(image.pixelColor(98, 58).alpha(), 0);
}

QTEST_MAIN(ContinuousRectangleTest)
#include "tst_continuous_rectangle.moc"
