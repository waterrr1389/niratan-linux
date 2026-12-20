// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lookups inside the video popup. Unlike Features/Popup/
// PopupPresentationCoordinator.swift (present), a selection inside the card
// looks the text up in the same card as one more step of its history, and the
// card keeps its place. The rest follows Features/Video/VideoPlayerScreen.swift
// (popupView's miningContextProvider),
// Features/Video/VideoLookupCoordinator.swift (dismiss, closeAll,
// shouldResumePlayback), Features/Popup/PopupView.swift (actionBar,
// historyBackButton, historyForwardButton, mineEntry) and
// Features/Video/VideoMiningSelectionResolution.swift (resolve: a provider that
// passes no selection mines the cue's text). Each step mines as the child popup
// it replaces did, through its own MiningViewModel (activeMining).
//
// The real VideoWindow gets a subtitle cue; real mouse events click the cue
// and then a word inside the popup's own document. The card is the
// videoLookupSurface item; its action bar holds lookupBackButton,
// lookupForwardButton and lookupCloseButton.

#include "video_lookup_fixture.h"
#include "setup_step.h"

using niratan::test::AnkiStub;
using niratan::viewmodels::MiningViewModel;
using namespace niratan::test::video_lookup;

class VideoNestedLookupTest : public niratan::test::VideoLookupFixture {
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
    void closing_the_card_while_a_nested_mine_prepares_releases_its_step();
    void a_released_steps_mine_shows_on_the_players_toast();
    void a_replaced_document_cannot_reserve_a_mine();
    void closing_the_root_card_during_the_duplicate_check_keeps_its_video_fields();
    void video_popup_chevrons_follow_the_history();
    void closing_a_popup_does_not_reach_the_video();
    void closing_the_window_closes_its_popups();
    void the_first_popup_page_fits_its_card();
    void floating_bar_padding_does_not_reach_the_video();
    void speed_panel_keeps_input_from_the_video();
    void floating_bar_hover_reports();
    void compact_bar_padding_reaches_the_video();
};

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
    // The card settles from its entrance before its frame is read.
    QTRY_VERIFY(!card->property("animating").toBool());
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

// VideoLookupCoordinator.dismiss and closeAll: moving through the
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
    // Past the window's resize band, still in the row's leading padding.
    click_scene(QPointF(frame.left() + 12, frame.center().y()));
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
    QTRY_COMPARE(stack().size(), qsizetype(0));
}

// VideoPlayerScreen's popup onTapOutside: a tap inside the card that hits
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

// VideoPlayerScreen.popupView's miningContextProvider ignores the popup's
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

// VideoPlayerScreen.popupView's miningContextProvider answers its own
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
    QVERIFY(answer_screenshots(mining));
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

// PopupView.mineEntry's task owns its capture, so closing the card while a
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

// PopupView.mineEntry's task owns the capture from the command to its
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
    QVERIFY(answer_screenshots(mining));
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

// The same task keeps a nested step's model alive after the screenshot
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

// The mine's word audio never answers, so its content never reaches the
// host; closing the card ends the mine, and the layer lets the released
// step's model go instead of keeping it for a reply that cannot come.
void VideoNestedLookupTest::closing_the_card_while_a_nested_mine_prepares_releases_its_step() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression"}, {{"Expression", "{expression}"}}));
    QQuickItem* card = nullptr;
    const QPointer<MiningViewModel> mining = open_nested_step(&card);
    QVERIFY2(mining != nullptr, "the nested step did not open");
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    anki.requests.clear();
    page_value(card,
               QStringLiteral("(window.needsAudio = true, window.audioSources = ['held'], "
                              "window.fetchAudioSources = () => new Promise(() => {}), "
                              "mineEntryAtIndex(0), 'sent')"));
    // The layer keeps the step's model for the mine from its command on.
    QQuickItem* layer = find_type(window_->contentItem(), QLatin1StringView("VideoLookupLayer"));
    QVERIFY(layer != nullptr);
    const auto live = [layer] { return layer->property("liveMinings").value<QJSValue>(); };
    QTRY_COMPARE_WITH_TIMEOUT(live().property("length").toInt(), 1, 5000);
    QCOMPARE(live().property(0).property("model").toQObject(), mining.data());
    QCOMPARE(live().property(0).property("requests").property("length").toInt(), 1);

    QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);

    QTRY_VERIFY_WITH_TIMEOUT(mining.isNull(), 5000);
    QCOMPARE(live().property("length").toInt(), 0);
    QVERIFY(!anki.actions().contains(QStringLiteral("addNote")));
}

// The step's mine outlives the closed card, and its result shows on the
// player's toast, which follows the root model once the step is released.
void VideoNestedLookupTest::a_released_steps_mine_shows_on_the_players_toast() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression"}, {{"Expression", "{expression}"}}, false));
    QQuickItem* card = nullptr;
    QVERIFY2(open_nested_step(&card) != nullptr, "the nested step did not open");
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);
    // The step's own duplicate check answers before the mine's is held.
    QTest::qWait(500);

    NIRATAN_SETUP(close_during_the_duplicate_check(anki, card));

    anki.release_response();
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    QQuickItem* toast = find_type(window_->contentItem(), QLatin1StringView("AnkiMiningToast"));
    QVERIFY(toast != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("status").toString(), QStringLiteral("added"), 5000);
}

// The card's bridge serves whichever document it shows; a reservation, its
// content or its cancel from a document the card replaced carries that
// document's token and is ignored, while the shown document's goes through.
void VideoNestedLookupTest::a_replaced_document_cannot_reserve_a_mine() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression"}, {{"Expression", "{expression}"}}));
    QVERIFY(open_root());
    QQuickItem* card = stack().first();
    QTRY_VERIFY_WITH_TIMEOUT(card->property("documentToken").toInt() >= 0, 10000);
    const int old_token = card->property("documentToken").toInt();
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupCloseButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 5000);
    QVERIFY(open_root());
    card = stack().first();
    QTRY_VERIFY_WITH_TIMEOUT(card->property("documentToken").toInt() > old_token, 10000);
    const int token = card->property("documentToken").toInt();

    QObject* bridge = card->findChild<QObject*>(QStringLiteral("dictionaryBridge"));
    QVERIFY(bridge != nullptr);
    QQuickItem* layer = find_type(window_->contentItem(), QLatin1StringView("VideoLookupLayer"));
    QVERIFY(layer != nullptr);
    const auto live = [layer] {
        return layer->property("liveMinings").value<QJSValue>().property("length").toInt();
    };
    const int id = card->property("lastMiningRequest").toInt() + 100;
    const auto reserved = [card, id] {
        return card->property("reservedMines")
            .value<QJSValue>()
            .hasOwnProperty(QString::number(id));
    };
    const QVariant content = QVariantMap{{"expression", QStringLiteral("星")}};
    const auto reserve = [bridge, id](int document) {
        return QMetaObject::invokeMethod(bridge, "reserveMine", Q_ARG(int, id),
                                         Q_ARG(int, document));
    };
    const auto send = [bridge, id, &content](int document) {
        return QMetaObject::invokeMethod(bridge, "mineReserved", Q_ARG(int, id),
                                         Q_ARG(QVariant, content), Q_ARG(int, document));
    };
    const auto cancel = [bridge, id](int document) {
        return QMetaObject::invokeMethod(bridge, "cancelMine", Q_ARG(int, id), Q_ARG(int, document),
                                         Q_ARG(QVariant, QVariant()));
    };
    QSignalSpy commands(card, SIGNAL(commandIssued()));
    anki.requests.clear();

    QVERIFY(reserve(old_token));
    QVERIFY(!reserved());
    QCOMPARE(commands.size(), 0);
    QCOMPARE(live(), 0);
    QVERIFY(send(old_token));
    QVERIFY(cancel(old_token));

    QVERIFY(reserve(token));
    QVERIFY(reserved());
    QCOMPARE(commands.size(), 1);
    QCOMPARE(live(), 1);
    QVERIFY(send(old_token));
    QVERIFY(cancel(old_token));
    QVERIFY(reserved());
    QCOMPARE(live(), 1);
    QVERIFY(cancel(token));
    QVERIFY(!reserved());
    QTRY_COMPARE_WITH_TIMEOUT(live(), 0, 5000);
    QTest::qWait(300);
    QVERIFY(!anki.actions().contains(QStringLiteral("addNote")));
}

// PopupView.mineEntry asks the popup's miningContextProvider after the
// duplicate preflight. Closing the root popup during that preflight clears the
// layer's video context for later mines; this mine keeps the context it
// started with and still captures its frame.
void VideoNestedLookupTest::
    closing_the_root_card_during_the_duplicate_check_keeps_its_video_fields() {
    QVERIFY(open_window(true));
    AnkiStub anki;
    QVERIFY(configure_anki(anki, {"Expression", "Picture"},
                           {{"Expression", "{expression}"}, {"Picture", "{video-screenshot}"}},
                           false));
    anki.responses["getMediaDirPath"] = {{"result", root_->path() + "/media"}};
    QVERIFY(QDir().mkpath(root_->path() + "/media"));
    QVERIFY(open_root());
    QQuickItem* card = stack().first();
    auto* mining = qobject_cast<MiningViewModel*>(mining_of(card));
    QVERIFY(mining != nullptr);
    QVERIFY(answer_screenshots(mining));
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.mineEntryAtIndex")),
                              QStringLiteral("function"), 10000);

    NIRATAN_SETUP(close_during_the_duplicate_check(anki, card));

    anki.release_response();
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("星"));
    QVERIFY2(fields.value("Picture").toString().startsWith(
                 QStringLiteral("<img src=\"hoshi_video_frame_")),
             qPrintable(fields.value("Picture").toString()));
}

// The video popup shows its action bar with history even while the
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
    niratan::test::configure_qml_test_app();

    VideoNestedLookupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_nested_lookup.moc"
