// SPDX-License-Identifier: GPL-3.0-or-later
//
// Searches of the Quick item tree shared by the QML and flow tests. Every walk
// is preorder over childItems() and includes the root itself.
//
// - find_type: the first item whose class name starts with `type` (a QML
//   type's C++ class, such as QQuickWebEngineView); the root must not be null.
// - web_view_in: the first QQuickWebEngineView at or below `item`; null for a
//   null item or when there is none.
// - visual_items: every item at or below `root`; empty for a null root.
// - collect_named: appends every item named `name` at or below `item` to
//   `found`; nothing for a null item.
// - items_named: the list collect_named builds from `root`.
// - item_named: the first item named `name` at or below `root`, or null.
// - named: the first visible item named `name` in the window's content, else
//   the first such item whether visible or not, else null.
// - shown: the item is visible, not fully transparent and has a size; its
//   ancestors are not checked.
// - shown_item_named: the first item named `name` that is shown, or null.
// - visual_texts: every non-empty `text` property at or below `root`; empty
//   for a null root. A Repeater's delegates are visual siblings of the
//   Repeater, not QObject children of the page, so childItems() reaches them
//   where QObject::findChildren does not.
// - visible_texts: as visual_texts, skipping every invisible item and what is
//   below it.

#pragma once

#include <QLatin1StringView>
#include <QList>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace niratan::test {

inline QQuickItem* find_type(QQuickItem* item, QLatin1StringView type) {
    if (QLatin1StringView(item->metaObject()->className()).startsWith(type)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = find_type(child, type)) {
            return found;
        }
    }
    return nullptr;
}

inline QQuickItem* web_view_in(QQuickItem* item) {
    if (item == nullptr) {
        return nullptr;
    }
    if (item->inherits("QQuickWebEngineView")) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = web_view_in(child)) {
            return found;
        }
    }
    return nullptr;
}

inline QList<QQuickItem*> visual_items(QQuickItem* root) {
    QList<QQuickItem*> items;
    if (root == nullptr) {
        return items;
    }
    items.append(root);
    for (QQuickItem* child : root->childItems()) {
        items.append(visual_items(child));
    }
    return items;
}

inline void collect_named(QQuickItem* item, const QString& name, QList<QQuickItem*>& found) {
    if (item == nullptr) {
        return;
    }
    if (item->objectName() == name) {
        found.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect_named(child, name, found);
    }
}

inline QList<QQuickItem*> items_named(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> found;
    collect_named(root, name, found);
    return found;
}

inline QQuickItem* item_named(QQuickItem* root, const QString& name) {
    if (root == nullptr) {
        return nullptr;
    }
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = item_named(child, name)) {
            return found;
        }
    }
    return nullptr;
}

inline QQuickItem* named(QQuickWindow* window, const QString& name) {
    QList<QQuickItem*> found;
    collect_named(window ? window->contentItem() : nullptr, name, found);
    for (QQuickItem* item : found) {
        if (item->isVisible()) {
            return item;
        }
    }
    return found.isEmpty() ? nullptr : found.first();
}

inline bool shown(const QQuickItem* item) {
    return item != nullptr && item->isVisible() && item->opacity() > 0 && item->width() > 0 &&
        item->height() > 0;
}

inline QQuickItem* shown_item_named(QQuickItem* root, const QString& name) {
    for (QQuickItem* item : items_named(root, name)) {
        if (shown(item)) {
            return item;
        }
    }
    return nullptr;
}

inline void collect_visual_texts(QQuickItem* item, QStringList& texts) {
    const QVariant text = item->property("text");
    if (text.isValid() && !text.toString().isEmpty()) {
        texts.append(text.toString());
    }
    for (QQuickItem* child : item->childItems()) {
        collect_visual_texts(child, texts);
    }
}

inline QStringList visual_texts(QQuickItem* root) {
    QStringList texts;
    if (root != nullptr) {
        collect_visual_texts(root, texts);
    }
    return texts;
}

inline void collect_visible_texts(QQuickItem* item, QStringList& texts) {
    if (!item->isVisible()) {
        return;
    }
    const QVariant text = item->property("text");
    if (text.isValid() && !text.toString().isEmpty()) {
        texts.append(text.toString());
    }
    for (QQuickItem* child : item->childItems()) {
        collect_visible_texts(child, texts);
    }
}

inline QStringList visible_texts(QQuickItem* root) {
    QStringList texts;
    if (root != nullptr) {
        collect_visible_texts(root, texts);
    }
    return texts;
}

}  // namespace niratan::test
