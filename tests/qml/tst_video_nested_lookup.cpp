// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lookups inside the video popup. A selection inside the card looks the text up
// in the same card as one more step of its history, and the card keeps its
// place. Each step mines through its own MiningViewModel (activeMining), and a
// step that passes no selection mines the cue's text.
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
    void shift_over_a_subtitle_opens_the_card();
    void each_step_mines_the_cue_sentence();
    void closing_the_card_before_a_nested_screenshot_request_keeps_the_mine();
    void closing_the_card_after_a_nested_screenshot_answer_keeps_its_audio_clip();
    void a_replaced_document_cannot_reserve_a_mine();
    void closing_the_root_card_during_the_duplicate_check_keeps_its_video_fields();
};

// The mining context ignores the popup's own sentence and falls back to the
// cue text, so a mine at a nested step mines the active cue rather than the
// selection; back at the root step the root's mine carries the same cue fields
// for its own entry.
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

// The mine owns the capture from the command to its reply, so a card that
// closes while a nested step's media directory is still unanswered keeps
// mining.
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
    // The fake ffmpeg writes the clip, then keeps running until the test
    // creates the release file, so the export outlasts the card.
    const QString ffmpeg = root_->path() + QStringLiteral("/ffmpeg");
    const QString release = root_->path() + QStringLiteral("/release-ffmpeg");
    QFile script(ffmpeg);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\nfor last; do :; done\nprintf x > \"$last\"\n"
                 "while [ ! -e \"" +
                 release.toUtf8() + "\" ]; do sleep 0.05; done\n");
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
    QFile release_file(release);
    QVERIFY(release_file.open(QIODevice::WriteOnly));
    release_file.close();
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 12000);
    const QJsonObject fields =
        anki.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), QStringLiteral("空"));
    QVERIFY2(fields.value("Clip").toString().startsWith(QStringLiteral("[sound:")),
             qPrintable(fields.value("Clip").toString()));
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
    QVERIFY(!anki.actions().contains(QStringLiteral("addNote")));
}

// The mining context is requested after the duplicate preflight. Closing the
// root popup during that preflight clears the layer's video context for later
// mines; this mine keeps the context it started with and still captures its
// frame.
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

// In the player's own window, where the stage's hover handling lies around the
// subtitles: the pointer on a cue is noticed, and Shift then looks it up.
void VideoNestedLookupTest::shift_over_a_subtitle_opens_the_card() {
    QVERIFY(open_window(false));
    QQuickItem* row = nullptr;
    QTRY_VERIFY((row = find_type(window_->contentItem(), QLatin1StringView("VideoSubtitleText"))) !=
                    nullptr &&
                row->height() > 0);
    // The row moves until the new window has its size.
    const auto hover_word = [&] {
        QVariant rect;
        QMetaObject::invokeMethod(row, "characterRect", Q_RETURN_ARG(QVariant, rect),
                                  Q_ARG(QVariant, 0));
        QTest::mouseMove(window_, row->mapToScene(rect.toRectF().center()).toPoint());
        return row->property("hovering").toBool();
    };
    QTRY_VERIFY(hover_word());
    QCOMPARE(stack().size(), qsizetype(0));

    QTest::keyPress(window_, Qt::Key_Shift, Qt::ShiftModifier);
    QTRY_COMPARE(stack().size(), qsizetype(1));
    QTest::keyRelease(window_, Qt::Key_Shift);
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    VideoNestedLookupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_nested_lookup.moc"
