// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/player/subtitle_default.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using niratan::player::best_subtitle_sidecar;
using niratan::player::EmbeddedSubtitleActivation;
using niratan::player::EmbeddedSubtitleDefault;
using niratan::player::existing_external_subtitle_track_id;
using niratan::player::is_japanese_subtitle_track;
using niratan::player::plan_subtitle_first_open;
using niratan::player::preferred_embedded_subtitle_track;
using niratan::player::primary_subtitle_selection_path;
using niratan::player::resolve_subtitle_restore;
using niratan::player::SubtitleRestoreKind;
using niratan::player::SubtitleRestoreResolution;
using niratan::player::SubtitleSelection;
using niratan::player::SubtitleTrackIdentity;
using niratan::player::VideoTrack;
using niratan::player::VideoTrackType;

namespace {

const auto kJapanese = QStringLiteral("ja");
const auto kEnglish = QStringLiteral("en");

QUrl media(const QDir& dir, const QString& name) {
    return QUrl::fromLocalFile(dir.filePath(name));
}

bool write_file(const QDir& dir, const QString& name, const QByteArray& bytes = {}) {
    QFile file(dir.filePath(name));
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

VideoTrack track(int id, const QString& title, VideoTrackType type = VideoTrackType::subtitle,
                 std::optional<QString> language = std::nullopt,
                 std::optional<QString> external = std::nullopt, bool image = false,
                 bool selected = false) {
    return VideoTrack{id,           type,     title, language, QStringLiteral("ass"),
                      std::nullopt, external, image, selected};
}

QString absolute(const QDir& dir, const QString& name) {
    return QFileInfo(dir.filePath(name)).absoluteFilePath();
}

std::optional<int> preferred_id(const QList<VideoTrack>& tracks,
                                const QString& language = kJapanese) {
    const auto preferred = preferred_embedded_subtitle_track(tracks, language);
    if (!preferred) {
        return std::nullopt;
    }
    return preferred->id;
}

}  // namespace

class SubtitleDefaultTest : public QObject {
    Q_OBJECT

   private slots:
    void embedded_englishComesFirstOnlyWhenWanted() {
        const auto spoken = [](int id, const QString& title, const QString& language,
                               bool image = false) {
            return track(id, title, VideoTrackType::subtitle, language, std::nullopt, image);
        };
        const QList<VideoTrack> tracks{
            spoken(1, "Signs & Songs", "eng"), spoken(2, "日本語", "jpn"),
            spoken(3, "English (SDH)", "eng"), spoken(4, "Full", "en-US", true),
            spoken(5, "Full", "en-US"),        spoken(6, "Français", "fre")};
        QCOMPARE(preferred_id(tracks, kEnglish), 5);
        QCOMPARE(preferred_id(tracks, kJapanese), 2);
        QCOMPARE(preferred_id(tracks.mid(0, 4), kEnglish), 3);
        QCOMPARE(preferred_id(tracks.mid(0, 2), kEnglish), 2);
        QCOMPARE(preferred_id(tracks.mid(0, 1), kEnglish), 1);
        QCOMPARE(preferred_id({track(7, "english")}, kEnglish), 7);
        // Without an English one as before.
        QCOMPARE(preferred_id({tracks[1], tracks[5]}, kEnglish), 2);
        QCOMPARE(preferred_id({tracks[4]}, kJapanese), std::nullopt);
    }

    void embedded_partialAndForeignTracksAreNoEnglishDefault() {
        const auto spoken = [](int id, const QString& title, const QString& language,
                               bool forced = false) {
            auto result = track(id, title, VideoTrackType::subtitle, language);
            result.forced = forced;
            return result;
        };
        QCOMPARE(preferred_id({spoken(1, "", "eng", true), spoken(2, "", "eng")}, kEnglish), 2);
        QCOMPARE(preferred_id({spoken(1, "Commentary", "eng"), spoken(2, "", "eng")}, kEnglish), 2);
        const auto styled = spoken(3, "Japanese (English styling)", "jpn");
        QCOMPARE(preferred_id({styled, spoken(4, "", "eng")}, kEnglish), 4);
        // Only a partial one: a Japanese track is taken as before.
        QCOMPARE(preferred_id({spoken(1, "", "eng", true), styled}, kEnglish), 3);
        QCOMPARE(preferred_id({spoken(5, "English", "fre")}, kEnglish), std::nullopt);
        QCOMPARE(preferred_id({spoken(5, "English", "und")}, kEnglish), 5);
        // Nothing changes under a Japanese profile.
        QCOMPARE(preferred_id({spoken(1, "", "jpn", true), spoken(2, "", "jpn")}, kJapanese), 1);
        QCOMPARE(preferred_id({spoken(1, "Commentary", "jpn"), spoken(2, "", "jpn")}, kJapanese),
                 1);
    }

    void sidecar_exactStemWinsInExtensionOrder() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode 01.mkv")));
        for (const auto& extension : {QStringLiteral("srt"), QStringLiteral("vtt"),
                                      QStringLiteral("ass"), QStringLiteral("ssa")}) {
            QVERIFY(write_file(dir, QStringLiteral("Episode 01.") + extension));
        }
        QVERIFY(write_file(dir, QStringLiteral("Episode 01.ja.srt")));
        const QUrl episode = media(dir, QStringLiteral("Episode 01.mkv"));
        QCOMPARE(
            best_subtitle_sidecar(episode, kEnglish),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.srt")))));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode 01.srt"))));
        QCOMPARE(
            best_subtitle_sidecar(episode, kEnglish),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.vtt")))));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode 01.vtt"))));
        QCOMPARE(
            best_subtitle_sidecar(episode, kEnglish),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.ass")))));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode 01.ass"))));
        QCOMPARE(
            best_subtitle_sidecar(episode, kEnglish),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.ssa")))));

        QVERIFY(write_file(dir, QStringLiteral("Episode 02.SRT")));
        QCOMPARE(
            best_subtitle_sidecar(media(dir, QStringLiteral("Episode 02.mkv")), kJapanese),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 02.SRT")))));
    }

    // What a video opens with that has no remembered choice, by the profile's
    // language. "V" is the video; "V 2.mkv" is another one beside it.
    void sidecar_theWantedLanguageWins_data() {
        QTest::addColumn<QStringList>("files");
        QTest::addColumn<QString>("japanese");
        QTest::addColumn<QString>("english");
        const auto row = [](const QStringList& files, const char* japanese, const char* english) {
            QTest::newRow(qPrintable(files.join(QStringLiteral(" + "))))
                << files << QString::fromLatin1(japanese) << QString::fromLatin1(english);
        };
        row({"V.srt", "V.ja.srt"}, "V.ja.srt", "V.srt");
        row({"V.srt", "V.ja.ass"}, "V.ja.ass", "V.srt");
        row({"V.ass", "V.ja.srt"}, "V.ja.srt", "V.ass");
        row({"V.SRT", "V.ja.srt"}, "V.ja.srt", "V.SRT");
        row({"V.srt", "V.en.srt"}, "V.srt", "V.en.srt");
        row({"V.srt", "V.en.srt", "V.ja.srt"}, "V.ja.srt", "V.en.srt");
        row({"V.en.srt", "V.ja.srt"}, "V.ja.srt", "V.en.srt");
        row({"V.en.srt", "V.ja.ass"}, "V.ja.ass", "V.en.srt");
        row({"V.en.ass", "V.ja.srt"}, "V.ja.srt", "V.en.ass");
        row({"V.ja.srt", "V.ja.2.ass"}, "V.ja.2.ass", "V.ja.srt");
        row({"V.ja.2.srt", "V.ja.3.srt"}, "V.ja.3.srt", "V.ja.2.srt");
        row({"V.ja.9.srt", "V.ja.10.ass"}, "V.ja.10.ass", "V.ja.9.srt");
        row({"V.srt", "V.en.sdh.srt"}, "V.srt", "V.en.sdh.srt");
        row({"V.srt", "V.JPSC.ass"}, "V.srt", "V.srt");
        row({"V.srt", "V.en-ja.srt"}, "V.srt", "V.srt");
        row({"V.srt", "V.ja.forced.srt"}, "V.srt", "V.srt");
        row({"V.srt", "V.en.forced.srt"}, "V.srt", "V.srt");
        row({"V.srt", "V 2.mkv", "V 2.ja.srt"}, "V.srt", "V.srt");
        row({"V.srt", "V 2.mkv", "V 2.en.srt"}, "V.srt", "V.srt");
        row({"V.2.mkv", "V.2.srt"}, "", "");
        row({"V.ja.forced.srt"}, "V.ja.forced.srt", "V.ja.forced.srt");
        row({"V.ja.forced.srt", "V.en.srt"}, "V.en.srt", "V.en.srt");
        row({"V en France.srt", "V.srt"}, "V.srt", "V.srt");
        row({"V.srt", "V.ja-JP.srt"}, "V.ja-JP.srt", "V.srt");
        row({"V.srt", "V.jpn.srt"}, "V.jpn.srt", "V.srt");
        row({"V.srt", "V.ja[cc].srt"}, "V.ja[cc].srt", "V.srt");
        row({"V.srt", "V ja.srt"}, "V ja.srt", "V.srt");
    }

    void sidecar_theWantedLanguageWins() {
        QFETCH(QStringList, files);
        QFETCH(QString, japanese);
        QFETCH(QString, english);
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("V.mkv")));
        for (const auto& file : files) {
            QVERIFY(write_file(dir, file));
        }
        const auto best = [&dir](const QString& language) {
            const auto found = best_subtitle_sidecar(media(dir, QStringLiteral("V.mkv")), language);
            return found ? found->fileName() : QString();
        };
        QCOMPARE(best(kJapanese), japanese);
        QCOMPARE(best(kEnglish), english);
    }

    void sidecar_uppercaseExtensionFollowsPriority() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode.mkv")));
        QVERIFY(write_file(dir, QStringLiteral("Episode.SRT")));
        QVERIFY(write_file(dir, QStringLiteral("Episode.VTT")));
        const QUrl episode = media(dir, QStringLiteral("Episode.mkv"));
        QCOMPARE(best_subtitle_sidecar(episode, kJapanese),
                 std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode.SRT")))));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode.SRT"))));
        QCOMPARE(best_subtitle_sidecar(episode, kJapanese),
                 std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode.VTT")))));
        QVERIFY(write_file(dir, QStringLiteral("Episode.srt")));
        QCOMPARE(best_subtitle_sidecar(episode, kJapanese),
                 std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode.srt")))));
    }

    void sidecar_suffixedEntriesMatchAnySuffixWithoutHiddenNames() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode 01.mkv")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 01.ja.SRT")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 01 en.ass")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 01x.srt")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 01.txt")));
        const QUrl episode = media(dir, QStringLiteral("Episode 01.mkv"));
        QCOMPARE(
            best_subtitle_sidecar(episode, kJapanese),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.ja.SRT")))));

        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode 01.ja.SRT"))));
        QCOMPARE(
            best_subtitle_sidecar(episode, kJapanese),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01 en.ass")))));

        QVERIFY(write_file(dir, QStringLiteral("Episode 01.banana.srt")));
        QCOMPARE(best_subtitle_sidecar(episode, kJapanese),
                 std::optional(
                     QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 01.banana.srt")))));

        const QDir hidden(temporary.filePath(QStringLiteral("hidden")));
        QVERIFY(QDir().mkpath(hidden.path()));
        QVERIFY(write_file(hidden, QStringLiteral(".Episode.mkv")));
        QVERIFY(write_file(hidden, QStringLiteral(".Episode.ja.srt")));
        QCOMPARE(best_subtitle_sidecar(media(hidden, QStringLiteral(".Episode.mkv")), kJapanese),
                 std::nullopt);
    }

    void sidecar_extensionPriorityThenNaturalFilenameOrder() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode.mkv")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 10.srt")));
        QVERIFY(write_file(dir, QStringLiteral("Episode 2.srt")));
        const QUrl episode = media(dir, QStringLiteral("Episode.mkv"));
        QCOMPARE(
            best_subtitle_sidecar(episode, kJapanese),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 2.srt")))));

        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode 2.srt"))));
        QVERIFY(write_file(dir, QStringLiteral("Episode 2.ass")));
        QCOMPARE(
            best_subtitle_sidecar(episode, kJapanese),
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode 10.srt")))));
    }

    void sidecar_nonFileMissingDirectoryAndNoCandidatesYieldNone() {
        QCOMPARE(best_subtitle_sidecar(QUrl(QStringLiteral("https://example.com/Episode.mkv")),
                                       kJapanese),
                 std::nullopt);
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QCOMPARE(
            best_subtitle_sidecar(
                media(QDir(temporary.path()), QStringLiteral("missing/Episode.mkv")), kJapanese),
            std::nullopt);
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode.mkv")));
        QVERIFY(write_file(dir, QStringLiteral("Episode.srt")));
        QCOMPARE(best_subtitle_sidecar(media(dir, QStringLiteral("Episode.mkv")), kJapanese),
                 std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode.srt")))));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Episode.srt"))));
        QVERIFY(write_file(dir, QStringLiteral("Other.srt")));
        QVERIFY(write_file(dir, QStringLiteral("Episode01.ja.srt")));
        QCOMPARE(best_subtitle_sidecar(media(dir, QStringLiteral("Episode.mkv")), kJapanese),
                 std::nullopt);

        const QDir blocked(temporary.filePath(QStringLiteral("blocked")));
        QVERIFY(QDir().mkpath(blocked.path()));
        QVERIFY(write_file(blocked, QStringLiteral("Episode.mkv")));
        QVERIFY(write_file(blocked, QStringLiteral("Episode.ja.srt")));
        QVERIFY(QFile::setPermissions(blocked.path(), QFileDevice::Permissions{}));
        const auto unreadable =
            best_subtitle_sidecar(media(blocked, QStringLiteral("Episode.mkv")), kJapanese);
        QVERIFY(QFile::setPermissions(blocked.path(),
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                          QFileDevice::ExeOwner));
        QCOMPARE(unreadable, std::nullopt);
    }

    void restore_resolvesRememberedChoiceBeforeDefaults() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("external.srt")));
        const QString external = absolute(dir, QStringLiteral("external.srt"));

        QCOMPARE(resolve_subtitle_restore(std::monostate{}, {}, false),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::off, {}, 0}));
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{external}, {}, false),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::external,
                                            QUrl::fromLocalFile(external), 0}));
        QCOMPARE(
            resolve_subtitle_restore(
                SubtitleSelection{
                    QUrl::fromLocalFile(dir.filePath(QStringLiteral("gone.srt"))).toLocalFile()},
                {}, false)
                .kind,
            SubtitleRestoreKind::unavailable);

        const SubtitleTrackIdentity saved{2, std::optional<int>(5), QStringLiteral("Full"),
                                          QStringLiteral("jpn"), QStringLiteral("ass")};
        const QList<VideoTrack> loaded{
            track(9, QStringLiteral("Full"), VideoTrackType::subtitle, QStringLiteral("jpn"))};
        auto with_index = loaded;
        with_index[0].ff_index = 5;
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{saved}, with_index, false),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::waiting_for_tracks, {}, 0}));
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{saved}, with_index, true),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::embedded_track, {}, 9}));
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{saved}, loaded, true),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::embedded_track, {}, 9}));
        auto other = loaded;
        other[0].title = QStringLiteral("Other");
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{saved}, other, true),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::unavailable, {}, 0}));
        QCOMPARE(resolve_subtitle_restore(SubtitleSelection{saved}, {}, true),
                 (SubtitleRestoreResolution{SubtitleRestoreKind::waiting_for_tracks, {}, 0}));
    }

    void firstOpen_sidecarTakesExternalPathWithoutEmbeddedFallback() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode.mkv")));
        QVERIFY(write_file(dir, QStringLiteral("Episode.ja.srt"),
                           QByteArrayLiteral("not a subtitle document")));
        const auto plan =
            plan_subtitle_first_open(media(dir, QStringLiteral("Episode.mkv")), kJapanese);
        QCOMPARE(
            plan.sidecar,
            std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Episode.ja.srt")))));
        QVERIFY(!plan.wait_for_embedded_default);

        const auto missing =
            plan_subtitle_first_open(media(dir, QStringLiteral("Other.mkv")), kJapanese);
        QCOMPARE(missing.sidecar, std::nullopt);
        QVERIFY(missing.wait_for_embedded_default);

        const QUrl valid = QUrl::fromLocalFile(dir.filePath(QStringLiteral("Primary.srt")));
        QCOMPARE(primary_subtitle_selection_path(
                     valid, QByteArrayLiteral("1\n00:00:00,000 --> 00:00:01,000\n字幕\n")),
                 std::optional(QUrl::fromLocalFile(absolute(dir, QStringLiteral("Primary.srt")))));
        QCOMPARE(primary_subtitle_selection_path(
                     QUrl::fromLocalFile(dir.filePath(QStringLiteral("Broken.srt"))),
                     QByteArrayLiteral("not a subtitle document")),
                 std::nullopt);
        QCOMPARE(primary_subtitle_selection_path(
                     QUrl::fromLocalFile(dir.filePath(QStringLiteral("Primary.txt"))),
                     QByteArrayLiteral("1\n00:00:00,000 --> 00:00:01,000\n字幕\n")),
                 std::nullopt);
    }

    void existingExternalTrack_usesResolvedSymlinkPathAndSkipsEffectsAndNonSubtitles() {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QDir dir(temporary.path());
        QVERIFY(write_file(dir, QStringLiteral("Episode.srt")));
        QVERIFY(write_file(dir, QStringLiteral("Other.srt")));
        const QString target = absolute(dir, QStringLiteral("Episode.srt"));
        const QString other = absolute(dir, QStringLiteral("Other.srt"));
        const QString link = dir.filePath(QStringLiteral("Sidecar.srt"));
        QVERIFY(QFile::link(target, link));

        const QList<VideoTrack> tracks{
            track(1, QStringLiteral("Audio"), VideoTrackType::audio, {}, target),
            track(2, QStringLiteral("__niratan_internal_ass_effects__"), VideoTrackType::subtitle,
                  {}, link),
            track(3, QStringLiteral("Other"), VideoTrackType::subtitle, {}, other),
            track(0, QStringLiteral("Invalid"), VideoTrackType::subtitle, {}, target),
            track(4, QStringLiteral("Sidecar"), VideoTrackType::subtitle, {}, target),
        };
        QCOMPARE(existing_external_subtitle_track_id(QUrl::fromLocalFile(link), tracks),
                 std::optional<int>(4));
        QCOMPARE(existing_external_subtitle_track_id(QUrl::fromLocalFile(target), tracks),
                 std::optional<int>(4));
        QCOMPARE(existing_external_subtitle_track_id(
                     QUrl::fromLocalFile(dir.filePath(QStringLiteral("None.srt"))), tracks),
                 std::nullopt);
    }

    void embeddedDefault_waitsForLoadedSnapshotAndConsumesOnce() {
        EmbeddedSubtitleDefault pending;
        pending.wait_for_tracks();
        const QList<VideoTrack> tracks{
            track(1, QStringLiteral("Full"), VideoTrackType::subtitle, QStringLiteral("jpn"))};
        QCOMPARE(pending.apply_if_ready(false, tracks, false, kJapanese), std::nullopt);
        QVERIFY(pending.awaiting());
        const auto activation = pending.apply_if_ready(true, tracks, false, kJapanese);
        QVERIFY(activation.has_value());
        QCOMPARE(activation->track_id, 1);
        QVERIFY(!pending.awaiting());
        QCOMPARE(pending.apply_if_ready(true, tracks, false, kJapanese), std::nullopt);

        pending.wait_for_tracks();
        QCOMPARE(pending.apply_if_ready(true, {}, false, kJapanese), std::nullopt);
        QVERIFY(!pending.awaiting());
    }

    void embeddedDefault_leavesExistingPrimaryOrSelectedSubtitleAlone() {
        EmbeddedSubtitleDefault pending;
        const QList<VideoTrack> tracks{
            track(1, QStringLiteral("Full"), VideoTrackType::subtitle, QStringLiteral("jpn")),
            track(2, QStringLiteral("Audio"), VideoTrackType::audio, QStringLiteral("jpn"))};
        pending.wait_for_tracks();
        QCOMPARE(pending.apply_if_ready(true, tracks, true, kJapanese), std::nullopt);
        QVERIFY(!pending.awaiting());

        pending.wait_for_tracks();
        auto selected = tracks;
        selected[0].is_selected = true;
        QCOMPARE(pending.apply_if_ready(true, selected, false, kJapanese), std::nullopt);
        QVERIFY(!pending.awaiting());

        pending.wait_for_tracks();
        auto audio_selected = tracks;
        audio_selected[1].is_selected = true;
        QCOMPARE(pending.apply_if_ready(true, audio_selected, false, kJapanese),
                 std::optional(EmbeddedSubtitleActivation{1, false, false, true}));
    }

    void embeddedDefault_isInvalidatedByNewMediaOrExplicitChoices() {
        EmbeddedSubtitleDefault pending;
        const QList<VideoTrack> tracks{
            track(1, QStringLiteral("Full"), VideoTrackType::subtitle, QStringLiteral("jpn"))};
        pending.wait_for_tracks();
        pending.invalidate();
        QVERIFY(!pending.awaiting());
        QCOMPARE(pending.apply_if_ready(true, tracks, false, kJapanese), std::nullopt);

        pending.wait_for_tracks();
        pending.invalidate();
        pending.wait_for_tracks();
        QVERIFY(pending.awaiting());
    }

    void preferredTrack_requiresJapaneseEmbeddedSubtitles() {
        using enum VideoTrackType;
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("English"), subtitle, QStringLiteral("eng")),
                          track(2, QStringLiteral("日本語"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(2));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("English"), subtitle, QStringLiteral("eng")),
                          track(2, QStringLiteral("Commentary"), subtitle, QStringLiteral("eng"))}),
            std::nullopt);
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Signs & Songs"), subtitle, QStringLiteral("ja")),
                          track(2, QStringLiteral("Full"), subtitle, QStringLiteral("ja"))}),
            std::optional<int>(2));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Forced"), subtitle, QStringLiteral("JPN")),
                          track(2, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(2));
        QCOMPARE(preferred_id({track(1, QStringLiteral("PGS"), subtitle, QStringLiteral("jpn"),
                                     std::nullopt, true),
                               track(2, QStringLiteral("Text"), subtitle, QStringLiteral("jpn"))}),
                 std::optional<int>(2));
        QCOMPARE(preferred_id({track(1, QStringLiteral("PGS"), subtitle, QStringLiteral("jpn"),
                                     std::nullopt, true)}),
                 std::optional<int>(1));
        QCOMPARE(preferred_id({track(1, QStringLiteral("日本語字幕")),
                               track(2, QStringLiteral("Untitled"))}),
                 std::optional<int>(1));
        QCOMPARE(preferred_id({track(1, QStringLiteral("Japanese (CC)"))}), std::optional<int>(1));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Full"), subtitle, QStringLiteral("ja-JP"))}),
            std::optional<int>(1));
        QCOMPARE(preferred_id({track(1, QStringLiteral("Sidecar"), subtitle, QStringLiteral("jpn"),
                                     QStringLiteral("/tmp/a.ass"))}),
                 std::nullopt);
        QCOMPARE(preferred_id({track(1, QStringLiteral("Audio"), audio, QStringLiteral("jpn"))}),
                 std::nullopt);
        QCOMPARE(
            preferred_id({track(3, QStringLiteral("Dialogue A"), subtitle, QStringLiteral("jpn")),
                          track(4, QStringLiteral("Dialogue B"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(3));
        QVERIFY(is_japanese_subtitle_track(
            track(1, QStringLiteral("番組"), subtitle, QStringLiteral("JA"))));
        QVERIFY(!is_japanese_subtitle_track(
            track(1, QStringLiteral("Full"), subtitle, QStringLiteral("japanese-ish"))));

        QCOMPARE(preferred_id({track(1, QStringLiteral("Full"), subtitle, QStringLiteral("JP"))}),
                 std::optional<int>(1));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Full"), subtitle, QStringLiteral("JAPANESE"))}),
            std::optional<int>(1));
        QCOMPARE(preferred_id(
                     {track(1, QStringLiteral("jAPanEse (CC)"), subtitle, QStringLiteral("eng"))}),
                 std::optional<int>(1));
    }

    void preferredTrack_rankPenalizesPartialTitlesAndImages() {
        using enum VideoTrackType;
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Signs"), subtitle, QStringLiteral("jpn")),
                          track(2, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(2));
        QCOMPARE(preferred_id({track(1, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn"),
                                     std::nullopt, true),
                               track(2, QStringLiteral("Signs"), subtitle, QStringLiteral("jpn"))}),
                 std::optional<int>(1));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("看板"), subtitle, QStringLiteral("jpn")),
                          track(2, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(2));
        QCOMPARE(
            preferred_id({track(1, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn")),
                          track(2, QStringLiteral("歌詞"), subtitle, QStringLiteral("jpn"))}),
            std::optional<int>(1));
        for (const auto& title :
             {QStringLiteral("SONGS"), QStringLiteral("FORCED"), QStringLiteral("歌詞")}) {
            QCOMPARE(preferred_id(
                         {track(1, title, subtitle, QStringLiteral("jpn")),
                          track(2, QStringLiteral("Dialogue"), subtitle, QStringLiteral("jpn"))}),
                     std::optional<int>(2));
        }
    }
};

QTEST_APPLESS_MAIN(SubtitleDefaultTest)
#include "tst_subtitle_default.moc"
