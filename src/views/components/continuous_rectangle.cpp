// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/components/continuous_rectangle.h"

#include <QPainter>
#include <QPen>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace niratan::ui {

namespace {

// How far a circular corner of radius 1 lies in from the vertex along each
// edge at 45 degrees: 1 - 1/sqrt 2.
constexpr double kCircleInset = 1.0 - std::numbers::sqrt2 / 2.0;

// The exponent that puts the 45-degree point of a corner spanning `span`
// where a circular arc of `radius` puts it; 2 (a circle) when the span is
// the radius.
double exponent_for(double radius, double span) {
    if (span >= continuous_corner_span(radius)) {
        return kContinuousCornerExponent;
    }
    const double exponent = -std::numbers::ln2 / std::log(1.0 - radius * kCircleInset / span);
    return std::clamp(exponent, 2.0, kContinuousCornerExponent);
}

// One quadrant of X^n + Y^n = 1, from (0, 1) to (1, 0). Each half is sampled
// along the coordinate that changes slowly there, so the points stay evenly
// spread near the edges where the curve is flattest.
std::vector<std::pair<double, double>> quadrant(double exponent, int steps) {
    const double middle = std::pow(0.5, 1.0 / exponent);
    const auto other = [exponent](double value) {
        return std::pow(std::max(0.0, 1.0 - std::pow(value, exponent)), 1.0 / exponent);
    };
    std::vector<std::pair<double, double>> points;
    points.reserve(static_cast<size_t>(2 * steps + 1));
    for (int i = 0; i <= steps; ++i) {
        const double x = middle * i / steps;
        points.emplace_back(x, other(x));
    }
    for (int i = steps - 1; i >= 0; --i) {
        const double y = middle * i / steps;
        points.emplace_back(other(y), y);
    }
    return points;
}

// A horizontal cap follows (x/L)^n + (y/r)^2 = 1. Choosing L = n*r/2
// keeps the tip radius r even as short capsules approach a circle.
QPainterPath capsule(double width, double height) {
    QPainterPath path;
    const double radius = height / 2.0;
    const double cap = std::min(kContinuousCornerExponent * radius / 2.0, width / 2.0);
    const double exponent = std::max(2.0, 2.0 * cap / radius);
    const int steps = std::clamp(static_cast<int>(std::ceil(2.0 * cap)), 16, 128);
    const double right = width - cap;
    // Each end from the top edge round its tip to the bottom one; the left
    // end runs the other way.
    for (const auto& [centre, side] : {std::pair{right, 1.0}, std::pair{cap, -1.0}}) {
        for (int i = 0; i <= steps; ++i) {
            const double t = std::numbers::pi * i / steps;
            const double reach = cap * std::pow(std::abs(std::sin(t)), 2.0 / exponent);
            const QPointF point(centre + side * reach, radius - side * radius * std::cos(t));
            if (path.elementCount() == 0) {
                path.moveTo(point);
            } else {
                path.lineTo(point);
            }
        }
    }
    path.closeSubpath();
    return path;
}

}  // namespace

// Match the circular arc at 45 degrees: span * (1 - 2^(-1/n)) = r * inset.
// With n = 3 the curvature starts at zero where the corner meets the edge.
double continuous_corner_span(double radius) {
    return radius * kCircleInset / (1.0 - std::pow(0.5, 1.0 / kContinuousCornerExponent));
}

double continuous_corner_depth(double radius, double inset) {
    const double span = continuous_corner_span(radius);
    if (radius <= 0.0 || inset >= span) {
        return 0.0;
    }
    const double along = (span - std::max(0.0, inset)) / span;
    return span *
        (1.0 -
         std::pow(1.0 - std::pow(along, kContinuousCornerExponent),
                  1.0 / kContinuousCornerExponent));
}

QPainterPath continuous_rounded_rect(const QRectF& rect, double radius) {
    QPainterPath path;
    const double half = std::min(rect.width(), rect.height()) / 2.0;
    const double corner = std::min(radius, half);
    if (corner <= 0.0 || half <= 0.0) {
        path.addRect(rect);
        return path;
    }
    if (corner >= half) {
        // Built lying along x at the origin, then turned and moved into place.
        const bool upright = rect.height() > rect.width();
        const QPainterPath shape =
            upright ? capsule(rect.height(), rect.width()) : capsule(rect.width(), rect.height());
        const QTransform place = upright ? QTransform(0, 1, 1, 0, rect.left(), rect.top())
                                         : QTransform::fromTranslate(rect.left(), rect.top());
        return place.map(shape);
    }
    const double span = std::min(continuous_corner_span(corner), half);
    // About one segment per logical pixel along each half of the corner,
    // which a 4x display still reads as a curve.
    const int steps = std::clamp(static_cast<int>(std::ceil(span)), 4, 64);
    const auto points = quadrant(exponent_for(corner, span), steps);

    // Each corner's centre lies `span` in from its vertex; `out` points from
    // the centre towards the vertex. Forward runs from the horizontal edge to
    // the vertical one.
    const auto add_corner = [&](QPointF centre, double out_x, double out_y, bool forward) {
        const auto place = [&](const std::pair<double, double>& point) {
            return QPointF(centre.x() + out_x * span * point.first,
                           centre.y() + out_y * span * point.second);
        };
        if (forward) {
            for (const auto& point : points) {
                path.lineTo(place(point));
            }
        } else {
            for (auto it = points.rbegin(); it != points.rend(); ++it) {
                path.lineTo(place(*it));
            }
        }
    };

    const double left = rect.left();
    const double top = rect.top();
    const double right = rect.right();
    const double bottom = rect.bottom();
    path.moveTo(left + span, top);
    add_corner(QPointF(right - span, top + span), 1, -1, true);
    add_corner(QPointF(right - span, bottom - span), 1, 1, false);
    add_corner(QPointF(left + span, bottom - span), -1, 1, true);
    add_corner(QPointF(left + span, top + span), -1, -1, false);
    path.closeSubpath();
    return path;
}

void ContinuousBorder::setWidth(qreal width) {
    if (qFuzzyCompare(width_ + 1, width + 1)) {
        return;
    }
    width_ = width;
    emit changed();
}

void ContinuousBorder::setColor(const QColor& color) {
    if (color_ == color) {
        return;
    }
    color_ = color;
    emit changed();
}

ContinuousRectangle::ContinuousRectangle(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    connect(&border_, &ContinuousBorder::changed, this, [this] { update(); });
    connect(this, &QQuickItem::widthChanged, this, [this] { update(); });
    connect(this, &QQuickItem::heightChanged, this, [this] { update(); });
}

void ContinuousRectangle::setRadius(qreal radius) {
    if (qFuzzyCompare(radius_ + 1, radius + 1)) {
        return;
    }
    radius_ = radius;
    emit radiusChanged();
    update();
}

void ContinuousRectangle::setColor(const QColor& color) {
    if (color_ == color) {
        return;
    }
    color_ = color;
    emit colorChanged();
    update();
}

void ContinuousRectangle::setInverted(bool inverted) {
    if (inverted_ == inverted) {
        return;
    }
    inverted_ = inverted;
    emit invertedChanged();
    update();
}

void ContinuousRectangle::paint(QPainter* painter) {
    const QRectF bounds(0, 0, width(), height());
    if (bounds.isEmpty()) {
        return;
    }
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    if (inverted_) {
        if (color_.alpha() > 0) {
            QPainterPath mask;
            mask.addRect(bounds);
            mask.addPath(continuous_rounded_rect(bounds, radius_));
            mask.setFillRule(Qt::OddEvenFill);
            painter->setBrush(color_);
            painter->drawPath(mask);
        }
        return;
    }
    const qreal stroke = border_.color().alpha() > 0 ? std::max<qreal>(0, border_.width()) : 0;
    // The border lies inside the shape: a pen centred half its width in, on
    // the outline of the shape shrunk by as much. Under a border the fill
    // stops at that centre line, which the pen covers fully, and the pen
    // replaces what it covers: a translucent border shows what is behind the
    // item, as Rectangle's does, and the fill never reaches the border's
    // antialiased outer edge.
    const qreal inset = stroke / 2;
    const qreal centre_radius = std::max<qreal>(0, radius_ - inset);
    const QPainterPath centre =
        continuous_rounded_rect(bounds.adjusted(inset, inset, -inset, -inset), centre_radius);
    if (color_.alpha() > 0) {
        painter->setBrush(color_);
        painter->drawPath(stroke > 0 ? centre : continuous_rounded_rect(bounds, radius_));
    }
    if (stroke > 0) {
        QPen pen(border_.color(), stroke);
        // A square outline keeps square corners, as Rectangle's border does.
        pen.setJoinStyle(centre_radius > 0 ? Qt::RoundJoin : Qt::MiterJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->setCompositionMode(QPainter::CompositionMode_Source);
        painter->drawPath(centre);
    }
}

}  // namespace niratan::ui
