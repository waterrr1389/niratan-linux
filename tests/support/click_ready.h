// SPDX-License-Identifier: GPL-3.0-or-later
//
// Waits for what a user waits for before a click.
//
// - click_shield_idle: no SecondClickShield at or below `root` holds clicks
//   back.
// - wait_until_clickable: the window has drawn `item` enabled, fully opaque and
//   at rest, and no shield of the window holds clicks back. An item that has
//   just become visible is laid out only with the next frame; until then its
//   siblings may lie over it.

#pragma once

#include "quick_items.h"

#include <QDeadlineTimer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QSignalSpy>
#include <QTest>

namespace niratan::test {

inline bool click_shield_idle(QQuickItem* root) {
    for (const QQuickItem* item : visual_items(root)) {
        if (!QLatin1StringView(item->metaObject()->className())
                 .startsWith(QLatin1StringView("SecondClickShield"))) {
            continue;
        }
        for (const QQuickItem* spot : item->childItems()) {
            if (spot->property("enabled").toBool()) {
                return false;
            }
        }
    }
    return true;
}

inline bool wait_until_clickable(QQuickItem* item) {
    if (item == nullptr || item->window() == nullptr) {
        return false;
    }
    QQuickWindow* window = item->window();
    const auto fully_shown = [item] {
        for (const QQuickItem* current = item; current != nullptr;
             current = current->parentItem()) {
            if (!current->isVisible() || current->opacity() < 1) {
                return false;
            }
        }
        return item->isEnabled();
    };
    QSignalSpy frames(window, &QQuickWindow::frameSwapped);
    QRectF drawn;
    int at_rest = 0;
    const QDeadlineTimer deadline(10000);
    while (!deadline.hasExpired()) {
        frames.clear();
        window->update();
        if (!QTest::qWaitFor([&] { return !frames.isEmpty(); }, deadline)) {
            return false;
        }
        const QRectF place = item->mapRectToScene(item->boundingRect());
        const bool same =
            place == drawn && fully_shown() && click_shield_idle(window->contentItem());
        drawn = place;
        // The first frame may have been under way before the item changed.
        at_rest = same ? at_rest + 1 : 0;
        if (at_rest == 2) {
            return true;
        }
    }
    return false;
}

}  // namespace niratan::test
