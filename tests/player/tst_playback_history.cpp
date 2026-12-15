// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for PlaybackHistory, following script/test_video_playback_history.swift
// and VideoPlaybackHistoryStore.updatePlaybackState, markWatched,
// clearProgress and VideoPlaybackState.isResumable/progress in
// Features/Video/VideoPlaybackHistoryStore.swift. Open and restore follow
// VideoPlayerViewModel.openPlaylistItem and script/test_video_playback_model.swift.
// Subtitle selection follows VideoSubtitleTrackIdentity and
// VideoPlaybackHistoryStore.save(subtitleSelection:for:).

#include "services/player/playback_history.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTest>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using niratan::player::PlaybackHistory;
using niratan::player::PlaybackState;
using niratan::player::ResumeOptions;
using niratan::player::SubtitleSelection;
using niratan::player::SubtitleTrackIdentity;

namespace {

const QString kShow = QStringLiteral("/tmp/Show 01.mkv");
const QDateTime kDate = QDateTime::fromSecsSinceEpoch(1'700'000'000, QTimeZone::UTC);
// kDate as Foundation's timeIntervalSinceReferenceDate.
constexpr double kDateReference = 1'700'000'000.0 - 978'307'200.0;

std::filesystem::path path_in(const QTemporaryDir& dir, const char* name) {
    return std::filesystem::path(dir.path().toStdString()) / name;
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream << text;
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

QJsonObject read_object(const std::filesystem::path& path) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(read_text(path))).object();
}

void write_object(const std::filesystem::path& path, const QJsonObject& object) {
    write_text(path, QJsonDocument(object).toJson().toStdString());
}

}  // namespace

class PlaybackHistoryTest : public QObject {
    Q_OBJECT

   private slots:
    void subtitleSelection_isIndependentOfProgress() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        const SubtitleSelection embedded = SubtitleTrackIdentity{
            2, 5, QStringLiteral("Full dialogue"), QStringLiteral("jpn"), QStringLiteral("ass")};
        QCOMPARE(history.subtitle_selection(kShow), std::nullopt);
        QVERIFY(history.save_subtitle_selection(kShow, embedded));
        QCOMPARE(history.subtitle_selection(kShow), std::optional(embedded));
        const auto entry = read_object(history.file()).value("subtitleSelections").toObject()
            .value(kShow).toObject();
        QCOMPARE(entry.value("embedded").toObject().value("_0").toObject().value("ffIndex"),
                 QJsonValue(5));
        QVERIFY(history.save(kShow, 42, 100, kDate));
        history.prepare_open(kShow, true, true);
        QCOMPARE(history.subtitle_selection(kShow), std::optional(embedded));
        const QString subtitle = QStringLiteral("/tmp/字幕.ass");
        QVERIFY(history.save_subtitle_selection(kShow, subtitle));
        QCOMPARE(history.subtitle_selection(kShow), std::optional(SubtitleSelection(subtitle)));
        QVERIFY(history.save_subtitle_selection(kShow, std::monostate{}));
        QCOMPARE(history.subtitle_selection(kShow), std::optional(SubtitleSelection{}));
        QCOMPARE(read_object(history.file()).value("externalSubtitlePaths").toObject().value(kShow),
                 QJsonValue(subtitle));
        QVERIFY(!history.save_subtitle_selection(kShow, std::monostate{}));
    }

    void subtitleIdentity_prefersStreamOrIdThenUniqueMetadata() {
        using niratan::player::matching_subtitle_track_id;
        const SubtitleTrackIdentity saved{2, 5, QStringLiteral("Full"), QStringLiteral("jpn"), {}};
        const SubtitleTrackIdentity same_index{7, 5, QStringLiteral("Other"), {}, {}};
        const SubtitleTrackIdentity same_id{2, 4, QStringLiteral("Signs"), {}, {}};
        const SubtitleTrackIdentity same_metadata{9, 10, saved.title, saved.language, saved.codec};
        QCOMPARE(matching_subtitle_track_id(saved, {same_id, same_index, same_metadata}),
                 std::optional(7));
        auto without_index = saved;
        without_index.stream_index.reset();
        QCOMPARE(matching_subtitle_track_id(without_index, {same_id, same_metadata}), std::optional(2));
        QCOMPARE(matching_subtitle_track_id(saved, {same_id, same_metadata}), std::optional(9));
        QCOMPARE(matching_subtitle_track_id(saved, {same_id, same_metadata, saved}), std::optional(2));
        auto duplicate = same_metadata;
        duplicate.id = 10;
        QCOMPARE(matching_subtitle_track_id(saved, {same_metadata, duplicate}), std::nullopt);
    }

    void save_midway_resumesAtSavedPosition() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        QVERIFY(history.save(kShow, 42.5, 100, kDate));
        QCOMPARE(history.resume_position(kShow), std::optional<double>(42.5));
    }

    void save_nearEnd_recordsFinishedStateWithoutRestorePoint() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 42.5, 100, kDate);
        QVERIFY(history.save(kShow, 98, 100, kDate));
        QCOMPARE(history.resume_position(kShow), std::nullopt);
        const auto state = history.state(kShow);
        QVERIFY(state.has_value());
        QVERIFY(state->finished);
        QCOMPARE(state->position, 100.0);
        QCOMPARE(state->duration, std::optional<double>(100.0));
        QVERIFY(!read_object(history.file()).value("positions").toObject().contains(kShow));
    }

    void save_ninetyNineOfHundred_isFinished() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 99, 100, kDate);
        QCOMPARE(history.resume_position(kShow), std::nullopt);
        QVERIFY(history.state(kShow)->finished);
    }

    void save_unknownDuration_removesEntry() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 42.5, 100, kDate);
        QVERIFY(history.save(kShow, 1, 0, kDate));
        QCOMPARE(history.resume_position(kShow), std::nullopt);
        QCOMPARE(history.state(kShow), std::nullopt);
    }

    void save_underTwoSeconds_removesEntry() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 42.5, 100, kDate);
        QVERIFY(history.save(kShow, 1.9, 100, kDate));
        QCOMPARE(history.state(kShow), std::nullopt);
    }

    void save_nothingStoredAndTooEarly_reportsNoChange() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        QVERIFY(!history.save(kShow, 1, 100, kDate));
    }

    void save_preservesPositionDurationAndDate() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 45, 100, kDate);
        const auto state = history.state(kShow);
        QVERIFY(state.has_value());
        QCOMPARE(state->position, 45.0);
        QCOMPARE(state->duration, std::optional<double>(100.0));
        QCOMPARE(state->updated_at, kDate);
        QVERIFY(!state->finished);
        QVERIFY(state->resume_options.empty());
        QCOMPARE(history.resume_position(kShow), std::optional<double>(45.0));
    }

    void save_writesSwiftSnapshotMembers() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 45, 100, kDate);
        const auto document = read_object(history.file());
        QCOMPARE(document.value("positions").toObject().value(kShow).toDouble(), 45.0);
        const auto state = document.value("playbackStates").toObject().value(kShow).toObject();
        QCOMPARE(state.value("position").toDouble(), 45.0);
        QCOMPARE(state.value("duration").toDouble(), 100.0);
        QCOMPARE(state.value("updatedAt").toDouble(), kDateReference);
        QCOMPARE(state.value("isFinished").toBool(true), false);
        QVERIFY(state.value("resumeOptions").isObject());
    }

    void save_keepsSubtitleMembers() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const QJsonObject selections{{kShow, QJsonObject{{"off", QJsonObject{}}}}};
        const QJsonObject paths{{kShow, QStringLiteral("/tmp/Show 01.srt")}};
        write_object(file, {{"subtitleSelections", selections}, {"externalSubtitlePaths", paths}});
        PlaybackHistory history(file);
        history.save(kShow, 45, 100, kDate);
        const auto document = read_object(file);
        QCOMPARE(document.value("subtitleSelections").toObject(), selections);
        QCOMPARE(document.value("externalSubtitlePaths").toObject(), paths);
    }

    void clear_removesStateAndPosition() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.save(kShow, 45, 100, kDate);
        QVERIFY(history.clear(kShow));
        QCOMPARE(history.state(kShow), std::nullopt);
        const auto document = read_object(history.file());
        QVERIFY(!document.value("positions").toObject().contains(kShow));
        QVERIFY(!document.value("playbackStates").toObject().contains(kShow));
        QVERIFY(!history.clear(kShow));
    }

    void markWatched_isFinishedWithFullProgressAndNoRestorePoint() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        QVERIFY(history.mark_watched(kShow, 100.0, kDate));
        const auto state = history.state(kShow);
        QVERIFY(state.has_value());
        QVERIFY(state->finished);
        QCOMPARE(state->progress(), std::optional<double>(1.0));
        QCOMPARE(history.resume_position(kShow), std::nullopt);
        QVERIFY(!history.mark_watched(kShow, 100.0, kDate));
    }

    void markWatched_unknownDuration_storesZeroPosition() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        history.mark_watched(kShow, std::nullopt, kDate);
        const auto state = history.state(kShow);
        QVERIFY(state.has_value());
        QCOMPARE(state->position, 0.0);
        QCOMPARE(state->duration, std::nullopt);
        QVERIFY(!read_object(history.file()).value("playbackStates").toObject().value(kShow)
                     .toObject().contains("duration"));
    }

    void legacyPosition_readsAsStateWithoutDuration() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        write_object(file, {{"positions", QJsonObject{{kShow, 37}}}});
        PlaybackHistory history(file);
        const auto state = history.state(kShow);
        QVERIFY(state.has_value());
        QCOMPARE(state->position, 37.0);
        QCOMPARE(state->duration, std::nullopt);
        QCOMPARE(state->updated_at, QDateTime::fromSecsSinceEpoch(-62'135'596'800, QTimeZone::UTC));
        QCOMPARE(history.resume_position(kShow), std::optional<double>(37.0));
    }

    void legacyEncodedState_decodesWithEmptyOptionsAndUnfinished() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const QJsonObject state{{"position", 12}, {"duration", 100}, {"updatedAt", kDateReference}};
        write_object(file, {{"playbackStates", QJsonObject{{kShow, state}}}});
        PlaybackHistory history(file);
        const auto read = history.state(kShow);
        QVERIFY(read.has_value());
        QVERIFY(!read->finished);
        QVERIFY(read->resume_options.empty());
        QCOMPARE(read->updated_at, kDate);
        QCOMPARE(history.resume_position(kShow), std::optional<double>(12.0));
    }

    void finishedState_isNotResumableEvenWithLegacyPosition() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const QJsonObject state{{"position", 100}, {"duration", 100}, {"updatedAt", kDateReference},
                                {"isFinished", true}};
        write_object(file, {{"positions", QJsonObject{{kShow, 40}}},
                            {"playbackStates", QJsonObject{{kShow, state}}}});
        QCOMPARE(PlaybackHistory(file).resume_position(kShow), std::nullopt);
    }

    void resumable_followsSwiftThresholds() {
        const auto state = [](double position, std::optional<double> duration, bool finished = false) {
            PlaybackState result;
            result.position = position;
            result.duration = duration;
            result.finished = finished;
            return result;
        };
        QVERIFY(!state(1.9, 100).resumable());
        QVERIFY(state(2, 100).resumable());
        QVERIFY(state(97, 100).resumable());
        QVERIFY(!state(98, 100).resumable());
        QVERIFY(state(500, std::nullopt).resumable());
        QVERIFY(state(500, 0).resumable());
        QVERIFY(!state(50, 100, true).resumable());
    }

    void statesForUsesStoredStateBeforeLegacyPositionAndOmitsAbsentKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto file = path_in(dir, "history.json");
        const QString legacy = QStringLiteral("/videos/Legacy.mkv");
        const QString absent = QStringLiteral("/videos/Absent.mkv");
        const QJsonObject state{{"position", 100},
                                {"duration", 100},
                                {"updatedAt", kDateReference},
                                {"isFinished", true}};
        write_object(file,
                     {{"positions", QJsonObject{{kShow, 40}, {legacy, 15}}},
                      {"playbackStates", QJsonObject{{kShow, state}}}});
        const PlaybackHistory history(file);

        const auto states = history.states_for({kShow, legacy, absent});
        QCOMPARE(states.size(), 2);
        QCOMPARE(std::optional(states.value(kShow)), history.state(kShow));
        QVERIFY(states.value(kShow).finished);
        QCOMPARE(std::optional(states.value(legacy)), history.state(legacy));
        QCOMPARE(states.value(legacy).position, 15.0);
        QVERIFY(!states.contains(absent));
    }

    void progress_clampsAndNeedsDuration() {
        PlaybackState state;
        state.position = 150;
        state.duration = 100;
        QCOMPARE(state.progress(), std::optional<double>(1.0));
        state.position = 25;
        QCOMPARE(state.progress(), std::optional<double>(0.25));
        state.duration = std::nullopt;
        QCOMPARE(state.progress(), std::nullopt);
        state.duration = 0;
        QCOMPARE(state.progress(), std::nullopt);
        state.finished = true;
        QCOMPARE(state.progress(), std::optional<double>(1.0));
    }

    void missingFile_migratesEarlierLinuxPositions() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const auto legacy = path_in(dir, "legacy.json");
        write_object(legacy, {{kShow, QJsonObject{{"position", 37}, {"duration", 100}}}});
        PlaybackHistory history(file, legacy);
        QCOMPARE(history.resume_position(kShow), std::optional<double>(37.0));
        const QString other = QStringLiteral("/tmp/Other.mkv");
        history.save(other, 20, 100, kDate);
        const auto positions = read_object(file).value("positions").toObject();
        QCOMPARE(positions.value(kShow).toDouble(), 37.0);
        QCOMPARE(positions.value(other).toDouble(), 20.0);
    }

    void existingFile_ignoresEarlierLinuxPositions() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const auto legacy = path_in(dir, "legacy.json");
        write_object(file, {{"positions", QJsonObject{}}});
        write_object(legacy, {{kShow, QJsonObject{{"position", 37}}}});
        QCOMPARE(PlaybackHistory(file, legacy).resume_position(kShow), std::nullopt);
    }

    void damagedFile_readsEmptyAndIsNotReplaced() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        write_text(file, "{ damaged");
        PlaybackHistory history(file);
        QCOMPARE(history.state(kShow), std::nullopt);
        QVERIFY(!history.save(kShow, 45, 100, kDate));
        QCOMPARE(read_text(file), std::string("{ damaged"));
    }

    void undecodableSnapshot_readsEmptyAndStartsOver() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        write_object(file, {{"positions", QJsonObject{{kShow, QStringLiteral("forty")}}}});
        PlaybackHistory history(file);
        QCOMPARE(history.state(kShow), std::nullopt);
        QVERIFY(history.save(kShow, 45, 100, kDate));
        QCOMPARE(history.resume_position(kShow), std::optional<double>(45.0));
    }

    void emptyPath_storesNothing() {
        PlaybackHistory history{std::filesystem::path{}};
        QVERIFY(!history.save(kShow, 45, 100, kDate));
        QCOMPARE(history.state(kShow), std::nullopt);
    }

    void openFromBeginning_clearsOutgoingProgressButKeepsSubtitleSelection() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        const QJsonObject selections{{kShow, QJsonObject{{"off", QJsonObject{}}}}};
        write_object(history.file(), {{"subtitleSelections", selections}});
        const ResumeOptions options{1.6, 0.45, -0.35, niratan::player::AudioOff{}};
        QVERIFY(history.save(kShow, 73, 120, options, kDate));
        const auto opened = history.prepare_open(kShow, false, true);
        QCOMPARE(opened.position, std::optional<double>(0));
        QVERIFY(opened.options.empty());
        QCOMPARE(history.state(kShow), std::nullopt);
        QCOMPARE(read_object(history.file()).value("subtitleSelections").toObject(), selections);
    }

    void openWithHistory_restoresPerVideoOptionsAndPosition() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        const ResumeOptions options{1.6, 0.45, -0.35, niratan::player::AudioOff{}};
        QVERIFY(history.save(kShow, 64, 120, options, kDate));
        const auto opened = history.prepare_open(kShow, true, false);
        QCOMPARE(opened.position, std::optional<double>(64));
        QCOMPARE(opened.options, options);
        QCOMPARE(history.prepare_open(kShow, false, false), niratan::player::PlaybackOpenState{});
        QCOMPARE(history.prepare_open(QStringLiteral("/tmp/Other.mkv"), true, false),
                 niratan::player::PlaybackOpenState{});
    }

    // B1 of notes/specs/player-secondary-sid.md (D5): the secondary selection
    // uses the subtitleSelections encoding under its own member, Off explicit,
    // without touching the primary selection or externalSubtitlePaths.
    void secondarySelection_encodedLikeThePrimary() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        const QString other = QStringLiteral("/tmp/Other.mkv");
        const SubtitleTrackIdentity embedded{3, 5, QStringLiteral("English"), QStringLiteral("eng"),
                                             QStringLiteral("subrip")};
        const QString translation = QStringLiteral("/tmp/翻訳 01.zh.srt");
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::nullopt);

        QVERIFY(history.save_secondary_subtitle_selection(kShow, embedded));
        QCOMPARE(history.secondary_subtitle_selection(kShow),
                 std::optional(SubtitleSelection(embedded)));
        QCOMPARE(history.secondary_subtitle_selection(other), std::nullopt);
        QCOMPARE(history.subtitle_selection(kShow), std::nullopt);
        const QJsonObject identity{{"trackID", 3},
                                   {"ffIndex", 5},
                                   {"title", "English"},
                                   {"language", "eng"},
                                   {"codec", "subrip"}};
        QCOMPARE(read_object(history.file()).value("secondarySubtitleSelections").toObject(),
                 (QJsonObject{{kShow, QJsonObject{{"embedded", QJsonObject{{"_0", identity}}}}}}));
        QVERIFY(!history.save_secondary_subtitle_selection(kShow, embedded));

        QVERIFY(history.save_secondary_subtitle_selection(kShow, translation));
        QCOMPARE(history.secondary_subtitle_selection(kShow),
                 std::optional(SubtitleSelection(translation)));
        auto document = read_object(history.file());
        QCOMPARE(document.value("secondarySubtitleSelections").toObject().value(kShow).toObject(),
                 (QJsonObject{{"external", QJsonObject{{"path", translation}}}}));
        QCOMPARE(document.value("externalSubtitlePaths").toObject(), QJsonObject{});
        QCOMPARE(document.value("subtitleSelections").toObject(), QJsonObject{});

        QVERIFY(history.save_secondary_subtitle_selection(kShow, std::monostate{}));
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::optional(SubtitleSelection{}));
        QCOMPARE(read_object(history.file())
                     .value("secondarySubtitleSelections")
                     .toObject()
                     .value(kShow)
                     .toObject(),
                 (QJsonObject{{"off", QJsonObject{}}}));
        QVERIFY(!history.save_secondary_subtitle_selection(kShow, std::monostate{}));

        // An embedded identity without a stream index round-trips without one.
        const SubtitleTrackIdentity legacy{2, std::nullopt, QStringLiteral(""), {}, {}};
        QVERIFY(history.save_secondary_subtitle_selection(other, legacy));
        QCOMPARE(history.secondary_subtitle_selection(other),
                 std::optional(SubtitleSelection(legacy)));
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::optional(SubtitleSelection{}));
    }

    void secondarySelection_independentOfPrimaryAndProgress() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const QJsonObject positions{{kShow, 40}};
        const QJsonObject selections{{kShow, QJsonObject{{"off", QJsonObject{}}}}};
        const QJsonObject paths{{kShow, QStringLiteral("/tmp/Show 01.srt")}};
        const QJsonObject unknown{{"kept", true}};
        write_object(file,
                     {{"positions", positions},
                      {"subtitleSelections", selections},
                      {"externalSubtitlePaths", paths},
                      {"futureMember", unknown}});
        PlaybackHistory history(file);
        const QString translation = QStringLiteral("/tmp/Show 01.en.vtt");
        QVERIFY(history.save_secondary_subtitle_selection(kShow, translation));
        auto document = read_object(file);
        QCOMPARE(document.value("positions").toObject(), positions);
        QCOMPARE(document.value("subtitleSelections").toObject(), selections);
        QCOMPARE(document.value("externalSubtitlePaths").toObject(), paths);
        QCOMPARE(document.value("futureMember").toObject(), unknown);

        // Progress, an explicit start and the primary selection keep it.
        QVERIFY(history.save(kShow, 45, 100, kDate));
        QVERIFY(history.save_subtitle_selection(kShow, QStringLiteral("/tmp/Show 01.ass")));
        history.prepare_open(kShow, true, true);
        QVERIFY(!history.state(kShow));
        QCOMPARE(history.secondary_subtitle_selection(kShow),
                 std::optional(SubtitleSelection(translation)));
        QCOMPARE(history.subtitle_selection(kShow),
                 std::optional(SubtitleSelection(QStringLiteral("/tmp/Show 01.ass"))));
    }

    void secondarySelection_ignoresEmptyKeyAndBadMembers() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        write_object(file,
                     {{"positions", QJsonObject{{kShow, 40}}},
                      {"secondarySubtitleSelections", QJsonArray{1, 2}},
                      {"secondarySubtitlePaths", QJsonArray{3}}});
        PlaybackHistory history(file);
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::nullopt);
        QCOMPARE(history.resume_position(kShow), std::optional<double>(40.0));
        QVERIFY(!history.save_secondary_subtitle_selection(QString(), std::monostate{}));
        QCOMPARE(history.secondary_subtitle_selection(QString()), std::nullopt);
        QVERIFY(history.save_secondary_subtitle_selection(kShow, std::monostate{}));
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::optional(SubtitleSelection{}));
        QCOMPARE(history.resume_position(kShow), std::optional<double>(40.0));

        // An entry of no known shape reads as none.
        write_object(file,
                     {{"secondarySubtitleSelections",
                       QJsonObject{{kShow, QJsonObject{{"remote", QJsonObject{}}}}}}});
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::nullopt);
    }

    // B2 (D5): an older secondarySubtitlePaths entry reads as a path selection
    // until the key gets a secondarySubtitleSelections entry; saving drops it
    // for that key only.
    void secondarySelection_readsLegacyPathAndDropsItOnSave() {
        QTemporaryDir dir;
        const auto file = path_in(dir, "history.json");
        const QString old_translation = QStringLiteral("/tmp/Show 01.en.srt");
        const QString other = QStringLiteral("/tmp/Other.mkv");
        const QString other_translation = QStringLiteral("/tmp/Other.en.srt");
        write_object(file,
                     {{"secondarySubtitlePaths",
                       QJsonObject{{kShow, old_translation},
                                   {other, other_translation},
                                   {QStringLiteral("/tmp/Empty.mkv"), QString()}}}});
        PlaybackHistory history(file);
        QCOMPARE(history.secondary_subtitle_selection(kShow),
                 std::optional(SubtitleSelection(old_translation)));
        QCOMPARE(history.secondary_subtitle_selection(QStringLiteral("/tmp/Empty.mkv")),
                 std::nullopt);

        QVERIFY(history.save_secondary_subtitle_selection(kShow, std::monostate{}));
        QCOMPARE(history.secondary_subtitle_selection(kShow), std::optional(SubtitleSelection{}));
        auto document = read_object(file);
        QVERIFY(!document.value("secondarySubtitlePaths").toObject().contains(kShow));
        QCOMPARE(document.value("secondarySubtitlePaths").toObject().value(other),
                 QJsonValue(other_translation));
        QCOMPARE(history.secondary_subtitle_selection(other),
                 std::optional(SubtitleSelection(other_translation)));

        // A selection entry wins over a legacy path for the same key.
        write_object(file,
                     {{"secondarySubtitleSelections",
                       QJsonObject{{other, QJsonObject{{"off", QJsonObject{}}}}}},
                      {"secondarySubtitlePaths", QJsonObject{{other, other_translation}}}});
        QCOMPARE(history.secondary_subtitle_selection(other), std::optional(SubtitleSelection{}));
    }

    // B3 (D4): the secondary delay is stored with the other resume options and
    // comes back, clamped, when the video is opened again.
    void saveOptions_keepsTheSecondaryDelay() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        ResumeOptions options{1.6, 0.45, -0.35, niratan::player::AudioOff{}};
        options.secondary_subtitle_delay = -1.5;
        QVERIFY(history.save(kShow, 64, 120, options, kDate));
        QCOMPARE(read_object(history.file())
                     .value("playbackStates")
                     .toObject()
                     .value(kShow)
                     .toObject()
                     .value("resumeOptions")
                     .toObject()
                     .value("secondarySubtitleDelay"),
                 QJsonValue(-1.5));
        QCOMPARE(history.prepare_open(kShow, true, false).options, options);
        QCOMPARE(history.prepare_open(kShow, false, false).options, ResumeOptions{});

        options.secondary_subtitle_delay = 90;
        QVERIFY(history.save(kShow, 64, 120, options, kDate));
        QCOMPARE(history.prepare_open(kShow, true, false).options.secondary_subtitle_delay,
                 std::optional<double>(60));
    }

    void saveOptions_finishingClearsThem() {
        QTemporaryDir dir;
        PlaybackHistory history(path_in(dir, "history.json"));
        const ResumeOptions options{1.6, 0.45, -0.35, niratan::player::AudioOff{}};
        QVERIFY(history.save(kShow, 64, 120, options, kDate));
        const auto saved = history.state(kShow);
        QVERIFY(saved);
        QCOMPARE(saved->resume_options, options);
        QVERIFY(history.save(kShow, 119, 120, options, kDate));
        const auto finished = history.state(kShow);
        QVERIFY(finished);
        QVERIFY(finished->finished);
        QVERIFY(finished->resume_options.empty());
    }
};

QTEST_APPLESS_MAIN(PlaybackHistoryTest)
#include "tst_playback_history.moc"
