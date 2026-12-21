// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared outline for rounded QML surfaces, window frames and shadows.
// ContinuousRectangle paints an inset border and antialiased fill even on
// the software backend. At half the shorter side the radius is capped and
// the outline switches to a capsule, which can show during radius animation.

#pragma once

#include <QColor>
#include <QPainterPath>
#include <QQuickPaintedItem>
#include <QRectF>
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

// The outline of `rect` with continuous corners of `radius`, clockwise from
// the top edge, as a closed polygon fine enough to read as a curve at any
// device pixel ratio up to 4.
QPainterPath continuous_rounded_rect(const QRectF& rect, double radius);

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

class ContinuousRectangle : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(niratan::ui::ContinuousBorder* border READ border CONSTANT)
    // Inverted mode fills only the corners outside the outline, without a border.
    Q_PROPERTY(bool inverted READ inverted WRITE setInverted NOTIFY invertedChanged)

   public:
    explicit ContinuousRectangle(QQuickItem* parent = nullptr);

    qreal radius() const { return radius_; }
    void setRadius(qreal radius);
    QColor color() const { return color_; }
    void setColor(const QColor& color);
    ContinuousBorder* border() { return &border_; }
    bool inverted() const { return inverted_; }
    void setInverted(bool inverted);

    void paint(QPainter* painter) override;

   signals:
    void radiusChanged();
    void colorChanged();
    void invertedChanged();

   private:
    qreal radius_ = 0;
    QColor color_ = Qt::white;
    bool inverted_ = false;
    ContinuousBorder border_;
};

}  // namespace niratan::ui
