// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow: a secondary subtitle drawn by mpv, through the real Video window and
// its MpvItem with a file mpv actually loads: a silent WAV named like a video,
// next to its Japanese sidecar (Show 01.srt) and an English sidecar
// (Show 01.en.srt) that mpv's sub-auto adds as a second track, plus a Chinese
// file in another folder.
//
// The window opens the clip; Niratan's sidecar policy makes the Japanese file
// the primary. The test then opens the Chinese file as the secondary subtitle
// and reads mpv's own properties back through the engine (MpvItem.mpvProperty): secondary-sid
// names the added track while sid stays the Japanese one, Shift+V flips
// secondary-sub-visibility and stores videoSecondarySubtitleVisible, the
// secondary offset writes secondary-sub-delay, changing the primary keeps
// the secondary and choosing the secondary's track as primary turns it Off,
// a file that cannot be added shows the OSD notice and keeps the previous
// secondary, another clip clears it and reopening restores the track and
// offset, and an explicit Off is remembered. The Study transcript and mining
// never see the secondary text, and the page draws no translation line of its
// own. A second test follows the secondary's size and position from the
// Inspector rows to mpv.
//
// A third opens clips one after another in the same window: subtitle and audio
// delay stay with the clip they were set for, whether or not
// playback is remembered.
//
// mpv renders into the Quick scene graph only through the OpenGL RHI, so main
// selects it as the application does on a desktop.

#include "data_root.h"
#include "mpv_media.h"

#include "services/player/mining_history_store.h"
#include "services/player/playback_history.h"
#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"
#include "viewmodels/player/player_study_view_model.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <string>
#include <variant>

using niratan::viewmodels::PlayerStudyViewModel;

namespace {

constexpr int kLoadTimeoutMs = 15000;

const QByteArray kJapanese = QByteArray("1\n00:00:00,000 --> 00:00:03,000\n星が見える\n\n"
                                        "2\n00:00:04,000 --> 00:00:06,000\n月も見える\n");
const QByteArray kEnglish = QByteArray("1\n00:00:00,000 --> 00:00:03,000\nI can see the stars\n\n"
                                       "2\n00:00:04,000 --> 00:00:06,000\nThe moon too\n");
const QByteArray kChinese = QByteArray("1\n00:00:00,000 --> 00:00:03,100\n看得见星星\n\n"
                                       "2\n00:00:04,000 --> 00:00:06,000\n月亮也是\n");

using niratan::test::find_type;
using niratan::test::item_named;
using niratan::test::mpv_property;
using niratan::test::silent_wav;
using niratan::test::sub_track_id;
using niratan::test::write_media;

int sub_track_count(QQuickItem* mpv) {
    int count = 0;
    for (const QVariant& entry : mpv->property("tracks").toList()) {
        if (entry.toMap().value(QStringLiteral("type")).toString() == QStringLiteral("sub")) {
            ++count;
        }
    }
    return count;
}

bool rows_mention_secondary(const PlayerStudyViewModel& study) {
    for (const QVariant& row : study.transcript()) {
        const QVariantMap fields = row.toMap();
        if (fields.contains(QStringLiteral("secondaryText")) ||
            fields.contains(QStringLiteral("secondaryHighlights"))) {
            return true;
        }
    }
    return false;
}

bool stored_visibility() {
    return niratan::storage::read_json_file(niratan::storage::data_root() / "settings.json")
        .document.object()
        .value(QStringLiteral("videoSecondarySubtitleVisible"))
        .toBool(true);
}

}  // namespace

class VideoTranslationFlowTest : public QObject {
    Q_OBJECT

   private slots:
    void delays_stay_with_their_video();
    void secondary_subtitle_follows_mpv_and_is_remembered();
};

void VideoTranslationFlowTest::delays_stay_with_their_video() {
    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    const QString folder = QDir(root).filePath(QStringLiteral("Adjusted"));
    QVERIFY(QDir().mkpath(folder));
    const QByteArray clip = silent_wav();
    const QString adjusted = write_media(folder + QStringLiteral("/First 01.mkv"), clip);
    const QString untouched = write_media(folder + QStringLiteral("/Second 01.mkv"), clip);
    const QString unremembered = write_media(folder + QStringLiteral("/Third 01.mkv"), clip);
    QVERIFY(!adjusted.isEmpty() && !untouched.isEmpty() && !unremembered.isEmpty());
    QVERIFY(!write_media(folder + QStringLiteral("/First 01.srt"), kJapanese).isEmpty());

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    const auto open = [window](const QString& path) {
        return QMetaObject::invokeMethod(
            window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(path))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false)));
    };
    QVERIFY(open(adjusted));
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QQuickItem* page = item_named(window->contentItem(), QStringLiteral("videoPlayerPage"));
    QQuickItem* mpv = find_type(window->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(page != nullptr);
    QVERIFY(mpv != nullptr);
    auto* study = page->findChild<PlayerStudyViewModel*>();
    QVERIFY(study != nullptr);
    const auto number = [mpv](const char* name) { return mpv_property(mpv, name).toDouble(); };

    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(mpv->setProperty("paused", true));
    QTRY_COMPARE(study->transcript().size(), qsizetype(2));
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 3.0)));
    QTRY_VERIFY(!mpv->property("seeking").toBool() && number("time-pos") >= 2.9);

    // Shift+Right moves the cue at 4 s to the current time.
    page->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Right, Qt::ShiftModifier);
    QTRY_VERIFY(number("sub-delay") < -0.5);
    const double delay = number("sub-delay");
    QTest::keyClick(window, Qt::Key_Period, Qt::AltModifier | Qt::ShiftModifier);
    QTRY_COMPARE(number("audio-delay"), 0.5);

    const auto starts_neutral = [&] {
        return number("sub-delay") == 0.0 && number("audio-delay") == 0.0;
    };
    const auto state = [&] {
        return QStringLiteral("sub-delay %1, audio-delay %2")
            .arg(mpv_property(mpv, "sub-delay"), mpv_property(mpv, "audio-delay"))
            .toUtf8();
    };

    // A clip without a stored entry starts neutral, and stores nothing of the other's.
    QVERIFY(open(untouched));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY2(starts_neutral(), state().constData());
    QCOMPARE(mpv->property("subtitleDelay").toDouble(), 0.0);
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 3.0)));
    QTRY_VERIFY(!mpv->property("seeking").toBool() && number("time-pos") >= 2.9);

    // The adjusted clip gets its own values back; the other one kept none.
    QVERIFY(open(adjusted));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QCOMPARE(number("sub-delay"), delay);
    QCOMPARE(number("audio-delay"), 0.5);
    const auto stored = niratan::player::PlaybackHistory::at_data_root().state(
        QFileInfo(untouched).absoluteFilePath());
    QVERIFY(stored.has_value());
    QVERIFY(!stored->resume_options.subtitle_delay && !stored->resume_options.audio_delay);

    // A stored entry without adjustments is neutral too.
    QVERIFY(open(untouched));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_VERIFY2(starts_neutral(), state().constData());

    // So is any clip while playback is not remembered.
    QVERIFY(open(adjusted));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QCOMPARE(number("sub-delay"), delay);
    QVERIFY(QMetaObject::invokeMethod(
        mpv, "changeVideoSetting", Q_ARG(QString, QStringLiteral("videoRememberPlaybackPosition")),
        Q_ARG(QVariant, false)));
    QVERIFY(open(unremembered));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY2(starts_neutral(), state().constData());
    QVERIFY(QMetaObject::invokeMethod(
        mpv, "changeVideoSetting", Q_ARG(QString, QStringLiteral("videoRememberPlaybackPosition")),
        Q_ARG(QVariant, true)));
}

void VideoTranslationFlowTest::secondary_subtitle_follows_mpv_and_is_remembered() {
    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    const QString folder = QDir(root).filePath(QStringLiteral("Show"));
    const QString elsewhere = QDir(root).filePath(QStringLiteral("Translations"));
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(QDir().mkpath(elsewhere));
    const QByteArray wav = silent_wav();
    const QString video = write_media(folder + QStringLiteral("/Show 01.mkv"), wav);
    const QString other = write_media(folder + QStringLiteral("/Show 02.mkv"), wav);
    const QString japanese = write_media(folder + QStringLiteral("/Show 01.srt"), kJapanese);
    const QString english = write_media(folder + QStringLiteral("/Show 01.en.srt"), kEnglish);
    const QString chinese =
        write_media(elsewhere + QStringLiteral("/episode one.zh.srt"), kChinese);
    QVERIFY(!video.isEmpty() && !other.isEmpty() && !japanese.isEmpty() && !english.isEmpty() &&
            !chinese.isEmpty());
    const QString key = QFileInfo(video).absoluteFilePath();

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    const auto open = [window](const QString& path) {
        return QMetaObject::invokeMethod(
            window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(path))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false)));
    };
    QVERIFY(open(video));
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QQuickItem* page = item_named(window->contentItem(), QStringLiteral("videoPlayerPage"));
    QQuickItem* mpv = find_type(window->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(page != nullptr);
    QVERIFY(mpv != nullptr);
    auto* study = page->findChild<PlayerStudyViewModel*>();
    QVERIFY(study != nullptr);

    // mpv loads the clip and its sidecars; Niratan makes the Japanese one the primary.
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(mpv->setProperty("paused", true));
    QTRY_VERIFY_WITH_TIMEOUT(sub_track_count(mpv) >= 2, kLoadTimeoutMs);
    const QString japanese_id = sub_track_id(mpv, QStringLiteral("/Show 01.srt"));
    const QString english_id = sub_track_id(mpv, QStringLiteral("/Show 01.en.srt"));
    QVERIFY(!japanese_id.isEmpty() && !english_id.isEmpty());
    QTRY_COMPARE(mpv_property(mpv, "sid"), japanese_id);
    QTRY_COMPARE(study->transcript().size(), qsizetype(2));
    QCOMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));

    // The page has no translation line of its own.
    QVERIFY2(item_named(window->contentItem(), QStringLiteral("subtitleTranslationText")) ==
                 nullptr,
             "the page still draws a translation line");

    // Open Secondary Subtitles adds the file without making it the primary.
    QVERIFY(QMetaObject::invokeMethod(mpv, "loadSecondarySubtitle",
                                      Q_ARG(QUrl, QUrl::fromLocalFile(chinese))));
    QTRY_VERIFY_WITH_TIMEOUT(!sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")).isEmpty(),
                             kLoadTimeoutMs);
    const QString chinese_id = sub_track_id(mpv, QStringLiteral("/episode one.zh.srt"));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), chinese_id);
    QCOMPARE(mpv_property(mpv, "sid"), japanese_id);
    QCOMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("yes"));
    QCOMPARE(
        niratan::player::PlaybackHistory::at_data_root().secondary_subtitle_selection(key),
        std::optional(niratan::player::SubtitleSelection(QFileInfo(chinese).absoluteFilePath())));

    // Rows and search know only the Japanese text.
    QVERIFY(!rows_mention_secondary(*study));
    study->set_search(QStringLiteral("月亮"));
    QCOMPARE(study->search_match_count(), 0);
    study->set_search(QStringLiteral("月"));
    QCOMPARE(study->search_match_count(), 1);
    study->set_search({});

    // In the second cue mpv shows both lines, and mining takes the Japanese.
    QVERIFY(niratan::player::MiningHistoryStore::at_data_root().clear());
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 4.5)));
    QTRY_COMPARE(mpv->property("subtitleText").toString(), QStringLiteral("月も見える"));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-text"), QStringLiteral("月亮也是"));
    QTRY_VERIFY(study->can_mine());
    study->mineCurrentSubtitle();
    const auto items = niratan::player::MiningHistoryStore::at_data_root().load_snapshot().items;
    QCOMPARE(items.size(), 1u);
    QCOMPARE(items.front().subtitle_text, std::string("月も見える"));

    // Shift+V hides and shows mpv's secondary subtitle and stores the choice.
    page->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_V, Qt::ShiftModifier);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("no"));
    QVERIFY(!stored_visibility());
    QTest::keyClick(window, Qt::Key_V, Qt::ShiftModifier);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("yes"));
    QVERIFY(stored_visibility());
    // Left hidden, so the reopen below proves the stored choice reaches mpv.
    QTest::keyClick(window, Qt::Key_V, Qt::ShiftModifier);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("no"));

    // Another primary keeps the secondary; the secondary's own track
    // as primary turns the secondary Off first.
    QVERIFY(QMetaObject::invokeMethod(mpv, "selectSubtitleTrack", Q_ARG(int, english_id.toInt())));
    QTRY_COMPARE(mpv_property(mpv, "sid"), english_id);
    QCOMPARE(mpv_property(mpv, "secondary-sid"), chinese_id);
    QVERIFY(QMetaObject::invokeMethod(mpv, "selectSecondarySubtitleTrack",
                                      Q_ARG(int, japanese_id.toInt())));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), japanese_id);
    QCOMPARE(
        niratan::player::PlaybackHistory::at_data_root().secondary_subtitle_selection(key),
        std::optional(niratan::player::SubtitleSelection(QFileInfo(japanese).absoluteFilePath())));
    QVERIFY(QMetaObject::invokeMethod(mpv, "selectSubtitleTrack", Q_ARG(int, japanese_id.toInt())));
    QTRY_COMPARE(mpv_property(mpv, "sid"), japanese_id);
    QCOMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));

    // Opening a file mpv already has reuses its track.
    const int tracks = sub_track_count(mpv);
    QVERIFY(QMetaObject::invokeMethod(mpv, "loadSecondarySubtitle",
                                      Q_ARG(QUrl, QUrl::fromLocalFile(chinese))));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), chinese_id);
    QCOMPARE(sub_track_count(mpv), tracks);

    // A file mpv cannot add shows the notice and keeps the secondary.
    const QString missing = elsewhere + QStringLiteral("/missing.srt");
    QVERIFY(QMetaObject::invokeMethod(mpv, "loadSecondarySubtitle",
                                      Q_ARG(QUrl, QUrl::fromLocalFile(missing))));
    QTRY_COMPARE(page->property("osdTitle").toString(),
                 QStringLiteral("Could not load the secondary subtitles."));
    QCOMPARE(mpv_property(mpv, "secondary-sid"), chinese_id);

    // The secondary offset reaches mpv and is kept with the resume position.
    QVERIFY(mpv->setProperty("secondarySubtitleDelay", 1.5));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 1.5);
    QCOMPARE(mpv_property(mpv, "sub-delay").toDouble(), 0.0);
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 6.5)));
    QTRY_VERIFY(mpv->property("position").toDouble() >= 6.0);

    // Another clip starts without a secondary subtitle or offset.
    QVERIFY(open(other));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));
    QCOMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 0.0);

    // Reopening restores the file as the secondary after the primary, with its offset.
    QVERIFY(open(video));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_VERIFY_WITH_TIMEOUT(!sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")).isEmpty(),
                             kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"),
                 sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")));
    QCOMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, QStringLiteral("/Show 01.srt")));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 1.5);
    // The stored visibility applies to the reopened clip.
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("no"));
    page->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_V, Qt::ShiftModifier);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("yes"));

    // An explicit Off is remembered and restores nothing.
    QVERIFY(QMetaObject::invokeMethod(mpv, "selectSecondarySubtitleTrack", Q_ARG(int, 0)));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));
    QCOMPARE(niratan::player::PlaybackHistory::at_data_root().secondary_subtitle_selection(key),
             std::optional(niratan::player::SubtitleSelection{}));
    QVERIFY(open(other));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(open(video));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, QStringLiteral("/Show 01.srt")));
    QTest::qWait(300);
    QCOMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));

    // A remembered file that no longer exists restores nothing, silently.
    QVERIFY(niratan::player::PlaybackHistory::at_data_root().save_secondary_subtitle_selection(
        key, elsewhere + QStringLiteral("/gone.srt")));
    QVERIFY(open(other));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(open(video));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, QStringLiteral("/Show 01.srt")));
    QTest::qWait(300);
    QCOMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));
    QVERIFY(page->property("osdTitle").toString() !=
            QStringLiteral("Could not load the secondary subtitles."));

    // Nothing is remembered while playback positions are not.
    const auto settings_file = niratan::storage::data_root() / "settings.json";
    QJsonObject settings = niratan::storage::read_json_file(settings_file).document.object();
    settings.insert(QStringLiteral("videoRememberPlaybackPosition"), false);
    QVERIFY(niratan::storage::write_json_file(settings_file, QJsonDocument(settings)));
    QVERIFY(QMetaObject::invokeMethod(mpv, "reloadVideoSettings"));
    QVERIFY(open(other));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(QMetaObject::invokeMethod(mpv, "loadSecondarySubtitle",
                                      Q_ARG(QUrl, QUrl::fromLocalFile(chinese))));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"),
                 sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")));
    QCOMPARE(niratan::player::PlaybackHistory::at_data_root().secondary_subtitle_selection(
                 QFileInfo(other).absoluteFilePath()),
             std::nullopt);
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

    VideoTranslationFlowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_video_translation.moc"
