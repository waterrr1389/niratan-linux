// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glass GlassPlate.qml draws; views use the plate.
//
// It reads a texture of what lies beneath. Three small passes copy the strip
// under the surface, soften it and take its brightness, and the surface is
// drawn from those. The passes run only in a frame where the texture or the
// surface's place over it changed and never request a frame themselves. A
// hidden surface does nothing.
//
// The texture is `backdrop` itself where that is a texture provider whose
// texture fills the item (MpvItem, GlassBackdrop), and else `capture`, which
// the owner keeps on `backdropRect` of the backdrop.

#pragma once

#include <QColor>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QTimer>
#include <QtQmlIntegration>

namespace niratan::ui {

class LiquidGlass : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickItem* backdrop READ backdrop WRITE setBackdrop NOTIFY changed)
    Q_PROPERTY(QQuickItem* capture READ capture WRITE setCapture NOTIFY changed)
    // Whether the backdrop is read directly, so nothing has to be captured.
    Q_PROPERTY(bool readsBackdrop READ readsBackdrop NOTIFY changed)
    // Where the surface lies on the backdrop, in the backdrop's coordinates;
    // followed in every frame while the surface shows, whatever moved it.
    Q_PROPERTY(QRectF backdropRect READ backdropRect NOTIFY backdropRectChanged)
    // Half the detail in the passes and none of the clear picture in the
    // middle, for large surfaces near the tinted end; those keep the theme's
    // side, so their brightness is not measured.
    Q_PROPERTY(bool coarse MEMBER coarse_ NOTIFY changed)
    Q_PROPERTY(qreal radius MEMBER radius_ NOTIFY changed)
    // 1 for dark glass under light controls, 0 for the reverse; between them
    // the two are mixed.
    Q_PROPERTY(qreal dark MEMBER dark_ NOTIFY changed)
    // How bright the picture under the surface was a moment ago, 0..1, or -1
    // before the first measurement.
    Q_PROPERTY(qreal brightness READ brightness NOTIFY brightnessChanged)
    Q_PROPERTY(QColor tint MEMBER tint_ NOTIFY changed)
    // From 0, clear, to 1, tinted: frosted and strong in contrast.
    Q_PROPERTY(qreal tinting MEMBER tinting_ NOTIFY changed)
    // Whether the glass is curved from edge to edge instead of a flat pane.
    Q_PROPERTY(bool drop MEMBER drop_ NOTIFY changed)
    // 0 while the surface is a drop still curved to its middle, 1 at rest; a
    // spring may pass 1.
    Q_PROPERTY(qreal form MEMBER form_ NOTIFY changed)
    // Where the glass bulges under a press, and how far, 0..1.
    Q_PROPERTY(QPointF press MEMBER press_ NOTIFY changed)
    Q_PROPERTY(qreal pressStrength MEMBER press_strength_ NOTIFY changed)
    // False with the software renderer or when the shaders cannot be used;
    // the owner of the surface then draws a plain one.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

   public:
    explicit LiquidGlass(QQuickItem* parent = nullptr);

    QQuickItem* backdrop() const { return backdrop_; }
    void setBackdrop(QQuickItem* backdrop);
    QQuickItem* capture() const { return capture_; }
    void setCapture(QQuickItem* capture);
    bool readsBackdrop() const { return backdrop_ != nullptr && backdrop_->isTextureProvider(); }
    QRectF backdropRect() const { return backdrop_rect_; }
    bool available() const { return renderer_ready_ && !failed_; }

    qreal brightness() const { return brightness_; }

   signals:
    void changed();
    void availableChanged();
    void backdropRectChanged();
    void brightnessChanged();

   protected:
    QSGNode* updatePaintNode(QSGNode* old_node, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& new_geometry, const QRectF& old_geometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

   private:
    void check_renderer();
    void follow();
    void set_brightness(double brightness);
    Q_INVOKABLE void report_failure();

    QPointer<QQuickItem> backdrop_;
    QPointer<QQuickItem> capture_;
    QRectF backdrop_rect_;
    bool coarse_ = false;
    qreal radius_ = 0;
    qreal dark_ = 0;
    qreal brightness_ = -1;
    QColor tint_ = Qt::transparent;
    qreal tinting_ = 0.5;
    bool drop_ = false;
    qreal form_ = 1;
    QPointF press_;
    qreal press_strength_ = 0;
    // Brings the frame that collects a measurement when nothing else does.
    QTimer meter_frame_;
    QMetaObject::Connection window_frames_;
    bool renderer_ready_ = false;
    bool failed_ = false;
};

}  // namespace niratan::ui
