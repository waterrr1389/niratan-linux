// SPDX-License-Identifier: GPL-3.0-or-later
//
// The real VideoWindow the video lookup tests drive: a window with one
// subtitle cue and a test dictionary, the lookup card stack, callback-free
// reads of a popup document, real clicks on its words and the Anki settings
// a mine needs. Each test class derives from VideoLookupFixture.

#pragma once

#include "models/profiles/reader_settings.h"
#include "services/anki/anki_config.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "viewmodels/anki/mining_view_model.h"
#include "../dictionary/yomitan_fixture.h"
#include "anki_stub.h"
#include "data_root.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>
#include <QTimer>
#include <QUrl>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>

namespace niratan::test {

namespace video_lookup {

using niratan::test::find_type;

inline QQuickItem* web_view_in(QQuickItem* item) {
    for (QQuickItem* child : item->childItems()) {
        if (child->inherits("QQuickWebEngineView")) {
            return child;
        }
    }
    return nullptr;
}

inline QObject* popup_model_of(QQuickItem* surface) {
    return surface->property("popupModel").value<QObject*>();
}

// The MiningViewModel of the step the card shows: the card's own at the root
// step, the step's own at a nested one, as each child popup had one
// (VideoPlayerScreen.popupView keeps one provider per popup).
inline QObject* mining_of(QQuickItem* surface) {
    return surface->property("activeMining").value<QObject*>();
}

inline QRectF scene_rect_of(QQuickItem* item) {
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

inline bool shown(QQuickItem* item) {
    for (QQuickItem* current = item; current != nullptr; current = current->parentItem()) {
        if (!current->isVisible() || current->opacity() <= 0.0) {
            return false;
        }
    }
    return item != nullptr && item->width() > 0 && item->height() > 0;
}

// 星 shows a glossary naming 空, which has an entry of its own.
inline bool import_dictionary(const QString& folder) {
    const auto zip = std::filesystem::path(folder.toStdString()) / "dictionary.zip";
    niratan::test::write_stored_zip(
        zip,
        {{QStringLiteral("index.json"), niratan::test::minimal_index(QStringLiteral("Probe"))},
         {QStringLiteral("term_bank_1.json"),
          QByteArray(R"([["星","ほし","","n",0,["star","空の星座"],1,""],)"
                     R"(["空","そら","","n",0,["sky"],2,""],)"
                     R"(["座","ざ","","n",0,["seat"],3,""]])")}});
    return niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
        .import_zip(zip)
        .ok;
}

}  // namespace video_lookup

class VideoLookupFixture : public QObject {
   protected:
    bool open_window(bool action_bar);
    QList<QQuickItem*> stack() const;
    QQuickItem* find_named(QQuickItem* root, const QString& name) const;
    QString page_value(QQuickItem* surface, const QString& expression);
    bool click_popup_word(QQuickItem* surface, const QString& text, QRectF* rect = nullptr,
                          bool glossary = true);
    bool configure_anki(AnkiStub& stub, const QStringList& fields,
                        const QList<QPair<QString, QString>>& mappings, bool allow_dupes = true);
    void click_scene(QPointF point);
    bool open_root();
    QString shown_expression(QQuickItem* surface);
    niratan::viewmodels::MiningViewModel* open_nested_step(QQuickItem** card);
    // Answers each screenshot `mining` requests as mpv does: writes a still
    // and reports it saved. False without the window's MpvItem.
    bool answer_screenshots(niratan::viewmodels::MiningViewModel* mining);
    // Mines the card's first entry, holds its duplicate check and closes the
    // card while it is held; release_response lets the mine go on.
    void close_during_the_duplicate_check(AnkiStub& anki, QQuickItem* card);

    std::unique_ptr<niratan::test::TempDataRoot> root_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow* window_ = nullptr;
    QObject* lookup_ = nullptr;
    QQuickItem* subtitle_row_ = nullptr;
    int token_ = 0;
};

}  // namespace niratan::test
