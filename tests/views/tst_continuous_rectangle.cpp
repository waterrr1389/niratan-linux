// SPDX-License-Identifier: GPL-3.0-or-later
//
// The continuous-corner outline (src/views/components/continuous_rectangle.h)
// where a mistake would show: the outline the window and its KWin shadow
// share, round capsule ends, the square maximised window, and what
// ContinuousRectangle paints.

#include "views/components/continuous_rectangle.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <cmath>
#include <memory>

#include "../support/qml_messages.h"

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

// What `item` paints into a transparent image of its size.
QImage painted(ContinuousRectangle& item) {
    QImage image(static_cast<int>(item.width()), static_cast<int>(item.height()),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    item.paint(&painter);
    painter.end();
    return image;
}

// Checks every pixel of `image` against `hole`: a pixel whose four corners
// all lie inside it is clear, one whose four corners all lie outside it is
// exactly `color`; a pixel the outline crosses is antialiased and skipped.
// Returns the first mismatch, or an empty string.
QString mask_mismatch(const QImage& image, const QPainterPath& hole, const QColor& color) {
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            int inside = 0;
            for (const QPointF corner :
                 {QPointF(x, y), QPointF(x + 1, y), QPointF(x, y + 1), QPointF(x + 1, y + 1)}) {
                inside += hole.contains(corner) ? 1 : 0;
            }
            const QColor pixel = image.pixelColor(x, y);
            if (inside == 4 && pixel.alpha() != 0) {
                return QStringLiteral("pixel (%1, %2) in the hole has alpha %3")
                    .arg(x)
                    .arg(y)
                    .arg(pixel.alpha());
            }
            if (inside == 0 && pixel != color) {
                return QStringLiteral("pixel (%1, %2) outside the hole is %3, not %4")
                    .arg(x)
                    .arg(y)
                    .arg(pixel.name(QColor::HexArgb), color.name(QColor::HexArgb));
            }
        }
    }
    return {};
}

// The ContinuousRectangle child of `parent`, or null.
ContinuousRectangle* continuous_child(QQuickItem* parent) {
    for (QQuickItem* child : parent->childItems()) {
        if (auto* rectangle = qobject_cast<ContinuousRectangle*>(child)) {
            return rectangle;
        }
    }
    return nullptr;
}

}  // namespace

class ContinuousRectangleTest : public QObject {
    Q_OBJECT

   private slots:
    void outline_fills_its_rectangle();
    void narrow_shape_keeps_round_ends();
    void no_radius_is_a_plain_rectangle();
    void item_paints_fill_border_and_clear_corners();
    void inverted_masks_around_a_continuous_hole();
    void rounded_image_masks_with_an_inverted_rectangle();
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

void ContinuousRectangleTest::inverted_masks_around_a_continuous_hole() {
    const QColor green(0, 128, 0);
    for (const qreal radius : {6.0, 7.0, 10.0}) {
        ContinuousRectangle item;
        item.setSize(QSizeF(80, 120));
        item.setRadius(radius);
        item.setColor(green);
        item.setInverted(true);
        item.border()->setWidth(2);
        item.border()->setColor(Qt::red);
        const QImage image = painted(item);
        const QPainterPath hole = continuous_rounded_rect(item.boundingRect(), radius);
        const QString mismatch = mask_mismatch(image, hole, green);
        QVERIFY2(mismatch.isEmpty(),
                 qPrintable(QStringLiteral("radius %1: %2").arg(radius).arg(mismatch)));
        QCOMPARE(image.pixelColor(40, 60).alpha(), 0);
        QCOMPARE(image.pixelColor(40, 0).alpha(), 0);
        QCOMPARE(image.pixelColor(0, 0), green);
    }
}

void ContinuousRectangleTest::rounded_image_masks_with_an_inverted_rectangle() {
    using niratan::test::collect_qml_messages;
    using niratan::test::error_text;
    using niratan::test::g_previous_handler;
    using niratan::test::warnings_after;

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage cover(80, 120, QImage::Format_RGB32);
    cover.fill(QColor(200, 100, 50));
    const QString path = dir.filePath(QStringLiteral("cover.png"));
    QVERIFY(cover.save(path));

    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport Niratan\nRoundedImage {\n width: 80\n height: 120\n"
                      " radius: 6\n maskColor: \"#123456\"\n source: \"" +
                          QUrl::fromLocalFile(path).toEncoded() + "\"\n}\n",
                      QUrl(QStringLiteral("qrc:/test/Scene.qml")));
    std::unique_ptr<QObject> object(component.create());
    const QString errors = error_text(component);
    auto* rounded = qobject_cast<QQuickItem*>(object.get());
    const QString warnings = warnings_after(QStringLiteral("RoundedImage"));
    qInstallMessageHandler(g_previous_handler);
    QVERIFY2(rounded != nullptr, qPrintable(errors));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));

    ContinuousRectangle* mask = continuous_child(rounded);
    QVERIFY(mask != nullptr);
    QCOMPARE(mask->inverted(), true);
    QCOMPARE(mask->radius(), rounded->property("radius").toReal());
    QCOMPARE(mask->color(), rounded->property("maskColor").value<QColor>());
    QCOMPARE(mask->mapRectToItem(rounded, QRectF(0, 0, mask->width(), mask->height())),
             rounded->boundingRect());
}

QTEST_MAIN(ContinuousRectangleTest)
#include "tst_continuous_rectangle.moc"
