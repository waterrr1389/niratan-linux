// SPDX-License-Identifier: GPL-3.0-or-later

#include "video_lookup_fixture.h"

namespace niratan::test {

using namespace video_lookup;
using niratan::viewmodels::MiningViewModel;

bool VideoLookupFixture::open_window(bool action_bar) {
    // The previous root restores the environment when it dies, so it goes first.
    root_.reset();
    root_ = std::make_unique<niratan::test::TempDataRoot>();
    if (!root_->isValid() || !import_dictionary(root_->path())) {
        return false;
    }
    auto store = niratan::settings::SettingsStore::create();
    if (!store) {
        return false;
    }
    auto settings = niratan::profiles::default_reader_settings();
    settings.popup_action_bar = action_bar;
    if (store->save_active_reader(settings) != niratan::settings::StoreError::none) {
        return false;
    }
    const QString video = QDir(root_->path()).filePath(QStringLiteral("Alpha.mkv"));
    QFile file(video);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write("x");
    file.close();

    engine_ = std::make_unique<QQmlApplicationEngine>();
    engine_->load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    if (engine_->rootObjects().isEmpty()) {
        return false;
    }
    window_ = qobject_cast<QQuickWindow*>(engine_->rootObjects().constFirst());
    if (window_ == nullptr ||
        !QMetaObject::invokeMethod(
            window_, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))) ||
        !QTest::qWaitForWindowExposed(window_)) {
        return false;
    }
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    lookup_ = nullptr;
    for (QObject* object : window_->findChildren<QObject*>()) {
        if (object->inherits("niratan::viewmodels::PlayerLookupViewModel")) {
            lookup_ = object;
        }
    }
    if (mpv == nullptr || lookup_ == nullptr) {
        return false;
    }
    const QUrl subtitle =
        QUrl::fromLocalFile(QDir(root_->path()).filePath(QStringLiteral("a.srt")));
    return QMetaObject::invokeMethod(
               mpv, "subtitleDocumentChanged", Q_ARG(QUrl, subtitle),
               Q_ARG(QByteArray, QByteArray("1\n00:00:00,000 --> 00:00:10,000\n星を見る\n")),
               Q_ARG(bool, true)) &&
        QMetaObject::invokeMethod(lookup_, "updatePlayback", Q_ARG(double, 1.0),
                                  Q_ARG(double, 0.0));
}

QList<QQuickItem*> VideoLookupFixture::stack() const {
    QList<QQuickItem*> found;
    const auto collect = [&](auto&& self, QQuickItem* item) -> void {
        if (item->objectName() == QStringLiteral("videoLookupSurface") && shown(item)) {
            found.append(item);
        }
        for (QQuickItem* child : item->childItems()) {
            self(self, child);
        }
    };
    collect(collect, window_->contentItem());
    return found;
}

QQuickItem* VideoLookupFixture::find_named(QQuickItem* root, const QString& name) const {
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

// The page answers through its title: a callback-free read of a popup document.
QString VideoLookupFixture::page_value(QQuickItem* surface, const QString& expression) {
    QQuickItem* view = video_lookup::web_view_in(surface);
    if (view == nullptr) {
        return {};
    }
    const QString token = QStringLiteral("t%1|").arg(++token_);
    QMetaObject::invokeMethod(
        view, "runJavaScript",
        Q_ARG(QString, QStringLiteral("document.title = '%1' + (%2)").arg(token, expression)));
    QString value;
    const bool answered = QTest::qWaitFor(
        [&] {
            const QString title = view->property("title").toString();
            if (!title.startsWith(token)) {
                return false;
            }
            value = title.mid(token.size());
            return true;
        },
        3000);
    return answered ? value : QString();
}

void VideoLookupFixture::click_scene(QPointF point) {
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    QTest::qWait(30);
}

bool VideoLookupFixture::click_popup_word(QQuickItem* surface, const QString& text, QRectF* rect,
                                          bool glossary) {
    QQuickItem* view = video_lookup::web_view_in(surface);
    if (view == nullptr) {
        return false;
    }
    const QString quoted =
        QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact))
            .mid(1)
            .chopped(1);
    const QString script =
        QStringLiteral(R"JS((function() {
        if (typeof window.webkit?.messageHandlers?.textSelected !== 'object') return '';
        const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
        let node;
        while ((node = walker.nextNode())) {
            const at = node.textContent.indexOf(%1);
            if (at < 0 || !(%2)) continue;
            const range = document.createRange();
            range.setStart(node, at);
            range.setEnd(node, at + 1);
            const box = range.getBoundingClientRect();
            return JSON.stringify([box.x, box.y, box.width, box.height]);
        }
        return '';
    })())JS")
            .arg(quoted,
                 glossary ? QStringLiteral("node.parentElement.closest('.glossary-content')")
                          : QStringLiteral("node.parentElement.closest('.entry') && "
                                           "!node.parentElement.closest('.glossary-content')"));
    QJsonArray box;
    const bool found = QTest::qWaitFor(
        [&] {
            box = QJsonDocument::fromJson(page_value(surface, script).toUtf8()).array();
            return box.size() == 4;
        },
        10000);
    if (!found) {
        return false;
    }
    const QPointF origin = view->mapToScene(QPointF(box.at(0).toDouble(), box.at(1).toDouble()));
    const QRectF word(origin, QSizeF(box.at(2).toDouble(), box.at(3).toDouble()));
    if (rect != nullptr) {
        *rect = word;
    }
    click_scene(word.center());
    return true;
}

// A click on the first cue character opens the root popup.
bool VideoLookupFixture::open_root() {
    QQuickItem* row = nullptr;
    if (!QTest::qWaitFor(
            [&] {
                row = find_type(window_->contentItem(), QLatin1StringView("VideoSubtitleText"));
                return row != nullptr && row->isVisible() && row->height() > 0;
            },
            10000)) {
        return false;
    }
    QVariant rect;
    if (!QMetaObject::invokeMethod(row, "characterRect", Q_RETURN_ARG(QVariant, rect),
                                   Q_ARG(QVariant, 0))) {
        return false;
    }
    click_scene(row->mapToScene(rect.toRectF().center()));
    return QTest::qWaitFor([&] { return stack().size() == 1; }, 10000);
}

// The expression of the first entry the card's document shows now.
QString VideoLookupFixture::shown_expression(QQuickItem* surface) {
    return page_value(surface,
                      QStringLiteral("String(window.lookupEntries?.[0]?.expression ?? '')"));
}

// Opens the root card and selects 空 in it; returns the nested step's own
// mining model, or null when the step did not open.
MiningViewModel* VideoLookupFixture::open_nested_step(QQuickItem** card) {
    if (!open_root()) {
        return nullptr;
    }
    *card = stack().first();
    if (!click_popup_word(*card, QStringLiteral("空")) ||
        !QTest::qWaitFor([&] { return shown_expression(*card) == QStringLiteral("空"); }, 10000)) {
        return nullptr;
    }
    return qobject_cast<MiningViewModel*>(mining_of(*card));
}

bool VideoLookupFixture::configure_anki(AnkiStub& stub, const QStringList& fields,
                                        const QList<QPair<QString, QString>>& mappings,
                                        bool allow_dupes) {
    stub.responses["version"] = {{"result", 6}};
    stub.responses["deckNames"] = {{"result", QJsonArray{"Mining"}}};
    stub.responses["modelNames"] = {{"result", QJsonArray{"Lapis"}}};
    stub.model_field_responses["Lapis"] = {{"result", QJsonArray::fromStringList(fields)}};
    const auto data_root = niratan::storage::data_root();
    niratan::profiles::ProfileRepository profiles{data_root};
    niratan::anki::AnkiConfigStore store{data_root, profiles};
    store.settings().transport->url = stub.url();
    store.settings().selected_deck = "Mining";
    store.settings().selected_note_type = "Lapis";
    // A step may be mined again after Back or Forward; the duplicate gate
    // would stop that card before it reaches the stub.
    store.settings().allow_dupes = allow_dupes;
    if (!allow_dupes) {
        // The duplicate gate asks Anki only with the note type's fields.
        std::vector<std::string> names;
        for (const QString& field : fields) {
            names.push_back(field.toStdString());
        }
        store.settings().available_note_types = {{"Lapis", names}};
    }
    for (const auto& [field, value] : mappings) {
        store.settings().field_mappings[field.toStdString()] = value.toStdString();
    }
    return store.save().ok;
}

bool VideoLookupFixture::answer_screenshots(MiningViewModel* mining) {
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    if (mpv == nullptr) {
        return false;
    }
    QObject::connect(mining, &MiningViewModel::screenshotRequested, mining,
                     [mpv](const QString& path) {
                         QFile file(path);
                         if (file.open(QIODevice::WriteOnly)) {
                             file.write(QByteArray("frame"));
                         }
                         file.close();
                         QTimer::singleShot(0, mpv, [mpv, path] {
                             QMetaObject::invokeMethod(mpv, "screenshotSaved",
                                                       Q_ARG(QUrl, QUrl::fromLocalFile(path)),
                                                       Q_ARG(bool, true));
                         });
                     });
    return true;
}

void VideoLookupFixture::close_during_the_duplicate_check(AnkiStub& anki, QQuickItem* card) {
    anki.deferred_action = QStringLiteral("canAddNotesWithErrorDetail");
    anki.requests.clear();
    page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
    QTRY_VERIFY_WITH_TIMEOUT(anki.deferred_socket != nullptr, 5000);
    anki.deferred_action.clear();
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupCloseButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);
}

}  // namespace niratan::test
