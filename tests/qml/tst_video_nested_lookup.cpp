// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lookups inside the video popup, following the owner decision that departs
// from Features/Popup/PopupPresentationCoordinator.swift (present): a
// selection inside the card looks the text up in the same card as one more
// step of its history, and the card keeps its place. The rest follows
// Features/Video/VideoPlayerScreen.swift (popupView's miningContextProvider),
// Features/Video/VideoLookupCoordinator.swift (dismiss, closeAll,
// shouldResumePlayback), Features/Popup/PopupView.swift (actionBar,
// historyBackButton, historyForwardButton, mineEntry) and
// Features/Video/VideoMiningSelectionResolution.swift (resolve: a provider
// that passes no selection mines the cue's text). Each step mines as the child
// popup it replaces did, through its own MiningViewModel (activeMining).
//
// The real VideoWindow gets a subtitle cue; real mouse events click the cue
// and then a word inside the popup's own document. The card is the
// videoLookupSurface item; its action bar holds lookupBackButton,
// lookupForwardButton and lookupCloseButton.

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

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

using niratan::test::AnkiStub;
using niratan::viewmodels::MiningViewModel;

class VideoNestedLookupTest : public QObject {
    Q_OBJECT

   private slots:
    void a_word_in_a_video_popup_looks_it_up_in_place();
    void closing_after_nested_steps_resumes_only_the_root_pause();
    void a_tap_on_no_word_keeps_the_step();
    void each_step_mines_the_cue_sentence();
    void a_nested_mine_with_a_screenshot_adds_the_card();
    void closing_the_card_keeps_a_nested_pending_mine();
    void closing_the_card_before_a_nested_screenshot_request_keeps_the_mine();
    void closing_the_card_after_a_nested_screenshot_answer_keeps_its_audio_clip();
    void video_popup_chevrons_follow_the_history();
    void closing_a_popup_does_not_reach_the_video();
    void closing_the_window_closes_its_popups();
    void the_first_popup_page_fits_its_card();
    void floating_bar_padding_does_not_reach_the_video();
    void speed_panel_keeps_input_from_the_video();
    void floating_bar_hover_reports();
    void compact_bar_padding_reaches_the_video();

   private:
    bool open_window(bool action_bar);
    QList<QQuickItem*> stack() const;
    QQuickItem* find_named(QQuickItem* root, const QString& name) const;
    QString page_value(QQuickItem* surface, const QString& expression);
    bool click_popup_word(QQuickItem* surface, const QString& text, QRectF* rect = nullptr,
                          bool glossary = true);
    bool configure_anki(AnkiStub& stub, const QStringList& fields,
                        const QList<QPair<QString, QString>>& mappings);
    void click_scene(QPointF point);
    bool open_root();
    QString shown_expression(QQuickItem* surface);
    MiningViewModel* open_nested_step(QQuickItem** card);

    std::unique_ptr<niratan::test::TempDataRoot> root_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow* window_ = nullptr;
    QObject* lookup_ = nullptr;
    QQuickItem* subtitle_row_ = nullptr;
    int token_ = 0;
};

namespace {

QQuickItem* find_type(QQuickItem* item, QLatin1StringView type) {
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

QQuickItem* web_view_in(QQuickItem* item) {
    for (QQuickItem* child : item->childItems()) {
        if (child->inherits("QQuickWebEngineView")) {
            return child;
        }
    }
    return nullptr;
}

QObject* popup_model_of(QQuickItem* surface) {
    return surface->property("popupModel").value<QObject*>();
}

// The MiningViewModel of the step the card shows: the card's own at the root
// step, the step's own at a nested one, as each child popup had one
// (VideoPlayerScreen.popupView keeps one provider per popup).
QObject* mining_of(QQuickItem* surface) {
    return surface->property("activeMining").value<QObject*>();
}

QRectF scene_rect_of(QQuickItem* item) {
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

bool shown(QQuickItem* item) {
    for (QQuickItem* current = item; current != nullptr; current = current->parentItem()) {
        if (!current->isVisible() || current->opacity() <= 0.0) {
            return false;
        }
    }
    return item != nullptr && item->width() > 0 && item->height() > 0;
}

// 星 shows a glossary naming 空, which has an entry of its own.
bool import_dictionary(const QString& folder) {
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

}  // namespace

bool VideoNestedLookupTest::open_window(bool action_bar) {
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

QList<QQuickItem*> VideoNestedLookupTest::stack() const {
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

QQuickItem* VideoNestedLookupTest::find_named(QQuickItem* root, const QString& name) const {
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
QString VideoNestedLookupTest::page_value(QQuickItem* surface, const QString& expression) {
    QQuickItem* view = web_view_in(surface);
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

void VideoNestedLookupTest::click_scene(QPointF point) {
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    QTest::qWait(30);
}

bool VideoNestedLookupTest::click_popup_word(QQuickItem* surface, const QString& text, QRectF* rect,
                                             bool glossary) {
    QQuickItem* view = web_view_in(surface);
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
bool VideoNestedLookupTest::open_root() {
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
QString VideoNestedLookupTest::shown_expression(QQuickItem* surface) {
    return page_value(surface,
                      QStringLiteral("String(window.lookupEntries?.[0]?.expression ?? '')"));
}

// A selection inside the video card looks the word up in the same card: one
// card, new content, one back step; the card keeps its anchor and frame. A
// selection at a middle step drops the forward steps, and one without entries
// changes nothing.
void VideoNestedLookupTest::a_word_in_a_video_popup_looks_it_up_in_place() {
    QVERIFY(open_window(true));
    QVERIFY2(open_root(), "the subtitle click did not open the popup");
    QQuickItem* card = stack().first();
    QObject* model = popup_model_of(card);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("星"), 10000);
    const QRectF frame = scene_rect_of(card);
    const QRectF anchor = card->property("selectionAnchor").toRectF();
    QObject* root_mining = mining_of(card);
    QVERIFY(root_mining != nullptr);

    QVERIFY2(click_popup_word(card, QStringLiteral("空")),
             "the popup document never showed the glossary word");
    QTRY_COMPARE_WITH_TIMEOUT(model->property("backCount").toInt(), 1, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);
    QCOMPARE(stack().size(), qsizetype(1));
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    QCOMPARE(scene_rect_of(card), frame);
    QCOMPARE(card->property("selectionAnchor").toRectF(), anchor);
    QVERIFY(lookup_->property("hasPopup").toBool());
    QVERIFY(mining_of(card) != nullptr && mining_of(card) != root_mining);

    // Back to the root step, then another word there: the forward step goes.
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupBackButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("星"), 10000);
    QCOMPARE(model->property("forwardCount").toInt(), 1);
    QCOMPARE(mining_of(card), root_mining);
    QVERIFY(click_popup_word(card, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("座"), 10000);
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    QCOMPARE(stack().size(), qsizetype(1));

    // "seat" has no Japanese to look up: nothing changes.
    QVERIFY(click_popup_word(card, QStringLiteral("seat")));
    QTest::qWait(300);
    QCOMPARE(shown_expression(card), QStringLiteral("座"));
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(stack().size(), qsizetype(1));
}

// Opens the root card and selects 空 in it; returns the nested step's own
// mining model, or null when the step did not open.
MiningViewModel* VideoNestedLookupTest::open_nested_step(QQuickItem** card) {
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

// B4, B10: VideoLookupCoordinator.dismiss and closeAll: moving through the
// steps never touches playback; closing the card resumes the pause the root
// lookup recorded, once.
void VideoNestedLookupTest::closing_after_nested_steps_resumes_only_the_root_pause() {
    QVERIFY(open_window(true));
    QSignalSpy pause(lookup_, SIGNAL(pauseRequested()));
    QSignalSpy play(lookup_, SIGNAL(playRequested()));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setLookupSettings", Q_ARG(bool, true),
                                      Q_ARG(int, 300)));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setPlaying", Q_ARG(bool, true)));
    QVERIFY(open_root());
    QCOMPARE(pause.size(), 1);
    QQuickItem* card = stack().first();

    QVERIFY(click_popup_word(card, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupBackButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("星"), 10000);
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupForwardButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);
    QTest::qWait(200);
    QCOMPARE(pause.size(), 1);
    QCOMPARE(play.size(), 0);
    QCOMPARE(stack().size(), qsizetype(1));

    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupCloseButton"))).center());
    QTRY_COMPARE(stack().size(), qsizetype(0));
    QTRY_COMPARE(play.size(), 1);
    QVERIFY(!lookup_->property("hasPopup").toBool());
    QCOMPARE(popup_model_of(card)->property("backCount").toInt(), 0);
    QCOMPARE(popup_model_of(card)->property("forwardCount").toInt(), 0);
}

// A click on the popup's Close belongs to the popup: the video stage under
// the card never sees it, so a paused video stays paused (no auto-pause here,
// so the close itself has nothing to resume).
void VideoNestedLookupTest::closing_a_popup_does_not_reach_the_video() {
    QVERIFY(open_window(true));
    QQuickItem* stage = find_type(window_->contentItem(), QLatin1StringView("PlayerStageInput"));
    QVERIFY(stage != nullptr);
    QSignalSpy toggles(stage, SIGNAL(pauseToggleRequested()));
    QSignalSpy play(lookup_, SIGNAL(playRequested()));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setLookupSettings", Q_ARG(bool, false),
                                      Q_ARG(int, 300)));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setPlaying", Q_ARG(bool, false)));
    // No media plays headless, so playbackReady stays false; enable stage taps
    // as a loaded video does. A tap on the bare stage then toggles playback,
    // so the check below is real.
    stage->setProperty("tapsEnabled", true);
    click_scene(QPointF(40, 40));
    QTRY_COMPARE_WITH_TIMEOUT(toggles.size(), 1,
                              QGuiApplication::styleHints()->mouseDoubleClickInterval() + 500);
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200);
    toggles.clear();
    QVERIFY(open_root());
    QTest::qWait(400);
    toggles.clear();

    // The blank middle of the action bar is the card's own chrome.
    QQuickItem* bar = find_named(stack().first(), QStringLiteral("lookupActionBar"));
    QVERIFY(shown(bar));
    click_scene(scene_rect_of(bar).center());
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200);
    QCOMPARE(toggles.size(), 0);
    QCOMPARE(stack().size(), qsizetype(1));

    QQuickItem* close = find_named(stack().first(), QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE(stack().size(), qsizetype(0));
    // Past the double-tap interval, so a single tap would have been reported.
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200);
    QCOMPARE(toggles.size(), 0);
    QCOMPARE(play.size(), 0);
}

// A fresh window fits itself to the video before the first lookup, which
// resizes the hidden popup. The page inside must still take the card's size
// when the popup shows: its viewport is the web view's height.
void VideoNestedLookupTest::the_first_popup_page_fits_its_card() {
    QVERIFY(open_window(true));
    QQuickItem* surface = find_named(window_->contentItem(), QStringLiteral("videoLookupSurface"));
    QVERIFY(surface != nullptr);
    QVERIFY(!shown(surface));
    // Before the first lookup the popup is laid out for the window the clip
    // opened in, then the window fits the video and shrinks.
    window_->resize(1132, 900);
    QTest::qWait(200);
    window_->resize(1132, 637);
    QTest::qWait(200);
    QVERIFY(open_root());
    QQuickItem* view = web_view_in(stack().first());
    QVERIFY(view != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        !page_value(stack().first(), QStringLiteral("window.innerHeight")).isEmpty(), 5000);
    const qreal zoom =
        page_value(stack().first(),
                   QStringLiteral("parseFloat(document.documentElement.style.zoom || '1')"))
            .toDouble();
    QTRY_VERIFY_WITH_TIMEOUT(
        qAbs(page_value(stack().first(), QStringLiteral("window.innerHeight * %1").arg(zoom))
                 .toDouble() -
             view->height()) <= 2,
        5000);
}

// VideoControlsView.floatingControls: the controlDragSurface behind the
// floating bar is hit-testable, so a click on its padding stays on the bar
// and never toggles playback on the stage beneath.
void VideoNestedLookupTest::floating_bar_padding_does_not_reach_the_video() {
    QVERIFY(open_window(true));
    QQuickItem* stage = find_type(window_->contentItem(), QLatin1StringView("PlayerStageInput"));
    QVERIFY(stage != nullptr);
    QQuickItem* bar = find_named(window_->contentItem(), QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    QSignalSpy toggles(stage, SIGNAL(pauseToggleRequested()));
    // No media loads headless: show the chrome and enable stage taps as a
    // loaded video does, so a tap on the bare stage toggles playback.
    stage->setProperty("tapsEnabled", true);
    bar->setProperty("chromeShown", true);
    QTRY_VERIFY(shown(bar));
    QVERIFY(!bar->property("compactLayout").toBool());
    const qint64 interval = QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200;
    click_scene(QPointF(40, 40));
    QTRY_COMPARE_WITH_TIMEOUT(toggles.size(), 1, interval + 300);
    QTest::qWait(interval);
    toggles.clear();

    const QRectF frame = scene_rect_of(bar);
    click_scene(QPointF(frame.left() + 4, frame.center().y()));
    QTest::qWait(interval);
    QCOMPARE(toggles.size(), 0);
}

// The speed panel hangs above the floating bar over the stage. A click on its
// padding stays on the panel instead of toggling playback, and a wheel over it
// does not change the volume.
void VideoNestedLookupTest::speed_panel_keeps_input_from_the_video() {
    QVERIFY(open_window(true));
    QQuickItem* stage = find_type(window_->contentItem(), QLatin1StringView("PlayerStageInput"));
    QVERIFY(stage != nullptr);
    QQuickItem* bar = find_named(window_->contentItem(), QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    QObject* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);
    QSignalSpy toggles(stage, SIGNAL(pauseToggleRequested()));
    QSignalSpy volume(mpv, SIGNAL(volumeChanged()));
    stage->setProperty("tapsEnabled", true);
    bar->setProperty("chromeShown", true);
    QTRY_VERIFY(shown(bar));
    const qint64 interval = QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200;
    const auto wheel_at = [&](QPointF point) {
        QWheelEvent event(point, window_->mapToGlobal(point), QPoint(), QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window_, &event);
    };
    // On the bare stage the click toggles playback and the wheel sets the
    // volume, so the checks below are real.
    click_scene(QPointF(40, 40));
    QTRY_COMPARE_WITH_TIMEOUT(toggles.size(), 1, interval + 300);
    QTest::qWait(interval);
    toggles.clear();
    mpv->setProperty("volume", 50.0);
    volume.clear();
    wheel_at(QPointF(40, 40));
    QTRY_COMPARE(volume.size(), 1);
    volume.clear();

    bar->setProperty("speedPanelOpen", true);
    QQuickItem* panel = find_named(window_->contentItem(), QStringLiteral("speedPanel"));
    QTRY_VERIFY(panel != nullptr && shown(panel));
    const QRectF frame = scene_rect_of(panel);
    const QPointF padding(frame.left() + 4, frame.center().y());
    click_scene(padding);
    QTest::qWait(interval);
    QCOMPARE(toggles.size(), 0);
    wheel_at(padding);
    QTest::qWait(200);
    QCOMPARE(volume.size(), 0);

    // The panel still reports hover, which keeps the chrome shown under it.
    QSignalSpy panel_hover(bar, SIGNAL(speedPanelHoverChanged(bool)));
    QTest::mouseMove(window_, QPoint(40, 40));
    QTest::mouseMove(window_, frame.center().toPoint());
    QTRY_VERIFY(!panel_hover.isEmpty());
    QVERIFY(panel_hover.last().first().toBool());
}

// Hovering the floating bar reports it, which keeps the chrome shown under
// the pointer; the bar's input shield must not swallow that report.
void VideoNestedLookupTest::floating_bar_hover_reports() {
    QVERIFY(open_window(true));
    QQuickItem* bar = find_named(window_->contentItem(), QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    bar->setProperty("chromeShown", true);
    QTRY_VERIFY(shown(bar));
    QSignalSpy hover(bar, SIGNAL(barHoverChanged(bool)));
    const QRectF frame = scene_rect_of(bar);
    QTest::mouseMove(window_, QPointF(frame.left() + 4, frame.center().y()).toPoint());
    QTRY_COMPARE(hover.size(), 1);
    QVERIFY(hover.first().first().toBool());
}

// VideoControlsView.compactBottomScrim does not hit-test: in the compact
// layout a click between the row's clusters still reaches the stage.
void VideoNestedLookupTest::compact_bar_padding_reaches_the_video() {
    QVERIFY(open_window(true));
    QQuickItem* stage = find_type(window_->contentItem(), QLatin1StringView("PlayerStageInput"));
    QVERIFY(stage != nullptr);
    QQuickItem* bar = find_named(window_->contentItem(), QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    QSignalSpy toggles(stage, SIGNAL(pauseToggleRequested()));
    stage->setProperty("tapsEnabled", true);
    bar->setProperty("layoutMode", QStringLiteral("compactBottom"));
    bar->setProperty("chromeShown", true);
    QTRY_VERIFY(shown(bar));
    QVERIFY(bar->property("compactLayout").toBool());
    const QRectF frame = scene_rect_of(bar);
    click_scene(QPointF(frame.left() + 2, frame.center().y()));
    QTRY_COMPARE_WITH_TIMEOUT(toggles.size(), 1,
                              QGuiApplication::styleHints()->mouseDoubleClickInterval() + 500);
}

// VideoPlayerScreen leaves with its window, popups included; the port keeps
// the window, so closing it closes the lookup and a reopened window shows none.
void VideoNestedLookupTest::closing_the_window_closes_its_popups() {
    QVERIFY(open_window(true));
    QVERIFY(open_root());
    QVERIFY(click_popup_word(stack().first(), QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(popup_model_of(stack().first())->property("backCount").toInt(), 1,
                              10000);
    QCOMPARE(stack().size(), qsizetype(1));

    window_->close();
    QTRY_VERIFY(!window_->isVisible());
    QVERIFY(!lookup_->property("hasPopup").toBool());

    const QString video = QDir(root_->path()).filePath(QStringLiteral("Alpha.mkv"));
    QVERIFY(QMetaObject::invokeMethod(
        window_, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
        Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    QVERIFY(QTest::qWaitForWindowExposed(window_));
    QTest::qWait(200);
    QCOMPARE(stack().size(), qsizetype(0));
}

bool VideoNestedLookupTest::configure_anki(AnkiStub& stub, const QStringList& fields,
                                           const QList<QPair<QString, QString>>& mappings) {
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
    store.settings().allow_dupes = true;
    for (const auto& [field, value] : mappings) {
        store.settings().field_mappings[field.toStdString()] = value.toStdString();
    }
    return store.save().ok;
}

// B3: VideoPlayerScreen's popup onTapOutside: a tap inside the card that hits
// no word keeps the card and the step it shows, and never resumes playback.
void VideoNestedLookupTest::a_tap_on_no_word_keeps_the_step() {
    QVERIFY(open_window(true));
    QSignalSpy play(lookup_, SIGNAL(playRequested()));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setLookupSettings", Q_ARG(bool, true),
                                      Q_ARG(int, 300)));
    QVERIFY(QMetaObject::invokeMethod(lookup_, "setPlaying", Q_ARG(bool, true)));
    QVERIFY(open_root());
    QQuickItem* card = stack().first();
    QVERIFY(click_popup_word(card, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);

    // The entry heading is no lookup target.
    QVERIFY(click_popup_word(card, QStringLiteral("空"), nullptr, false));
    QTest::qWait(300);
    QCOMPARE(stack().size(), qsizetype(1));
    QCOMPARE(shown_expression(card), QStringLiteral("空"));
    QCOMPARE(popup_model_of(card)->property("backCount").toInt(), 1);
    QVERIFY(lookup_->property("hasPopup").toBool());
    QCOMPARE(play.size(), 0);
}

// B4: VideoPlayerScreen.popupView's miningContextProvider ignores the popup's
// own sentence (`_`), and VideoMiningSelectionResolution.resolve falls back to
// the cue text, so a mine at a nested step mines the active cue rather than
// the selection, as the child popup did; back at the root step the root's
// mine carries the same cue fields for its own entry.
void VideoNestedLookupTest::each_step_mines_the_cue_sentence() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Sentence", "Sub", "Start", "End"},
                           {{"Expression", "{expression}"},
                            {"Sentence", "{sentence}"},
                            {"Sub", "{video-subtitle}"},
                            {"Start", "{video-cue-start}"},
                            {"End", "{video-cue-end}"}}));
    QVERIFY(open_root());
    QQuickItem* card = stack().first();
    QVERIFY(click_popup_word(card, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    const auto mine = [&] {
        anki.requests.clear();
        page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
        if (!QTest::qWaitFor([&] { return anki.actions().contains(QStringLiteral("addNote")); },
                             10000)) {
            return QJsonObject();
        }
        return anki.params(QStringLiteral("addNote"))
            .value("note")
            .toObject()
            .value("fields")
            .toObject();
    };
    QJsonObject fields = mine();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
    QCOMPARE(fields.value("Sentence").toString(), QStringLiteral("星を見る"));
    QCOMPARE(fields.value("Sub").toString(), QStringLiteral("星を見る"));
    QCOMPARE(fields.value("Start").toString(), QStringLiteral("0:00:00.000"));
    QCOMPARE(fields.value("End").toString(), QStringLiteral("0:00:10.000"));

    // The root step mines its own subtitle selection, which bolds the looked
    // up word as any root mine does (tst_flow_video_mining).
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupBackButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("星"), 10000);
    fields = mine();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("星"));
    QCOMPARE(fields.value("Sentence").toString(), QStringLiteral("<b>星</b>を見る"));
    QCOMPARE(fields.value("Sub").toString(), QStringLiteral("星を見る"));
    QCOMPARE(fields.value("Start").toString(), QStringLiteral("0:00:00.000"));
    QCOMPARE(fields.value("End").toString(), QStringLiteral("0:00:10.000"));

    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupForwardButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("空"), 10000);
    fields = mine();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
    QCOMPARE(fields.value("Sentence").toString(), QStringLiteral("星を見る"));
}

// B2: VideoPlayerScreen.popupView's miningContextProvider answers its own
// popup, and VideoMiningCoordinator.context takes a fresh capture per call: a
// nested step's screenshot request reaches the engine and the step's own
// answer completes the card.
void VideoNestedLookupTest::a_nested_mine_with_a_screenshot_adds_the_card() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Picture"},
                           {{"Expression", "{expression}"}, {"Picture", "{video-screenshot}"}}));
    anki.responses["getMediaDirPath"] = {{"result", root_->path() + "/media"}};
    QVERIFY(QDir().mkpath(root_->path() + "/media"));
    QQuickItem* card = nullptr;
    auto* mining = open_nested_step(&card);
    QVERIFY2(mining != nullptr, "the nested step did not open");
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);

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
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    anki.requests.clear();
    page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
    QVERIFY2(fields.value("Picture").toString().startsWith(
                 QStringLiteral("<img src=\"hoshi_video_frame_")),
             qPrintable(fields.value("Picture").toString()));
}

// B3: PopupView.mineEntry's task owns its capture, so closing the card while a
// nested step's screenshot is pending does not drop the attempt.
void VideoNestedLookupTest::closing_the_card_keeps_a_nested_pending_mine() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Picture"},
                           {{"Expression", "{expression}"}, {"Picture", "{video-screenshot}"}}));
    anki.responses["getMediaDirPath"] = {{"result", root_->path() + "/media"}};
    QVERIFY(QDir().mkpath(root_->path() + "/media"));
    QQuickItem* card = nullptr;
    auto* mining = open_nested_step(&card);
    QVERIFY2(mining != nullptr, "the nested step did not open");
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);

    auto requested = std::make_shared<QString>();
    QObject::connect(mining, &MiningViewModel::screenshotRequested, mining,
                     [requested](const QString& path) {
                         *requested = path;
                         QFile file(path);
                         if (file.open(QIODevice::WriteOnly)) {
                             file.write(QByteArray("frame"));
                         }
                         file.close();
                     });
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    anki.requests.clear();
    page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
    QTRY_VERIFY_WITH_TIMEOUT(!requested->isEmpty(), 10000);

    QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);

    QVERIFY(QMetaObject::invokeMethod(
        mpv, "screenshotSaved", Q_ARG(QUrl, QUrl::fromLocalFile(*requested)), Q_ARG(bool, true)));
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
}

// B3: PopupView.mineEntry's task owns the capture from the command to its
// reply, so a card that closes while a nested step's media directory is still
// unanswered keeps mining.
void VideoNestedLookupTest::closing_the_card_before_a_nested_screenshot_request_keeps_the_mine() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Picture"},
                           {{"Expression", "{expression}"}, {"Picture", "{video-screenshot}"}}));
    anki.responses["getMediaDirPath"] = {{"result", root_->path() + "/media"}};
    QVERIFY(QDir().mkpath(root_->path() + "/media"));
    QQuickItem* card = nullptr;
    auto* mining = open_nested_step(&card);
    QVERIFY2(mining != nullptr, "the nested step did not open");
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);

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
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    anki.deferred_action = QStringLiteral("getMediaDirPath");
    anki.requests.clear();
    page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
    QTRY_VERIFY_WITH_TIMEOUT(anki.deferred_socket != nullptr, 5000);

    QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);

    anki.release_response();
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
}

// B3: the same task keeps a nested step's model alive after the screenshot
// answer while its clip is still exported; only replyReady ends it.
void VideoNestedLookupTest::
    closing_the_card_after_a_nested_screenshot_answer_keeps_its_audio_clip() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Picture", "Clip"},
                           {{"Expression", "{expression}"},
                            {"Picture", "{video-screenshot}"},
                            {"Clip", "{video-audio-clip}"}}));
    anki.responses["getMediaDirPath"] = {{"result", root_->path() + "/media"}};
    QVERIFY(QDir().mkpath(root_->path() + "/media"));
    const QString ffmpeg = root_->path() + QStringLiteral("/ffmpeg");
    QFile script(ffmpeg);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\nfor last; do :; done\nprintf x > \"$last\"\nsleep 5\n");
    script.close();
    QVERIFY(QFile::setPermissions(ffmpeg, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    QQuickItem* card = nullptr;
    auto* mining = open_nested_step(&card);
    QVERIFY2(mining != nullptr, "the nested step did not open");
    mining->set_ffmpeg_path(ffmpeg);
    QQuickItem* mpv = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);

    auto requested = std::make_shared<QString>();
    QObject::connect(mining, &MiningViewModel::screenshotRequested, mining,
                     [requested](const QString& path) {
                         *requested = path;
                         QFile file(path);
                         if (file.open(QIODevice::WriteOnly)) {
                             file.write(QByteArray("frame"));
                         }
                         file.close();
                     });
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    anki.requests.clear();
    page_value(card, QStringLiteral("(mineEntryAtIndex(0), 'sent')"));
    QTRY_VERIFY_WITH_TIMEOUT(!requested->isEmpty(), 10000);

    QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);

    QVERIFY(QMetaObject::invokeMethod(
        mpv, "screenshotSaved", Q_ARG(QUrl, QUrl::fromLocalFile(*requested)), Q_ARG(bool, true)));
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 12000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
    QVERIFY2(fields.value("Clip").toString().startsWith(QStringLiteral("[sound:")),
             qPrintable(fields.value("Clip").toString()));
}

// B5, B6: the video popup shows its action bar with history even while the
// profile's popupActionBar is off, and the chevrons move the document.
void VideoNestedLookupTest::video_popup_chevrons_follow_the_history() {
    QVERIFY(open_window(false));
    QVERIFY(open_root());
    QQuickItem* root = stack().first();
    QObject* model = popup_model_of(root);
    QVERIFY(!shown(find_named(root, QStringLiteral("lookupActionBar"))));

    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(root, QStringLiteral("typeof window.webkit?.messageHandlers?.lookupRedirect")),
        QStringLiteral("object"), 10000);
    page_value(root,
               QStringLiteral("(window.webkit.messageHandlers.lookupRedirect"
                              ".postMessage('空').then(count => { if (count > 0) "
                              "redirect(count); }), 'sent')"));
    QTRY_COMPARE_WITH_TIMEOUT(model->property("backCount").toInt(), 1, 10000);
    QQuickItem* back = find_named(root, QStringLiteral("lookupBackButton"));
    QQuickItem* forward = find_named(root, QStringLiteral("lookupForwardButton"));
    QVERIFY2(shown(find_named(root, QStringLiteral("lookupActionBar"))),
             "history did not show the action bar");
    QVERIFY(shown(back));
    QVERIFY(shown(forward));
    QCOMPARE(back->opacity(), 1.0);
    QCOMPARE(forward->opacity(), 0.3);

    click_scene(scene_rect_of(forward).center());
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE(model->property("forwardCount").toInt(), 1);
    QCOMPARE(model->property("backCount").toInt(), 0);
    QCOMPARE(forward->opacity(), 1.0);
    QCOMPARE(page_value(root, QStringLiteral("backStack.length + ',' + forwardStack.length")),
             QStringLiteral("0,1"));
    click_scene(scene_rect_of(forward).center());
    QTRY_COMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(page_value(root, QStringLiteral("backStack.length + ',' + forwardStack.length")),
             QStringLiteral("1,0"));
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    VideoNestedLookupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_nested_lookup.moc"
