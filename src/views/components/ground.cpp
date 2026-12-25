// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/components/ground.h"

namespace niratan::ui {

Ground::Ground(QObject* parent) : QQuickAttachedPropertyPropagator(parent) {
    initialize();
}

void Ground::setGlass(bool glass) {
    own_ = true;
    apply(glass);
}

void Ground::apply(bool glass) {
    if (glass == glass_) {
        return;
    }
    glass_ = glass;
    for (QQuickAttachedPropertyPropagator* child : attachedChildren()) {
        if (auto* ground = qobject_cast<Ground*>(child); ground != nullptr && !ground->own_) {
            ground->apply(glass);
        }
    }
    emit glassChanged();
}

void Ground::attachedParentChange(QQuickAttachedPropertyPropagator* new_parent,
                                  QQuickAttachedPropertyPropagator*) {
    if (!own_) {
        const auto* ground = qobject_cast<Ground*>(new_parent);
        apply(ground != nullptr && ground->glass_);
    }
}

}  // namespace niratan::ui
