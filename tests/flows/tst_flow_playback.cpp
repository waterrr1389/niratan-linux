// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow: moving between videos and subtitle tracks in the real Video window,
// with clips mpv loads and the user's own keys and clicks.

#include "data_root.h"
#include "mpv_media.h"

#include "../support/click_ready.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "services/player/mining_history_store.h"
#include "services/storage/app_roots.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <memory>

using niratan::test::find_type;
using niratan::test::item_named;
using niratan::test::mpv_property;
using niratan::test::sub_track_id;

namespace {

constexpr int kLoadTimeoutMs = 15000;
const QByteArray kCue = "1\n00:00:00,000 --> 00:00:11,000\n星が見える\n";

}  // namespace

class PlaybackFlowTest : public QObject {
    Q_OBJECT

   private slots:
    void init();
    void cleanup();
    void the_next_video_plays_after_a_paused_one();
    void a_history_jump_from_a_paused_video_stays_paused();
    void s_goes_through_every_track_and_off();
    void a_command_says_what_it_did();
    void a_click_pauses_at_once_and_a_double_click_only_fills_the_screen();
    void a_click_that_closes_a_panel_does_nothing_else();

   private:
    void open(const QString& path);
    // The middle of the picture, clear of every panel and bar.
    QPoint picture() const { return QPoint(window_->width() / 2, window_->height() / 3); }
    void press(Qt::Key key) { QTest::keyClick(window_, key); }
    bool playing() const {
        return mpv_->property("loaded").toBool() && !mpv_->property("paused").toBool() &&
            mpv_property(mpv_, "pause") == QLatin1String("no");
    }
    QString osd() const {
        return page_->property("osdTitle").toString() + QLatin1Char('|') +
            page_->property("osdValue").toString();
    }

    std::unique_ptr<QQmlApplicationEngine> engine_;
    QString folder_;
    QString first_;
    QString second_;
    QQuickWindow* window_ = nullptr;
    QQuickItem* page_ = nullptr;
    QQuickItem* mpv_ = nullptr;
};

// Two episodes of a folder of its own, and the Video window.
void PlaybackFlowTest::init() {
    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    folder_ = QDir(root).filePath(QString::fromLatin1(QTest::currentTestFunction()));
    QVERIFY(QDir().mkpath(folder_));
    const QByteArray clip = niratan::test::silent_wav();
    first_ = niratan::test::write_media(folder_ + QStringLiteral("/Show 1.mkv"), clip);
    second_ = niratan::test::write_media(folder_ + QStringLiteral("/Show 2.mkv"), clip);

    engine_ = std::make_unique<QQmlApplicationEngine>();
    engine_->load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    QVERIFY(!engine_->rootObjects().isEmpty());
    window_ = qobject_cast<QQuickWindow*>(engine_->rootObjects().constFirst());
    QVERIFY(window_ != nullptr);
    window_->resize(1132, 800);
}

void PlaybackFlowTest::cleanup() {
    engine_.reset();
}

void PlaybackFlowTest::open(const QString& path) {
    QVERIFY(QMetaObject::invokeMethod(
        window_, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(path))),
        Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    QVERIFY(QTest::qWaitForWindowExposed(window_));
    page_ = item_named(window_->contentItem(), QStringLiteral("videoPlayerPage"));
    mpv_ = find_type(window_->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(page_ != nullptr && mpv_ != nullptr);
    QTRY_COMPARE(mpv_property(mpv_, "path"), path);
    QTRY_VERIFY_WITH_TIMEOUT(mpv_->property("loaded").toBool(), kLoadTimeoutMs);
}

// mpv pauses at the end of a file and keeps the pause for the next one.
void PlaybackFlowTest::the_next_video_plays_after_a_paused_one() {
    open(first_);
    QTRY_VERIFY(playing());
    QVERIFY(QMetaObject::invokeMethod(mpv_, "seek", Q_ARG(qreal, 11.0)));
    QTRY_COMPARE_WITH_TIMEOUT(mpv_property(mpv_, "path"), second_, kLoadTimeoutMs);
    QTRY_VERIFY_WITH_TIMEOUT(playing(), kLoadTimeoutMs);
    QTRY_VERIFY(mpv_->property("position").toDouble() > 0.3);

    press(Qt::Key_Space);
    QTRY_COMPARE(mpv_property(mpv_, "pause"), QStringLiteral("yes"));
    QVERIFY(window_->close());
    QTRY_VERIFY(!window_->isVisible());
    open(first_);
    QTRY_VERIFY(playing());
    QTest::qWait(500);
    QVERIFY(playing());
}

void PlaybackFlowTest::a_history_jump_from_a_paused_video_stays_paused() {
    niratan::player::MiningHistoryItem item;
    item.id = "cue";
    item.created_at = 100;
    item.subtitle_text = "cue";
    item.video_file_name = "Show 2";
    item.video_title = item.video_file_name;
    item.subtitle_source_name = item.video_file_name;
    item.video_path = QFileInfo(second_).canonicalFilePath().toStdString();
    item.cue_start = 3.0;
    item.cue_end = 4.0;
    QVERIFY(niratan::player::MiningHistoryStore::at_data_root().add(item, 25));

    open(first_);
    QTRY_VERIFY(playing());
    press(Qt::Key_Space);
    QTRY_COMPARE(mpv_property(mpv_, "pause"), QStringLiteral("yes"));
    QVERIFY(QMetaObject::invokeMethod(page_, "jumpToHistory",
                                      Q_ARG(QVariant, QVariant(QStringLiteral("cue")))));
    QTRY_COMPARE_WITH_TIMEOUT(mpv_property(mpv_, "path"), second_, kLoadTimeoutMs);
    QTRY_COMPARE_WITH_TIMEOUT(mpv_property(mpv_, "time-pos").toDouble(), 3.0, kLoadTimeoutMs);
    QTest::qWait(300);
    QCOMPARE(mpv_property(mpv_, "pause"), QStringLiteral("yes"));
    QVERIFY(mpv_->property("paused").toBool());
    QCOMPARE(mpv_property(mpv_, "time-pos").toDouble(), 3.0);
}

// Off stands between the last track and the first, so no press repeats a track.
void PlaybackFlowTest::s_goes_through_every_track_and_off() {
    for (const auto* language : {"en", "ja"}) {
        QVERIFY(!niratan::test::write_media(
                     folder_ + QStringLiteral("/Show 1.%1.srt").arg(QLatin1String(language)), kCue)
                     .isEmpty());
    }
    open(first_);
    QTRY_VERIFY(!sub_track_id(mpv_, ".en.srt").isEmpty() &&
                !sub_track_id(mpv_, ".ja.srt").isEmpty());
    const QString english = sub_track_id(mpv_, ".en.srt");
    const QString japanese = sub_track_id(mpv_, ".ja.srt");
    QTRY_COMPARE(mpv_property(mpv_, "sid"), japanese);
    QVERIFY(english.toInt() < japanese.toInt());

    const QString off = QStringLiteral("no");
    QStringList seen;
    for (int count = 0; count < 5; ++count) {
        press(Qt::Key_S);
        seen.append(mpv_property(mpv_, "sid"));
    }
    QCOMPARE(seen, (QStringList{off, english, japanese, off, english}));

    // V brings back the track that was showing, also after an Off by S.
    press(Qt::Key_S);
    press(Qt::Key_S);
    QCOMPARE(mpv_property(mpv_, "sid"), off);
    press(Qt::Key_V);
    QCOMPARE(mpv_property(mpv_, "sid"), japanese);
}

// Every one of these commands tells its result over the picture.
void PlaybackFlowTest::a_command_says_what_it_did() {
    QVERIFY(
        !niratan::test::write_media(folder_ + QStringLiteral("/Show 1.ja.srt"), kCue).isEmpty());
    open(first_);
    QTRY_VERIFY(playing());
    press(Qt::Key_Space);
    QTRY_VERIFY(mpv_->property("paused").toBool());
    QVERIFY(QMetaObject::invokeMethod(mpv_, "seek", Q_ARG(qreal, 2.0)));
    const int step = page_->property("seekInterval").toInt();
    press(Qt::Key_Right);
    QCOMPARE(osd(), QStringLiteral("0:0%1|").arg(2 + step));

    const auto click = [this](const QString& name) {
        QQuickItem* button = item_named(page_, name);
        QVERIFY(niratan::test::wait_until_clickable(button));
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier,
                          button->mapToScene(button->boundingRect().center()).toPoint());
    };
    click(QStringLiteral("mineSubtitleButton"));
    QCOMPARE(page_->property("osdTitle").toString(), QStringLiteral("Mining History"));
    QVERIFY(!page_->property("osdValue").toString().isEmpty());
    click(QStringLiteral("gapFastForwardButton"));
    QCOMPARE(osd(), QStringLiteral("Fast-forward Subtitle Gaps|On"));
    click(QStringLiteral("gapFastForwardButton"));
    QCOMPARE(osd(), QStringLiteral("Fast-forward Subtitle Gaps|Off"));
}

// The application waits no double-click interval before it pauses. The second
// click of a double click takes the first one's effect back.
void PlaybackFlowTest::a_click_pauses_at_once_and_a_double_click_only_fills_the_screen() {
    open(first_);
    QTRY_VERIFY(playing());
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, picture());
    QCOMPARE(mpv_property(mpv_, "pause"), QStringLiteral("yes"));
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
    QCOMPARE(mpv_property(mpv_, "pause"), QStringLiteral("yes"));

    // Paused and playing alike, full screen on and off again.
    for (const bool paused : {true, false}) {
        QVERIFY(mpv_->setProperty("paused", paused));
        for (const bool full : {true, false}) {
            QTest::mouseDClick(window_, Qt::LeftButton, Qt::NoModifier, picture());
            QTRY_COMPARE(page_->property("fullScreen").toBool(), full);
            QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
            QCOMPARE(mpv_->property("paused").toBool(), paused);
            QCOMPARE(mpv_property(mpv_, "pause"), paused ? "yes" : "no");
        }
    }
}

void PlaybackFlowTest::a_click_that_closes_a_panel_does_nothing_else() {
    open(first_);
    QTRY_VERIFY(playing());
    for (const char* panel : {"speedPanelOpen", "inspectorOpen"}) {
        for (const bool twice : {false, true}) {
            QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 300);
            QVERIFY(page_->setProperty(panel, true));
            QTest::qWait(400);
            if (twice) {
                QTest::mouseDClick(window_, Qt::LeftButton, Qt::NoModifier, picture());
            } else {
                QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, picture());
            }
            QTRY_VERIFY(!page_->property(panel).toBool());
            QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
            QVERIFY(playing());
            QVERIFY(!page_->property("fullScreen").toBool());
        }
    }
}

int main(int argc, char* argv[]) {
    // Keep profile, cache, settings and temp paths out of the user's home.
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    // The offscreen platform would pick the software scene graph, where
    // MpvItem gets no render context and mpv never loads the file.
    qputenv("QT_QUICK_BACKEND", "rhi");
    qputenv("QSG_RHI_BACKEND", "opengl");
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    PlaybackFlowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_playback.moc"
