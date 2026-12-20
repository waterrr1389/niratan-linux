// SPDX-License-Identifier: GPL-3.0-or-later

#include "window_frame.h"

#include "views/components/continuous_rectangle.h"

#include <KWindowShadow>

#include <QEvent>
#include <QGuiApplication>
#include <QImage>
#include <QMargins>
#include <QPainter>
#include <QPainterPath>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <vector>

#include <QtWaylandClient/private/qwaylandwindow_p.h>

namespace niratan::ui {

namespace {

// One horizontal and one vertical box-blur pass over the alpha channel of a
// premultiplied single-colour image; three of them approximate a Gaussian.
void box_blur_alpha(std::vector<float>& alpha, int width, int height, int radius) {
    if (radius < 1) {
        return;
    }
    std::vector<float> line(static_cast<size_t>(std::max(width, height)));
    const float span = static_cast<float>(2 * radius + 1);
    for (int y = 0; y < height; ++y) {
        float sum = 0;
        for (int x = -radius; x <= radius; ++x) {
            sum += alpha[static_cast<size_t>(y * width + std::clamp(x, 0, width - 1))];
        }
        for (int x = 0; x < width; ++x) {
            line[static_cast<size_t>(x)] = sum / span;
            sum += alpha[static_cast<size_t>(y * width + std::min(x + radius + 1, width - 1))];
            sum -= alpha[static_cast<size_t>(y * width + std::max(x - radius, 0))];
        }
        std::copy(line.begin(), line.begin() + width, alpha.begin() + static_cast<long>(y) * width);
    }
    for (int x = 0; x < width; ++x) {
        float sum = 0;
        for (int y = -radius; y <= radius; ++y) {
            sum += alpha[static_cast<size_t>(std::clamp(y, 0, height - 1) * width + x)];
        }
        for (int y = 0; y < height; ++y) {
            line[static_cast<size_t>(y)] = sum / span;
            sum += alpha[static_cast<size_t>(std::min(y + radius + 1, height - 1) * width + x)];
            sum -= alpha[static_cast<size_t>(std::max(y - radius, 0) * width + x)];
        }
        for (int y = 0; y < height; ++y) {
            alpha[static_cast<size_t>(y * width + x)] = line[static_cast<size_t>(y)];
        }
    }
}

QSharedPointer<KWindowShadowTile> tile_of(const QImage& image, const QRect& rect, qreal ratio) {
    QImage part = image.copy(QRect(rect.topLeft() * ratio, rect.size() * ratio));
    part.setDevicePixelRatio(ratio);
    auto tile = QSharedPointer<KWindowShadowTile>::create();
    tile->setImage(part);
    return tile;
}

}  // namespace

WindowFrame::WindowFrame(QObject* parent) : QObject(parent) {
    connect(this, &WindowFrame::lookChanged, this, [this] {
        tiles_.clear();
        if (shadow_requested_) {
            detachShadow();
            attachShadow();
        }
    });
}

WindowFrame::~WindowFrame() {
    if (window_ != nullptr) {
        window_->removeEventFilter(this);
    }
}

void WindowFrame::setWindow(QQuickWindow* window) {
    if (window_ == window) {
        return;
    }
    if (window_ != nullptr) {
        window_->removeEventFilter(this);
        disconnect(window_, nullptr, this, nullptr);
    }
    detachShadow();
    window_ = window;
    if (window_ != nullptr) {
        window_->installEventFilter(this);
        connect(window_, &QWindow::visibilityChanged, this, &WindowFrame::update);
        connect(window_, &QWindow::visibleChanged, this, &WindowFrame::update);
    }
    emit windowChanged();
    update();
}

void WindowFrame::setWanted(bool wanted) {
    if (wanted_ == wanted) {
        return;
    }
    wanted_ = wanted;
    emit wantedChanged();
    update();
}

void WindowFrame::setActive(bool active) {
    if (active_ == active) {
        return;
    }
    active_ = active;
    emit activeChanged();
    // The other tile set: the shadow is recreated with it.
    if (shadow_requested_) {
        detachShadow();
        attachShadow();
    }
}

bool WindowFrame::eventFilter(QObject* watched, QEvent* event) {
    if (watched == window_) {
        switch (event->type()) {
            case QEvent::Resize:
            case QEvent::Expose:
            case QEvent::WindowStateChange:
                readTiled();
                break;
            case QEvent::PlatformSurface:
                // A new native surface has no shadow: attach it again.
                if (shadow_requested_) {
                    detachShadow();
                    attachShadow();
                }
                break;
            default:
                break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void WindowFrame::readTiled() {
    bool tiled = false;
    if (window_ != nullptr &&
        QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        if (auto* wayland = dynamic_cast<QtWaylandClient::QWaylandWindow*>(window_->handle())) {
            tiled = wayland->toplevelWindowTilingStates() !=
                QtWaylandClient::QWaylandWindow::WindowNoState;
        }
    }
    if (tiled_ != tiled) {
        tiled_ = tiled;
        emit tiledChanged();
    }
    update();
}

void WindowFrame::update() {
    const bool framed = wanted_ && window_ != nullptr && window_->isVisible() &&
        window_->visibility() == QWindow::Windowed && !tiled_;
    if (framed_ != framed) {
        framed_ = framed;
        emit framedChanged();
    }
    if (framed_ && !shadow_requested_) {
        attachShadow();
    } else if (!framed_ && shadow_requested_) {
        detachShadow();
    }
}

// How far the shadow reaches outside the window on every side.
int WindowFrame::extent() const {
    return static_cast<int>(std::ceil(blur_ + std::abs(offset_)));
}

// How far a corner tile reaches into the window: past the continuous corner's
// span along each edge and the blur's falloff around it.
int WindowFrame::reach() const {
    return static_cast<int>(std::ceil(continuous_corner_span(radius_) + blur_));
}

WindowFrame::Tiles WindowFrame::tilesFor(qreal opacity, qreal ratio) {
    const QString key =
        QStringLiteral("%1/%2/%3").arg(color_.name(QColor::HexArgb)).arg(opacity).arg(ratio);
    const auto cached = tiles_.constFind(key);
    if (cached != tiles_.constEnd()) {
        return *cached;
    }

    // The window's outline (a rounded square as wide as two corners and one
    // middle pixel) at `extent` from every edge; the shadow is that outline
    // moved down by `offset`, blurred, and cut away where the window lies, so
    // its transparent corners show the shadow and not the window's own area.
    const int margin = extent();
    const int corner = reach();
    const int side = 2 * margin + 2 * corner + 1;
    const int pixels = static_cast<int>(std::ceil(side * ratio));
    const QRectF outline(margin, margin, 2 * corner + 1, 2 * corner + 1);

    QImage shape(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    shape.fill(Qt::transparent);
    {
        QPainter painter(&shape);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(ratio, ratio);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawPath(continuous_rounded_rect(outline.translated(0, offset_), radius_));
    }
    std::vector<float> alpha(static_cast<size_t>(pixels) * static_cast<size_t>(pixels));
    for (int y = 0; y < pixels; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(shape.constScanLine(y));
        for (int x = 0; x < pixels; ++x) {
            alpha[static_cast<size_t>(y * pixels + x)] =
                static_cast<float>(qAlpha(row[x])) / 255.0F;
        }
    }
    const int pass = std::max(1, static_cast<int>(std::lround(blur_ * ratio / 3.0)));
    for (int round = 0; round < 3; ++round) {
        box_blur_alpha(alpha, pixels, pixels, pass);
    }

    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    // The colour gives the hue; the opacity alone gives the strength.
    const auto strength = static_cast<float>(opacity);
    for (int y = 0; y < pixels; ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < pixels; ++x) {
            const int a =
                std::clamp(static_cast<int>(std::lround(alpha[static_cast<size_t>(y * pixels + x)] *
                                                        strength * 255.0F)),
                           0, 255);
            row[x] = qPremultiply(qRgba(color_.red(), color_.green(), color_.blue(), a));
        }
    }
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(ratio, ratio);
        painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawPath(continuous_rounded_rect(outline, radius_));
    }

    const int near = margin + corner;
    const int far = near + 1;
    Tiles tiles{
        tile_of(image, QRect(0, 0, near, near), ratio),      // top left
        tile_of(image, QRect(near, 0, 1, near), ratio),      // top
        tile_of(image, QRect(far, 0, near, near), ratio),    // top right
        tile_of(image, QRect(far, near, near, 1), ratio),    // right
        tile_of(image, QRect(far, far, near, near), ratio),  // bottom right
        tile_of(image, QRect(near, far, 1, near), ratio),    // bottom
        tile_of(image, QRect(0, far, near, near), ratio),    // bottom left
        tile_of(image, QRect(0, near, near, 1), ratio),      // left
    };
    tiles_.insert(key, tiles);
    return tiles;
}

void WindowFrame::attachShadow() {
    if (window_ == nullptr) {
        return;
    }
    const Tiles tiles =
        tilesFor(active_ ? active_opacity_ : inactive_opacity_, window_->devicePixelRatio());
    shadow_ = std::make_unique<KWindowShadow>();
    shadow_->setTopLeftTile(tiles[0]);
    shadow_->setTopTile(tiles[1]);
    shadow_->setTopRightTile(tiles[2]);
    shadow_->setRightTile(tiles[3]);
    shadow_->setBottomRightTile(tiles[4]);
    shadow_->setBottomTile(tiles[5]);
    shadow_->setBottomLeftTile(tiles[6]);
    shadow_->setLeftTile(tiles[7]);
    const int margin = extent();
    shadow_->setPadding(QMargins(margin, margin, margin, margin));
    shadow_->setWindow(window_);
    shadow_->create();
    if (!shadow_requested_) {
        shadow_requested_ = true;
        emit shadowRequestedChanged();
    }
}

void WindowFrame::detachShadow() {
    if (shadow_ != nullptr) {
        shadow_->destroy();
        shadow_.reset();
    }
    if (shadow_requested_) {
        shadow_requested_ = false;
        emit shadowRequestedChanged();
    }
}

}  // namespace niratan::ui
