// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/dictionary/audio_source.h"

#include <QTest>

#include <set>
#include <string>
#include <vector>

using niratan::dictionary::AudioSource;
using niratan::dictionary::default_audio_source;
using niratan::dictionary::legacy_local_audio_urls;
using niratan::dictionary::local_audio_source;
using niratan::dictionary::synchronizing_local_source;

namespace {

const std::string canonical_url = "http://127.0.0.1/audio";
const std::string legacy_url = "http://localhost/audio";

AudioSource canonical_source() {
    return AudioSource{"Local", canonical_url};
}

AudioSource legacy_local(bool enabled = true) {
    return AudioSource{"Legacy Local", legacy_url, enabled};
}

AudioSource source_a() {
    return AudioSource{"A", "https://a.example"};
}

AudioSource source_b() {
    return AudioSource{"B", "https://b.example"};
}

std::set<std::string> legacy_urls() {
    return {legacy_url};
}

}  // namespace

class AudioSourceTest : public QObject {
    Q_OBJECT

   private slots:
    void a_local_source_keeps_its_position_and_enabled_state();
    void a_newly_enabled_local_source_starts_at_the_top();
    void disabling_removes_canonical_and_legacy_sources();

    void the_first_local_source_decides_the_enabled_state();
    void built_in_audio_sources_keep_their_defaults();
};

void AudioSourceTest::a_local_source_keeps_its_position_and_enabled_state() {
    const std::vector<AudioSource> sources{source_a(), source_b(), legacy_local(false)};

    const auto result =
        synchronizing_local_source(sources, true, canonical_source(), legacy_urls());

    const std::vector<AudioSource> expected{
        source_a(),
        source_b(),
        AudioSource{"Local", canonical_url, false},
    };
    QCOMPARE(result, expected);
}

void AudioSourceTest::a_newly_enabled_local_source_starts_at_the_top() {
    const std::vector<AudioSource> sources{source_a(), source_b()};

    const auto result =
        synchronizing_local_source(sources, true, canonical_source(), legacy_urls());

    const std::vector<AudioSource> expected{canonical_source(), source_a(), source_b()};
    QCOMPARE(result, expected);
}

void AudioSourceTest::disabling_removes_canonical_and_legacy_sources() {
    const std::vector<AudioSource> sources{
        source_a(),
        legacy_local(false),
        canonical_source(),
        source_b(),
    };

    const auto result =
        synchronizing_local_source(sources, false, canonical_source(), legacy_urls());

    const std::vector<AudioSource> expected{source_a(), source_b()};
    QCOMPARE(result, expected);
}

void AudioSourceTest::the_first_local_source_decides_the_enabled_state() {
    const std::vector<AudioSource> sources{
        source_a(),
        legacy_local(false),
        canonical_source(),
    };

    const auto result =
        synchronizing_local_source(sources, true, canonical_source(), legacy_urls());

    const std::vector<AudioSource> expected{
        source_a(),
        AudioSource{"Local", canonical_url, false},
    };
    QCOMPARE(result, expected);
}

void AudioSourceTest::built_in_audio_sources_keep_their_defaults() {
    QCOMPARE(
        default_audio_source(),
        (AudioSource{"Default",
                     "https://hoshi-reader.manhhaoo-do.workers.dev/?term={term}&reading={reading}",
                     true, true}));
    QCOMPARE(local_audio_source(),
             (AudioSource{"Local",
                          "http://localhost:18765/localaudio/get/?term={term}&reading={reading}",
                          true, false}));
    QCOMPARE(legacy_local_audio_urls(),
             std::vector<std::string>{
                 "http://localhost:8765/localaudio/get/?term={term}&reading={reading}"});
}

QTEST_APPLESS_MAIN(AudioSourceTest)
#include "tst_audio_source.moc"
