// SPDX-License-Identifier: GPL-3.0-or-later
// VideoPlaybackHistoryStore.swift: VideoPlaybackResumeOptions and VideoAudioTrackIdentity;
// script/test_video_playback_model.swift: per-video options restoration.

#include "services/player/resume_options.h"

#include <QTest>

namespace niratan::player {
namespace {

const AudioTrackIdentity kJapanese{2, 8, QStringLiteral("Japanese Audio"), QStringLiteral("jpn"),
                                   QStringLiteral("aac")};

class ResumeOptionsTest : public QObject {
    Q_OBJECT

   private slots:
    void capture_omitsDefaultsAndNormalizesChanges() {
        const auto off = capture_resume_options(1, 0.004, -0.004, {{kJapanese, false}});
        QCOMPARE(off, (ResumeOptions{{}, {}, {}, AudioOff{}}));
        QCOMPARE(capture_resume_options(1.61, 100, -100, {{kJapanese, true}}),
                 (ResumeOptions{1.6, 60, -30, kJapanese}));
        QVERIFY(capture_resume_options(1, 0, 0, {}).empty());
    }

    void restore_normalizesDecodedValuesWithoutOmittingDefaults() {
        QCOMPARE(normalize_resume_options({0.24, 0, 42, {}}), (ResumeOptions{0.25, 0, 30, {}}));
    }

    void match_prefersStreamIndexOrTrackIdAndThenUniqueMetadata() {
        auto current = kJapanese;
        current.track_id = 9;
        const AudioTrackIdentity id_collision{2, 7, QStringLiteral("English"), {}, {}};
        QCOMPARE(matching_audio_track_id(kJapanese, {{id_collision, true}, {current, false}}),
                 std::optional<qint64>(9));
        current.ff_index = 10;
        QCOMPARE(matching_audio_track_id(kJapanese, {{id_collision, true}, {current, false}}),
                 std::optional<qint64>(9));
        auto legacy = kJapanese;
        legacy.ff_index.reset();
        QCOMPARE(matching_audio_track_id(legacy, {{id_collision, true}, {current, false}}),
                 std::optional<qint64>(2));
        auto duplicate = current;
        duplicate.track_id = 10;
        QCOMPARE(matching_audio_track_id(kJapanese, {{current, true}, {duplicate, false}}),
                 std::nullopt);
    }

    void codable_matchesSwiftEnumAndOptionalKeys() {
        const ResumeOptions selected{1.6, 0.45, -0.35, kJapanese};
        const QJsonObject identity{{"trackID", 2},
                                   {"ffIndex", 8},
                                   {"title", "Japanese Audio"},
                                   {"language", "jpn"},
                                   {"codec", "aac"}};
        const QJsonObject embedded{{"embedded", QJsonObject{{"_0", identity}}}};
        QCOMPARE(encode_resume_options(selected),
                 (QJsonObject{{"speed", 1.6},
                              {"subtitleDelay", 0.45},
                              {"audioDelay", -0.35},
                              {"audioSelection", embedded}}));
        QCOMPARE(decode_resume_options(encode_resume_options(selected)), std::optional(selected));
        const QJsonObject off{{"audioSelection", QJsonObject{{"off", QJsonObject{}}}}};
        const ResumeOptions disabled{{}, {}, {}, AudioOff{}};
        QCOMPARE(decode_resume_options(off), std::optional(disabled));
        QCOMPARE(encode_resume_options(disabled), off);
        QCOMPARE(decode_resume_options({{"audioSelection", QJsonObject{{"embedded", identity}}}}),
                 std::nullopt);
    }

    // B3 of notes/specs/player-secondary-sid.md (D4): the secondary delay
    // follows the subtitle delay's capture and clamp rules.
    void secondaryDelay_capturedLikeTheSubtitleDelay() {
        auto expected = ResumeOptions{};
        expected.secondary_subtitle_delay = -1.25;
        QCOMPARE(capture_resume_options(1, 0, 0, {}, -1.25), expected);
        QVERIFY(!capture_resume_options(1, 0, 0, {}, -1.25).empty());
        QVERIFY(capture_resume_options(1, 0, 0, {}, 0.004).empty());
        QVERIFY(capture_resume_options(1, 0, 0, {}, -0.004).empty());
        expected.secondary_subtitle_delay = 0.005;
        QCOMPARE(capture_resume_options(1, 0, 0, {}, 0.005), expected);
        expected.secondary_subtitle_delay = 60;
        QCOMPARE(capture_resume_options(1, 0, 0, {}, 75), expected);
        expected.secondary_subtitle_delay = -60;
        QCOMPARE(capture_resume_options(1, 0, 0, {}, -75), expected);

        auto stored = ResumeOptions{};
        stored.secondary_subtitle_delay = 61;
        auto clamped = ResumeOptions{};
        clamped.secondary_subtitle_delay = 60;
        QCOMPARE(normalize_resume_options(stored), clamped);
        stored.secondary_subtitle_delay = 0;
        QCOMPARE(normalize_resume_options(stored), stored);
    }

    void secondaryDelay_encodedNextToTheSubtitleDelay() {
        ResumeOptions options{1.6, 0.45, -0.35, AudioOff{}};
        options.secondary_subtitle_delay = -2.5;
        const QJsonObject encoded{{"speed", 1.6},
                                  {"subtitleDelay", 0.45},
                                  {"audioDelay", -0.35},
                                  {"audioSelection", QJsonObject{{"off", QJsonObject{}}}},
                                  {"secondarySubtitleDelay", -2.5}};
        QCOMPARE(encode_resume_options(options), encoded);
        QCOMPARE(decode_resume_options(encoded), std::optional(options));
        QVERIFY(!encode_resume_options(ResumeOptions{{}, 0.45, {}, {}})
                     .contains(QStringLiteral("secondarySubtitleDelay")));

        // Swift ignores the key, so a damaged value never invalidates the options.
        const QJsonObject damaged{{"subtitleDelay", 0.45}, {"secondarySubtitleDelay", "x"}};
        QCOMPARE(decode_resume_options(damaged), std::optional(ResumeOptions{{}, 0.45, {}, {}}));
        QCOMPARE(decode_resume_options({{"secondarySubtitleDelay", QJsonValue::Null}}),
                 std::optional(ResumeOptions{}));
    }
};

}  // namespace
}  // namespace niratan::player

QTEST_APPLESS_MAIN(niratan::player::ResumeOptionsTest)
#include "tst_resume_options.moc"
