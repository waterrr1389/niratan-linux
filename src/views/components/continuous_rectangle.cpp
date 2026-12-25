// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/components/continuous_rectangle.h"

#include <QImage>
#include <QPainter>
#include <QPen>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <memory>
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

// The length of a capsule's cap along a side of `length`: L = n*r/2 keeps
// the tip radius r even as short capsules approach a circle.
double cap_length(double radius, double length) {
    return std::min(kContinuousCornerExponent * radius / 2.0, length / 2.0);
}

// A horizontal cap follows (x/L)^n + (y/r)^2 = 1.
QPainterPath capsule(double width, double height) {
    QPainterPath path;
    const double radius = height / 2.0;
    const double cap = cap_length(radius, width);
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

// How far from each end of a side the outline of continuous_rounded_rect
// curves; between the two it runs straight along that side, and the curves
// keep their form whatever the length between them.
QSizeF outline_reach(const QSizeF& size, double radius) {
    const double half = std::min(size.width(), size.height()) / 2.0;
    const double corner = std::min(radius, half);
    if (corner <= 0.0 || half <= 0.0) {
        return {0.0, 0.0};
    }
    if (corner >= half) {
        const bool upright = size.height() > size.width();
        const double cap = cap_length(half, upright ? size.height() : size.width());
        return upright ? QSizeF(half, cap) : QSizeF(cap, half);
    }
    const double span = std::min(continuous_corner_span(corner), half);
    return {span, span};
}

// One side of ContinuousSlices.
struct SlicedSide {
    int pixels;
    double extent;
    int corner;
};

int whole_pixels(double length, double pixel_ratio) {
    return std::max(1, qRound(length * pixel_ratio));
}

SlicedSide slice_side(double length, double reach, double pixel_ratio) {
    const int whole = whole_pixels(length, pixel_ratio);
    // One straight pixel past the reach, so that filtering inside a corner
    // slice never reads across the curve's end.
    const int corner = reach > 0.0 ? qCeil(reach * pixel_ratio) + 1 : 0;
    const int sliced = 2 * corner + 1;
    if (whole <= sliced) {
        return {whole, length, 0};
    }
    return {sliced, sliced / pixel_ratio, corner};
}

// Where the slices of one side lie on the item and in the texture.
struct SliceStops {
    int count;
    double item[4];
    double texel[4];
};

SliceStops slice_stops(double length, int pixels, int corner, double pixel_ratio) {
    if (corner == 0) {
        return {2, {0.0, length}, {0.0, double(pixels)}};
    }
    const double edge = corner / pixel_ratio;
    return {4,
            {0.0, edge, length - edge, length},
            {0.0, double(corner), double(corner + 1), double(pixels)}};
}

// Holds the texture that its image nodes, one per slice, draw from.
class SlicedNode : public QSGNode {
   public:
    ContinuousSlices slices;
    ContinuousStyle style;
    std::unique_ptr<QSGTexture> texture;
};

}  // namespace

// Match the circular arc at 45 degrees: span * (1 - 2^(-1/n)) = r * inset.
// With n = 3 the curvature starts at zero where the corner meets the edge.
double continuous_corner_span(double radius) {
    return radius * kCircleInset / (1.0 - std::pow(0.5, 1.0 / kContinuousCornerExponent));
}

ContinuousCorner continuous_corner(const QSizeF& size, double radius) {
    const QSizeF reach = outline_reach(size, radius);
    const double half = std::min(size.width(), size.height()) / 2.0;
    if (half <= 0.0 || radius < half) {
        const double exponent =
            reach.width() > 0.0 ? exponent_for(radius, reach.width()) : kContinuousCornerExponent;
        return {reach, exponent, exponent};
    }
    // A capsule's caps curve along the longer side.
    const bool upright = size.height() > size.width();
    const double cap = upright ? reach.height() : reach.width();
    const double exponent = std::max(2.0, 2.0 * cap / half);
    return upright ? ContinuousCorner{reach, 2.0, exponent}
                   : ContinuousCorner{reach, exponent, 2.0};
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

ContinuousSlices continuous_slices(const QSizeF& size, const ContinuousStyle& style,
                                   double pixel_ratio) {
    const double stroke = style.inverted ? 0.0 : style.stroke;
    // With a border the outline is the pen's centre line, half the border in.
    // The pen's join where that line starts to curve reaches half the border
    // further along the side, and a square corner is a border wide.
    const double inset = stroke / 2;
    const QSizeF reach = outline_reach(size.shrunkBy(QMarginsF(inset, inset, inset, inset)),
                                       std::max(0.0, style.radius - inset));
    const SlicedSide x = slice_side(size.width(), reach.width() + stroke, pixel_ratio);
    const SlicedSide y = slice_side(size.height(), reach.height() + stroke, pixel_ratio);
    return {QSize(x.pixels, y.pixels), QSizeF(x.extent, y.extent), x.corner, y.corner, pixel_ratio};
}

ContinuousSlices continuous_whole(const QSizeF& size, double pixel_ratio) {
    return {
        QSize(whole_pixels(size.width(), pixel_ratio), whole_pixels(size.height(), pixel_ratio)),
        size, 0, 0, pixel_ratio};
}

QImage continuous_image(const ContinuousSlices& slices, const ContinuousStyle& style) {
    QImage image(slices.pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    // A sliced side is drawn at the device's own scale, exactly, so that a
    // border of one device pixel is the same pen for every size of corner.
    painter.scale(
        slices.corner_x > 0 ? slices.pixel_ratio : slices.pixels.width() / slices.extent.width(),
        slices.corner_y > 0 ? slices.pixel_ratio : slices.pixels.height() / slices.extent.height());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QRectF bounds(QPointF(0, 0), slices.extent);
    if (style.inverted) {
        QPainterPath mask;
        mask.addRect(bounds);
        mask.addPath(continuous_rounded_rect(bounds, style.radius));
        mask.setFillRule(Qt::OddEvenFill);
        painter.setBrush(style.color);
        painter.drawPath(mask);
        return image;
    }
    // The border lies inside the shape: a pen centred half its width in, on
    // the outline of the shape shrunk by as much. Under a border the fill
    // stops at that centre line, which the pen covers fully, and the pen
    // replaces what it covers: a translucent border shows what is behind the
    // item, as Rectangle's does, and the fill never reaches the border's
    // antialiased outer edge.
    const double inset = style.stroke / 2;
    const double centre_radius = std::max(0.0, style.radius - inset);
    const QPainterPath centre =
        continuous_rounded_rect(bounds.adjusted(inset, inset, -inset, -inset), centre_radius);
    if (style.color.alpha() > 0) {
        painter.setBrush(style.color);
        painter.drawPath(centre);
    }
    if (style.stroke > 0) {
        QPen pen(style.stroke_color, style.stroke);
        // A square outline keeps square corners, as Rectangle's border does.
        pen.setJoinStyle(centre_radius > 0 ? Qt::RoundJoin : Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawPath(centre);
    }
    return image;
}

ContinuousRectangle::ContinuousRectangle(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(&border_, &ContinuousBorder::changed, this, [this] { update(); });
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

qreal ContinuousRectangle::pixelRatio() const {
    return window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
}

void ContinuousRectangle::geometryChange(const QRectF& new_geometry, const QRectF& old_geometry) {
    QQuickItem::geometryChange(new_geometry, old_geometry);
    if (new_geometry.size() != old_geometry.size()) {
        update();
    }
}

void ContinuousRectangle::itemChange(ItemChange change, const ItemChangeData& value) {
    if (change == ItemDevicePixelRatioHasChanged) {
        update();
    }
    QQuickItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) {
        emit pixelRatioChanged();
    }
}

QSGNode* ContinuousRectangle::updatePaintNode(QSGNode* old_node, UpdatePaintNodeData*) {
    auto* node = static_cast<SlicedNode*>(old_node);
    const QSizeF size(width(), height());
    const bool filled = color_.alpha() > 0;
    const double stroke =
        !inverted_ && border_.color().alpha() > 0 ? std::max<qreal>(0, border_.width()) : 0;
    if (size.isEmpty() || (inverted_ ? !filled || radius_ <= 0 : !filled && stroke <= 0)) {
        delete node;
        return nullptr;
    }
    const ContinuousStyle style{radius_, color_, stroke, stroke > 0 ? border_.color() : QColor(),
                                inverted_};
    const double pixel_ratio = window()->effectiveDevicePixelRatio();
    // The software renderer copies an unscaled slice to whole pixels and
    // filters a stretched one, which shows as a seam between the two at a
    // fractional position, so there the image is the whole shape.
    const bool software =
        window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
    const ContinuousSlices slices = software ? continuous_whole(size, pixel_ratio)
                                             : continuous_slices(size, style, pixel_ratio);
    if (node == nullptr) {
        node = new SlicedNode;
    }
    if (!node->texture || node->slices != slices || node->style != style) {
        // The nodes take the new texture here, before the old one goes.
        std::unique_ptr<QSGTexture> texture(window()->createTextureFromImage(
            continuous_image(slices, style), QQuickWindow::TextureHasAlphaChannel));
        for (QSGNode* child = node->firstChild(); child != nullptr; child = child->nextSibling()) {
            static_cast<QSGImageNode*>(child)->setTexture(texture.get());
        }
        node->texture = std::move(texture);
        node->slices = slices;
        node->style = style;
    }

    const SliceStops x =
        slice_stops(size.width(), slices.pixels.width(), slices.corner_x, pixel_ratio);
    const SliceStops y =
        slice_stops(size.height(), slices.pixels.height(), slices.corner_y, pixel_ratio);
    const QSGTexture::Filtering filtering = smooth() ? QSGTexture::Linear : QSGTexture::Nearest;
    QSGNode* next = node->firstChild();
    for (int row = 0; row + 1 < y.count; ++row) {
        for (int column = 0; column + 1 < x.count; ++column) {
            // The stretched slice of a side holds only what lies inside the
            // outline, and where two cross, only the fill.
            const bool stretched_x = x.count == 4 && column == 1;
            const bool stretched_y = y.count == 4 && row == 1;
            if (inverted_ ? stretched_x || stretched_y : !filled && stretched_x && stretched_y) {
                continue;
            }
            auto* image = static_cast<QSGImageNode*>(next);
            if (image == nullptr) {
                image = window()->createImageNode();
                image->setFlag(QSGNode::OwnedByParent);
                image->setTexture(node->texture.get());
                node->appendChildNode(image);
            } else {
                next = image->nextSibling();
            }
            image->setFiltering(filtering);
            image->setRect(QRectF(QPointF(x.item[column], y.item[row]),
                                  QPointF(x.item[column + 1], y.item[row + 1])));
            image->setSourceRect(QRectF(QPointF(x.texel[column], y.texel[row]),
                                        QPointF(x.texel[column + 1], y.texel[row + 1])));
        }
    }
    while (next != nullptr) {
        QSGNode* spare = next;
        next = next->nextSibling();
        delete spare;
    }
    return node;
}

}  // namespace niratan::ui
