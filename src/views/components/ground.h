// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a control lies on. GlassPlate sets `Ground.glass` on itself; every item
// inside inherits it, whatever lies between, as a Material style inherits its
// theme. Kit controls take their fills from Theme.fills(Ground.glass), so no
// page passes the ground on.

#pragma once

#include <QQuickAttachedPropertyPropagator>
#include <QtQmlIntegration>

namespace niratan::ui {

class Ground : public QQuickAttachedPropertyPropagator {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Ground is an attached type")
    QML_ATTACHED(Ground)

    // Whether the item lies on a panel that is showing glass.
    Q_PROPERTY(bool glass READ glass WRITE setGlass NOTIFY glassChanged)

   public:
    explicit Ground(QObject* parent = nullptr);

    static Ground* qmlAttachedProperties(QObject* object) { return new Ground(object); }

    bool glass() const { return glass_; }
    // Sets it for this item and what it holds; no longer inherited here.
    void setGlass(bool glass);

   signals:
    void glassChanged();

   protected:
    void attachedParentChange(QQuickAttachedPropertyPropagator* new_parent,
                              QQuickAttachedPropertyPropagator* old_parent) override;

   private:
    void apply(bool glass);

    bool glass_ = false;
    bool own_ = false;
};

}  // namespace niratan::ui
