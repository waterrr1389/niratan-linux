// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared outline for rounded QML surfaces, window frames and shadows.
// ContinuousRectangle draws an inset border and antialiased fill even on
// the software backend. At half the shorter side the radius is capped and
// the outline switches to a capsule, which can show during radius animation.

#pragma once

#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QQuickItem>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QtQmlIntegration>

namespace niratan::ui {

// The superellipse exponent of a corner that has its full span.
inline constexpr double kContinuousCornerExponent = 3.0;

// How far a corner of radius `radius` reaches along each edge when it has
// room: about 1.42 * radius.
double continuous_corner_span(double radius);

// How far a corner of radius `radius` lies in from one edge, measured
// `inset` in from the other. 0 once the corner has met the edge.
double continuous_corner_depth(double radius, double inset);

// A corner of continuous_rounded_rect as an equation: from the point `reach`
// in from both edges, (x / reach.width)^exponent_x + (y / reach.height)^exponent_y = 1.
struct ContinuousCorner {
    QSizeF reach;
    double exponent_x = 2;
    double exponent_y = 2;
};

ContinuousCorner continuous_corner(const QSizeF& size, double radius);

// The outline of `rect` with continuous corners of `radius`, clockwise from
// the top edge, as a closed polygon fine enough to read as a curve at any
// device pixel ratio up to 4.
QPainterPath continuous_rounded_rect(const QRectF& rect, double radius);

// How a ContinuousRectangle fills and borders its shape.
struct ContinuousStyle {
    double radius = 0;
    QColor color;
    // The width of the inset border; 0 without one.
    double stroke = 0;
    QColor stroke_color;
    // Fills only the corners outside the outline.
    bool inverted = false;

    bool operator==(const ContinuousStyle&) const = default;
};

// The image ContinuousRectangle keeps of a shape. Along each side `corner`
// pixels at either end are shown as they are and the one pixel between them
// is stretched over the rest, so the image of a sliced side does not depend
// on that side's length. A side with `corner` 0 is in the image whole.
struct ContinuousSlices {
    QSize pixels;
    // The size of the shape in the image, in the item's units.
    QSizeF extent;
    int corner_x = 0;
    int corner_y = 0;
    double pixel_ratio = 1;

    bool operator==(const ContinuousSlices&) const = default;
};

// The image of a `size` shape at `pixel_ratio` device pixels a unit, with
// every side sliced that is long enough to hold its two corners.
ContinuousSlices continuous_slices(const QSizeF& size, const ContinuousStyle& style,
                                   double pixel_ratio);

// The same without slices: the whole shape, rounded to whole pixels.
ContinuousSlices continuous_whole(const QSizeF& size, double pixel_ratio);

// The premultiplied image that `slices` describes.
QImage continuous_image(const ContinuousSlices& slices, const ContinuousStyle& style);

// The corner's geometry for QML.
class ContinuousCorners : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    using QObject::QObject;

    Q_INVOKABLE static double depth(double radius, double inset) {
        return continuous_corner_depth(radius, inset);
    }
};

// Rectangle's `border` group for ContinuousRectangle.
class ContinuousBorder : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)

   public:
    using QObject::QObject;

    qreal width() const { return width_; }
    void setWidth(qreal width);
    QColor color() const { return color_; }
    void setColor(const QColor& color);

   signals:
    void changed();

   private:
    qreal width_ = 0;
    QColor color_ = Qt::black;
};

// The shape is rasterised into a small texture only when its look changes;
// a change of size moves the slices of that texture (see ContinuousSlices).
class ContinuousRectangle : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(niratan::ui::ContinuousBorder* border READ border CONSTANT)
    // Inverted mode fills only the corners outside the outline, without a border.
    Q_PROPERTY(bool inverted READ inverted WRITE setInverted NOTIFY invertedChanged)
    // The window's device pixels per unit, 1 without a window; it can be a
    // fraction.
    Q_PROPERTY(qreal pixelRatio READ pixelRatio NOTIFY pixelRatioChanged)

   public:
    explicit ContinuousRectangle(QQuickItem* parent = nullptr);

    qreal radius() const { return radius_; }
    void setRadius(qreal radius);
    QColor color() const { return color_; }
    void setColor(const QColor& color);
    ContinuousBorder* border() { return &border_; }
    bool inverted() const { return inverted_; }
    void setInverted(bool inverted);
    qreal pixelRatio() const;

   signals:
    void radiusChanged();
    void colorChanged();
    void invertedChanged();
    void pixelRatioChanged();

   protected:
    QSGNode* updatePaintNode(QSGNode* old_node, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& new_geometry, const QRectF& old_geometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

   private:
    qreal radius_ = 0;
    QColor color_ = Qt::white;
    bool inverted_ = false;
    ContinuousBorder border_;
};

}  // namespace niratan::ui
