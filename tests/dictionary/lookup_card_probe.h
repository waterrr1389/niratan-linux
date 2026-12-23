// SPDX-License-Identifier: GPL-3.0-or-later
//
// Probes the nested lookup tests share to read and drive a lookup card in a
// real window: item lookup by object name, visibility, a callback-free read
// of a popup document through its title, the scene rect of a glossary word
// and mining the first entry through the popup's own script into AnkiStub.
//
// page_value and glossary_word_rect take a token counter the test keeps, so
// each read waits for its own answer. A null view reads as an empty string;
// glossary_word_rect then waits out its 10000 ms and gives std::nullopt.

#pragma once

#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMetaObject>
#include <QPointF>
#include <QQuickItem>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTest>

#include <algorithm>
#include <optional>

#include "anki_stub.h"

namespace niratan::test {

inline bool shown(QQuickItem* item) {
    for (QQuickItem* current = item; current != nullptr; current = current->parentItem()) {
        if (!current->isVisible() || current->opacity() <= 0.0) {
            return false;
        }
    }
    return item != nullptr && item->width() > 0 && item->height() > 0;
}

inline QQuickItem* find_named(QQuickItem* root, const QString& name) {
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = find_named(child, name)) {
            return found;
        }
    }
    return nullptr;
}

// Every shown item under `root` named `name`, depth first, parents before
// their children.
inline QList<QQuickItem*> shown_named(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> found;
    const auto collect = [&](auto&& self, QQuickItem* item) -> void {
        if (item->objectName() == name && shown(item)) {
            found.append(item);
        }
        for (QQuickItem* child : item->childItems()) {
            self(self, child);
        }
    };
    collect(collect, root);
    return found;
}

// A callback-free read of a document: the page answers through its title.
inline QString page_value(QQuickItem* view, const QString& expression, int& token_counter) {
    if (view == nullptr) {
        return {};
    }
    const QString token = QStringLiteral("t%1|").arg(++token_counter);
    // Evaluated once per document, as an expression may act and not only read.
    const QString script =
        QStringLiteral("if (!document.title.startsWith('%1')) document.title = '%1' + (%2)")
            .arg(token, expression);
    QString value;
    const auto answered = [&] {
        const QString title = view->property("title").toString();
        if (!title.startsWith(token)) {
            return false;
        }
        value = title.mid(token.size());
        return true;
    };
    // A script sent while a fresh card's document still loads is dropped, so
    // the read is sent again until one answers.
    const QDeadlineTimer deadline(3000);
    while (!deadline.hasExpired()) {
        QMetaObject::invokeMethod(view, "runJavaScript", Q_ARG(QString, script));
        if (QTest::qWaitFor(answered,
                            QDeadlineTimer(std::min<qint64>(100, deadline.remainingTime())))) {
            return value;
        }
    }
    return {};
}

// The scene rect of the first character of `text` in a glossary of `view`,
// once the popup's selection bridge is ready.
inline std::optional<QRectF> glossary_word_rect(QQuickItem* view, const QString& text,
                                                int& token_counter) {
    const QString quoted =
        QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact))
            .mid(1)
            .chopped(1);
    const QString script = QStringLiteral(R"JS((function() {
        if (typeof window.webkit?.messageHandlers?.textSelected !== 'object') return '';
        const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
        let node;
        while ((node = walker.nextNode())) {
            const at = node.textContent.indexOf(%1);
            if (at < 0 || !node.parentElement.closest('.glossary-content')) continue;
            const range = document.createRange();
            range.setStart(node, at);
            range.setEnd(node, at + 1);
            const box = range.getBoundingClientRect();
            return JSON.stringify([box.x, box.y, box.width, box.height]);
        }
        return '';
    })())JS")
                               .arg(quoted);
    QJsonArray box;
    if (!QTest::qWaitFor(
            [&] {
                box = QJsonDocument::fromJson(page_value(view, script, token_counter).toUtf8())
                          .array();
                return box.size() == 4;
            },
            10000)) {
        return std::nullopt;
    }
    const QPointF origin = view->mapToScene(QPointF(box.at(0).toDouble(), box.at(1).toDouble()));
    return QRectF(origin, QSizeF(box.at(2).toDouble(), box.at(3).toDouble()));
}

// The popup's own mining script posts the card; the stub keeps the addNote.
inline QJsonObject mine_entry_at_zero(QQuickItem* view, AnkiStub& anki) {
    anki.requests.clear();
    QMetaObject::invokeMethod(view, "runJavaScript",
                              Q_ARG(QString, QStringLiteral("mineEntryAtIndex(0);")));
    if (!QTest::qWaitFor([&] { return anki.actions().contains(QStringLiteral("addNote")); },
                         10000)) {
        return {};
    }
    return anki.params(QStringLiteral("addNote")).value(QStringLiteral("note")).toObject();
}

}  // namespace niratan::test
