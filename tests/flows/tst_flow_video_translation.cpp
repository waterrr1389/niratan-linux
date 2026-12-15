// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow: a secondary subtitle drawn by mpv (notes/specs/player-secondary-sid.md,
// Decisions D1-D9), through the real Video window and its MpvItem with a file
// mpv actually loads: a silent WAV named like a video, next to its Japanese
// sidecar (Show 01.srt) and an English sidecar (Show 01.en.srt) that mpv's
// sub-auto adds as a second track, plus a Chinese file in another folder.
//
// The window opens the clip; Niratan's sidecar policy makes the Japanese file
// the primary, following VideoPlayerScreen+Subtitles.swift. The test then
// opens the Chinese file as the secondary subtitle and reads mpv's own
// properties back through the engine (MpvItem.mpvProperty): secondary-sid
// names the added track while sid stays the Japanese one (D2), Shift+V flips
// secondary-sub-visibility and stores videoSecondarySubtitleVisible (D3), the
// secondary offset writes secondary-sub-delay (D4), changing the primary keeps
// the secondary and choosing the secondary's track as primary turns it Off
// (D2, D7), a file that cannot be added shows the OSD notice and keeps the
// previous secondary (D8), another clip clears it and reopening restores the
// track and offset (D4, D5, D7), and an explicit Off is remembered (D5). The
// Study transcript and mining never see the secondary text (D6, D9), and the
// page draws no translation line of its own (D1).
//
// mpv renders into the Quick scene graph only through the OpenGL RHI, so main
// selects it as the application does on a desktop.

#include "data_root.h"

#include "services/player/mining_history_store.h"
#include "services/player/playback_history.h"
#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"
#include "viewmodels/player/player_study_view_model.h"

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

// Twelve seconds of 8 kHz mono silence: a file mpv loads and plays without a
// video decoder.
QByteArray silent_wav() {
    constexpr quint32 rate = 8000;
    constexpr quint32 seconds = 12;
    constexpr quint32 data = rate * 2 * seconds;
    QByteArray bytes;
    const auto u32 = [&bytes](quint32 value) {
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.append(char((value >> shift) & 0xff));
        }
    };
    const auto u16 = [&bytes](quint16 value) {
        bytes.append(char(value & 0xff));
        bytes.append(char(value >> 8));
    };
    bytes.append("RIFF");
    u32(36 + data);
    bytes.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(rate);
    u32(rate * 2);
    u16(2);
    u16(16);
    bytes.append("data");
    u32(data);
    bytes.append(QByteArray(data, '\0'));
    return bytes;
}

QString write_file(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        return {};
    }
    return path;
}

QQuickItem* item_named(QQuickItem* root, const QString& name) {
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

// mpv's string form of a property, read through the engine; empty when the
// engine cannot be asked.
QString mpv_property(QQuickItem* mpv, const char* name) {
    QString value;
    if (!QMetaObject::invokeMethod(mpv, "mpvProperty", Q_RETURN_ARG(QString, value),
                                   Q_ARG(QString, QString::fromLatin1(name)))) {
        return {};
    }
    return value;
}

// The mpv ID of the subtitle track whose external file ends with suffix, as a
// string comparable with sid and secondary-sid; empty when none.
QString sub_track_id(QQuickItem* mpv, const QString& suffix) {
    for (const QVariant& entry : mpv->property("tracks").toList()) {
        const QVariantMap track = entry.toMap();
        if (track.value(QStringLiteral("type")).toString() == QStringLiteral("sub") &&
            track.value(QStringLiteral("externalFilename")).toString().endsWith(suffix)) {
            return QString::number(track.value(QStringLiteral("id")).toInt());
        }
    }
    return {};
}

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
    void secondary_subtitle_follows_mpv_and_is_remembered();
};

void VideoTranslationFlowTest::secondary_subtitle_follows_mpv_and_is_remembered() {
    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    const QString folder = QDir(root).filePath(QStringLiteral("Show"));
    const QString elsewhere = QDir(root).filePath(QStringLiteral("Translations"));
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(QDir().mkpath(elsewhere));
    const QByteArray wav = silent_wav();
    const QString video = write_file(folder + QStringLiteral("/Show 01.mkv"), wav);
    const QString other = write_file(folder + QStringLiteral("/Show 02.mkv"), wav);
    const QString japanese = write_file(folder + QStringLiteral("/Show 01.srt"), kJapanese);
    const QString english = write_file(folder + QStringLiteral("/Show 01.en.srt"), kEnglish);
    const QString chinese = write_file(elsewhere + QStringLiteral("/episode one.zh.srt"), kChinese);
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

    // D1: the page has no translation line of its own.
    QVERIFY2(item_named(window->contentItem(), QStringLiteral("subtitleTranslationText")) ==
                 nullptr,
             "the page still draws a translation line");

    // D2: Open Secondary Subtitles adds the file without making it the primary.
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

    // D6: rows and search know only the Japanese text.
    QVERIFY(!rows_mention_secondary(*study));
    study->set_search(QStringLiteral("月亮"));
    QCOMPARE(study->search_match_count(), 0);
    study->set_search(QStringLiteral("月"));
    QCOMPARE(study->search_match_count(), 1);
    study->set_search({});

    // D9: in the second cue mpv shows both lines, and mining takes the Japanese.
    QVERIFY(niratan::player::MiningHistoryStore::at_data_root().clear());
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 4.5)));
    QTRY_COMPARE(mpv->property("subtitleText").toString(), QStringLiteral("月も見える"));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-text"), QStringLiteral("月亮也是"));
    QTRY_VERIFY(study->can_mine());
    study->mineCurrentSubtitle();
    const auto items = niratan::player::MiningHistoryStore::at_data_root().load_snapshot().items;
    QCOMPARE(items.size(), 1u);
    QCOMPARE(items.front().subtitle_text, std::string("月も見える"));

    // D3: Shift+V hides and shows mpv's secondary subtitle and stores the choice.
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

    // D2, D7: another primary keeps the secondary; the secondary's own track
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

    // D8: a file mpv cannot add shows the notice and keeps the secondary.
    const QString missing = elsewhere + QStringLiteral("/missing.srt");
    QVERIFY(QMetaObject::invokeMethod(mpv, "loadSecondarySubtitle",
                                      Q_ARG(QUrl, QUrl::fromLocalFile(missing))));
    QTRY_COMPARE(page->property("osdTitle").toString(),
                 QStringLiteral("Could not load the secondary subtitles."));
    QCOMPARE(mpv_property(mpv, "secondary-sid"), chinese_id);

    // D4: the secondary offset reaches mpv and is kept with the resume position.
    QVERIFY(mpv->setProperty("secondarySubtitleDelay", 1.5));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 1.5);
    QCOMPARE(mpv_property(mpv, "sub-delay").toDouble(), 0.0);
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 6.5)));
    QTRY_VERIFY(mpv->property("position").toDouble() >= 6.0);

    // D7: another clip starts without a secondary subtitle or offset.
    QVERIFY(open(other));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"), QStringLiteral("no"));
    QCOMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 0.0);

    // D5: reopening restores the file as the secondary after the primary, with its offset.
    QVERIFY(open(video));
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_VERIFY_WITH_TIMEOUT(!sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")).isEmpty(),
                             kLoadTimeoutMs);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sid"),
                 sub_track_id(mpv, QStringLiteral("/episode one.zh.srt")));
    QCOMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, QStringLiteral("/Show 01.srt")));
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-delay").toDouble(), 1.5);
    // D3: the stored visibility applies to the reopened clip.
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("no"));
    page->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_V, Qt::ShiftModifier);
    QTRY_COMPARE(mpv_property(mpv, "secondary-sub-visibility"), QStringLiteral("yes"));

    // D5: an explicit Off is remembered and restores nothing.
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

    // D5: a remembered file that no longer exists restores nothing, silently.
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

    // D5: nothing is remembered while playback positions are not.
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
    // Keep profile, cache, settings and temp paths out of the developer's home.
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
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    VideoTranslationFlowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_video_translation.moc"
