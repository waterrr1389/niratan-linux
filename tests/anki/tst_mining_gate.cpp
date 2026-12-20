// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/anki/mining_gate.h"

#include <QTest>

#include <string>
#include <string_view>

using niratan::anki::DuplicateLookupResult;
using niratan::anki::FieldMappings;
using niratan::anki::gate_anki_mining;
using niratan::anki::MiningContext;
using niratan::anki::MiningResult;
using niratan::anki::MiningSettings;
using niratan::anki::MiningStatus;
using niratan::anki::needs_sasayaki_audio;
using niratan::anki::needs_video_audio_clip;
using niratan::anki::needs_video_screenshot;
using niratan::anki::Strings;
using niratan::anki::VideoMiningContext;

namespace {

MiningSettings configured() {
    MiningSettings settings;
    settings.selected_deck = "Mining";
    settings.selected_note_type = "Lapis";
    return settings;
}

MiningContext with_video(const VideoMiningContext& video = {}) {
    MiningContext context;
    context.video = video;
    return context;
}

// Answers the gate's duplicate lookup with a fixed result and records how
// often and for which expression it was asked.
struct LookupSpy {
    DuplicateLookupResult result;
    int calls = 0;
    std::string expression;

    niratan::anki::DuplicateLookup as_function() {
        return [this](std::string_view word) {
            ++calls;
            expression = std::string(word);
            return result;
        };
    }
};

const std::string kConfigureMessage = "Configure Anki deck and model first.";
const std::string kAudioClipMessage = "Unable to capture the subtitle audio clip.";

// A lookup that reports no duplicate, for cases about the media checks.
niratan::anki::DuplicateLookup clean_lookup() {
    return [](std::string_view) { return DuplicateLookupResult{}; };
}

}  // namespace

class MiningGateTest : public QObject {
    Q_OBJECT

   private slots:
    void missing_deck_fails_before_the_lookup();
    void missing_note_type_fails_before_the_lookup();
    void an_empty_name_counts_as_selected();
    void an_empty_expression_is_not_replaced();
    void a_missing_audio_clip_fails();
    void the_screenshot_error_message_wins();
    void screenshot_needs_an_exact_handlebar_value();
    void audio_clip_needs_an_exact_handlebar_value();
    void sasayaki_audio_needs_an_exact_handlebar_value();
};

void MiningGateTest::missing_deck_fails_before_the_lookup() {
    MiningSettings settings = configured();
    settings.selected_deck.reset();
    LookupSpy spy;
    spy.result = {true, {7}};

    const auto result = gate_anki_mining(settings, {}, {}, spy.as_function());

    QVERIFY(result.has_value());
    QCOMPARE(result->status, MiningStatus::failed);
    QCOMPARE(result->message, kConfigureMessage);
    QCOMPARE(result->note_id, std::optional<std::int64_t>{});
    QCOMPARE(spy.calls, 0);
}

void MiningGateTest::missing_note_type_fails_before_the_lookup() {
    MiningSettings settings = configured();
    settings.selected_note_type.reset();
    LookupSpy spy;
    spy.result = {true, {7}};

    const auto result = gate_anki_mining(settings, {}, {}, spy.as_function());

    QVERIFY(result.has_value());
    QCOMPARE(result->status, MiningStatus::failed);
    QCOMPARE(result->message, kConfigureMessage);
    QCOMPARE(spy.calls, 0);
}

void MiningGateTest::an_empty_name_counts_as_selected() {
    MiningSettings settings;
    settings.selected_deck = "";
    settings.selected_note_type = "";
    LookupSpy spy;

    const auto result = gate_anki_mining(settings, {}, {}, spy.as_function());

    QVERIFY(!result.has_value());
    QCOMPARE(spy.calls, 1);
}

void MiningGateTest::an_empty_expression_is_not_replaced() {
    const Strings content = {{"expression", ""}};
    LookupSpy spy;

    gate_anki_mining(configured(), content, {}, spy.as_function());

    QCOMPARE(spy.expression, std::string());
}

void MiningGateTest::a_missing_audio_clip_fails() {
    MiningSettings settings = configured();
    settings.needs_video_audio_clip = true;

    const auto result = gate_anki_mining(settings, {}, with_video(), clean_lookup());

    QVERIFY(result.has_value());
    QCOMPARE(result->status, MiningStatus::failed);
    QCOMPARE(result->message, kAudioClipMessage);
    QCOMPARE(result->note_id, std::optional<std::int64_t>{});
}

void MiningGateTest::the_screenshot_error_message_wins() {
    MiningSettings settings = configured();
    settings.needs_video_screenshot = true;
    VideoMiningContext video;
    video.screenshot_error_message = "The frame was not written.";

    const auto result = gate_anki_mining(settings, {}, with_video(video), clean_lookup());

    QVERIFY(result.has_value());
    QCOMPARE(result->message, std::string("The frame was not written."));
}

void MiningGateTest::screenshot_needs_an_exact_handlebar_value() {
    QVERIFY(needs_video_screenshot({{"Picture", "{book-cover}"}}));
    QVERIFY(needs_video_screenshot({{"Image", "{video-screenshot}"}}));
    QVERIFY(!needs_video_screenshot({{"Image", "{video-screenshot}-brief"}}));
    QVERIFY(!needs_video_screenshot({{"Image", "{book-cover-brief}"}}));
    QVERIFY(!needs_video_screenshot({{"Image", " {book-cover}"}}));
    QVERIFY(!needs_video_screenshot({}));
}

void MiningGateTest::audio_clip_needs_an_exact_handlebar_value() {
    QVERIFY(needs_video_audio_clip({{"Audio", "{sasayaki-audio}"}}));
    QVERIFY(needs_video_audio_clip({{"Audio", "{video-audio-clip}"}}));
    QVERIFY(!needs_video_audio_clip({{"Audio", "{audio}"}}));
    QVERIFY(!needs_video_audio_clip({{"Audio", "{sasayaki-audio-clip}"}}));
    QVERIFY(!needs_video_audio_clip({}));
}

void MiningGateTest::sasayaki_audio_needs_an_exact_handlebar_value() {
    QVERIFY(needs_sasayaki_audio({{"Sound", "{sasayaki-audio}"}}));
    QVERIFY(!needs_sasayaki_audio({{"Sound", "{sasayaki-audio-clip}"}}));
    QVERIFY(!needs_sasayaki_audio({{"Sound", "{audio}"}}));
    QVERIFY(!needs_sasayaki_audio({{"Sound", "prefix{sasayaki-audio}"}}));
    QVERIFY(!needs_sasayaki_audio({}));
    QVERIFY(needs_sasayaki_audio({{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}}));
}

QTEST_APPLESS_MAIN(MiningGateTest)
#include "tst_mining_gate.moc"
