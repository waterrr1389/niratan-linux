// SPDX-License-Identifier: GPL-3.0-or-later
//
// The script bridge between the generated dictionary popup and the C++ side,
// loaded the way DictionaryPage.qml does it: the popup shell from
// services/dictionary/popup_html, then the WebChannel library and bridge.js
// injected into the loaded document. Messages posted through
// window.webkit.messageHandlers must reach the registered dictionaryBridge
// object.

#include "services/dictionary/popup_assets.h"
#include "services/dictionary/popup_html.h"

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"

#include <QGuiApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTimer>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <string>

namespace {

QString evaluate(QWebEnginePage& page, const QString& script) {
    QString result;
    bool finished = false;
    QEventLoop loop;
    page.runJavaScript(script, [&](const QVariant& value) {
        result = value.toString();
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    loop.exec();
    return finished ? result : QString();
}

// The shell renders one entry; only the bridge is under test, so the entry
// carries the fields the popup script reads and no glossaries.
QJsonArray entries_fixture() {
    QJsonObject entry;
    entry.insert(QStringLiteral("expression"), QStringLiteral("decide"));
    entry.insert(QStringLiteral("reading"), QStringLiteral("decide"));
    entry.insert(QStringLiteral("matched"), QStringLiteral("decide"));
    entry.insert(QStringLiteral("deinflectionTraces"), QJsonArray{});
    entry.insert(QStringLiteral("deinflectionTrace"), QJsonArray{});
    entry.insert(QStringLiteral("glossaries"), QJsonArray{});
    entry.insert(QStringLiteral("frequencies"), QJsonArray{});
    entry.insert(QStringLiteral("pitches"), QJsonArray{});
    entry.insert(QStringLiteral("rules"), QJsonArray{});
    return QJsonArray{entry};
}

}  // namespace

class MiningBridgeProbe : public QObject {
    Q_OBJECT

   public slots:
    void mineEntry(int id, const QVariant& data) { emit mineReceived(id, data); }
    void duplicateCheck(int id, const QVariant& word) { emit duplicateReceived(id, word); }
    void openAnkiNote(const QVariant& ids) { emit openReceived(ids); }
    void miningFeedback(const QVariant& data) { emit feedbackReceived(data); }
    void getEntries(int id, const QVariant& data) { emit entriesReceived(id, data); }
    void lookupRedirect(int id, const QVariant& query) { emit redirectReceived(id, query); }
    void queryTextSelected(int id, const QVariant& data) { emit querySelectedReceived(id, data); }
    void textSelected(const QVariant& data) { emit textSelectedReceived(data); }
    void rememberRecording(const QVariant& data) { emit rememberReceived(data); }

   signals:
    void mineReceived(int id, const QVariant& data);
    void duplicateReceived(int id, const QVariant& word);
    void openReceived(const QVariant& ids);
    void feedbackReceived(const QVariant& data);
    void entriesReceived(int id, const QVariant& data);
    void redirectReceived(int id, const QVariant& query);
    void querySelectedReceived(int id, const QVariant& data);
    void textSelectedReceived(const QVariant& data);
    void rememberReceived(const QVariant& data);
    void replyReady(int id, const QVariant& payload);
};

// A card host's bridge, which binds each mine to its step first.
class ReservingBridgeProbe : public MiningBridgeProbe {
    Q_OBJECT

   public slots:
    void reserveMine(int id, int document) {
        Q_UNUSED(document);
        emit reserveReceived(id);
    }
    void mineReserved(int id, const QVariant& data, int document) {
        Q_UNUSED(document);
        emit mineReceived(id, data);
    }
    void cancelMine(int id, int document, const QVariant& feedback) {
        Q_UNUSED(document);
        emit cancelReceived(id, feedback);
    }

   signals:
    void reserveReceived(int id);
    void cancelReceived(int id, const QVariant& feedback);
};

namespace {

// One word-audio source; the lookup for "decide" waits for
// window.releaseDecide().
constexpr char kDelayedDecideAudio[] = R"JS(
    window.audioSources = ['first'];
    window.audioSourceNames = ['First'];
    window.needsAudio = true;
    window.fetchAudioSources = (template, expression) => expression !== 'decide'
        ? Promise.resolve([{url: 'http://' + template + '/' + expression}])
        : new Promise(resolve => {
            window.releaseDecide = () => resolve([{url: 'http://' + template + '/decide'}]);
        });
    'done';
)JS";

struct MiningPopup {
    MiningBridgeProbe probe;
    QWebEnginePage page;
    QWebChannel channel{&page};

    bool load(QObject* bridge = nullptr) {
        const auto assets = niratan::dictionary::load_popup_assets();
        if (assets.js.empty() || assets.web_channel.empty() || assets.bridge.empty() ||
            assets.selection.empty()) {
            return false;
        }
        const auto shell = niratan::dictionary::popup_shell_html(
            entries_fixture(), {}, niratan::dictionary::PopupConfig{}, assets.css, assets.selection,
            assets.js);
        channel.registerObject(QStringLiteral("dictionaryBridge"), bridge ? bridge : &probe);
        page.setWebChannel(&channel);
        QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
        page.setHtml(QString::fromStdString(shell));
        if (!loaded.wait(15000) || !loaded.last().at(0).toBool()) {
            return false;
        }
        js(QString::fromStdString(assets.web_channel) + "\n" +
           QString::fromStdString(assets.bridge));
        return true;
    }

    QString js(const QString& script) { return evaluate(page, script); }
};

}  // namespace

class PopupBridgeTest : public QObject {
    Q_OBJECT

   private slots:
    void preferred_word_audio_falls_back_on_missing_or_unavailable_source();
    void the_preferred_recording_kind_is_the_default_when_listed();
    void the_audio_button_shows_that_it_waits();
    void a_menu_choice_becomes_the_preferred_recording();
    void phonetic_transcriptions_carry_their_tags();
    void mine_entry_posts_a_string_map_and_awaits_its_payload();
    void furigana_wraps_each_reading_segment_in_ruby();
    void duplicate_check_awaits_its_payload_and_reveals_note_button();
    void each_step_keeps_its_word_audio_choice();
    void a_mine_keeps_its_steps_audio_while_the_step_changes();
    void an_audio_list_stays_with_the_step_that_asked_for_it();
    void a_card_mine_reserves_its_step_before_the_word_audio();

   private:
    void load_with_other_step(MiningPopup& popup);
    void redirect_while_decide_audio_waits(MiningPopup& popup);
};

void PopupBridgeTest::preferred_word_audio_falls_back_on_missing_or_unavailable_source() {
    MiningPopup popup;
    QVERIFY(popup.load());
    popup.js(QStringLiteral(R"JS(
        window.audioSources = [
            "http://localhost:5050/?term={term}&reading={reading}",
            "https://example.org/?term={term}&reading={reading}"
        ];
        window.fetch = async (request) => {
            const url = new URL(new URL(request).searchParams.get("url"));
            if (url.searchParams.get("term") !== "面目ない")
                throw new Error("Unexpected term");
            if (url.hostname === "localhost" && window.failure === "offline")
                return {ok: false, status: 400, json: () => new Promise(() => {})};
            const sources = url.hostname === "localhost" && window.failure === "empty"
                ? [] : [{url: url.origin + "/word.mp3"}];
            return {ok: true, json: async () => ({type: "audioSourceList", audioSources: sources})};
        };
        (async () => {
            const results = [];
            for (const state of ["ok", "empty", "offline"]) {
                window.failure = state;
                results.push(await fetchAudioUrl("面目ない", "めんぼくない"));
            }
            window.audioProbe = results.join(",");
        })();
    )JS"));
    QTRY_COMPARE(popup.js("window.audioProbe"),
                 QString("http://localhost:5050/word.mp3,https://example.org/word.mp3,"
                         "https://example.org/word.mp3"));
}

// The remembered kind wins over an earlier source's recording, and an empty
// kind takes the remembered source's first recording; a word without it gets
// the first recording as before, and no source after the remembered one is
// asked once a recording was found.
void PopupBridgeTest::the_preferred_recording_kind_is_the_default_when_listed() {
    MiningPopup popup;
    QVERIFY(popup.load());
    popup.js(QStringLiteral(R"JS(
        window.audioSources = ['first', 'pref', 'later'];
        const recordings = {
            both: {first: ['UK'], pref: ['OALD10 UK: /b/', 'OALD10 US: /b/'], later: ['L']},
            other: {first: ['UK'], pref: ['OALD10 UK: /o/'], later: ['L']},
            prefOnly: {first: [], pref: ['OALD10 UK: /p/'], later: ['L']},
            laterOnly: {first: [], pref: [], later: ['L']}
        };
        window.fetchAudioSources = async (template, expression) => {
            window.fetched.push(template);
            return recordings[expression][template].map((name, index) =>
                ({name, url: 'http://' + template + '/' + expression + '/' + index}));
        };
        (async () => {
            const results = [];
            const pick = async (expression) => {
                window.fetched = [];
                const url = await fetchAudioUrl(expression, expression);
                results.push(expression + '=' + url + ' [' + window.fetched.join(' ') + ']');
            };
            window.preferredRecording = {source: 'pref', kind: 'OALD10 US'};
            for (const expression of ['both', 'other', 'prefOnly', 'laterOnly']) {
                await pick(expression);
            }
            window.preferredRecording = {source: 'pref', kind: ''};
            await pick('other');
            window.preferredRecording = {source: 'missing', kind: 'OALD10 US'};
            await pick('both');
            window.preferredRecording = null;
            await pick('both');
            window.audioProbe = results.join('\n');
        })();
        'sent';
    )JS"));
    QTRY_COMPARE(popup.js("window.audioProbe"),
                 QStringLiteral("both=http://pref/both/1 [first pref]\n"
                                "other=http://first/other/0 [first pref]\n"
                                "prefOnly=http://pref/prefOnly/0 [first pref]\n"
                                "laterOnly=http://later/laterOnly/0 [first pref later]\n"
                                "other=http://pref/other/0 [first pref]\n"
                                "both=http://first/both/0 [first]\n"
                                "both=http://first/both/0 [first]"));
}

// The audio button is dimmed while its recording is looked up. A word without
// one shows the error for a moment, and the end of that moment leaves a lookup
// started meanwhile dimmed.
void PopupBridgeTest::the_audio_button_shows_that_it_waits() {
    MiningPopup popup;
    QVERIFY(popup.load());
    popup.js(QStringLiteral(R"JS(
        window.audioSources = ['source'];
        document.querySelector('.header-buttons').append(createButtonSlot('audio', 0));
        window.fetchAudioSources = () => new Promise(resolve => { window.answer = resolve; });
        window.playWordAudio = () => true;
        const timers = [];
        const realTimeout = window.setTimeout;
        window.setTimeout = (callback, delay) => delay === 1500
            ? timers.push(callback) : realTimeout(callback, delay);
        window.endError = () => timers.shift()();
        window.settle = async (sources) => {
            window.answer(sources);
            await new Promise(resolve => realTimeout(resolve, 0));
            window.settled = (window.settled || 0) + 1;
        };
        playEntryAudio(0);
        'sent';
    )JS"));
    const auto state = [&popup] {
        return popup.js(
            QStringLiteral("(slot => slot.dataset.state + ' ' + getComputedStyle(slot).opacity)"
                           "(document.querySelector('[data-kind=audio]'))"));
    };
    QTRY_COMPARE(state(), QStringLiteral("loading 0.45"));
    popup.js(QStringLiteral("window.settle([]); 'sent';"));
    QTRY_COMPARE(popup.js("String(window.settled)"), QStringLiteral("1"));
    QCOMPARE(state(), QStringLiteral("error 1"));

    popup.js(QStringLiteral("playEntryAudio(0); 'sent';"));
    QCOMPARE(state(), QStringLiteral("loading 0.45"));
    popup.js(QStringLiteral("window.endError(); 'sent';"));
    QCOMPARE(state(), QStringLiteral("loading 0.45"));
    popup.js(QStringLiteral("window.settle([{url: 'http://source/a.mp3'}]); 'sent';"));
    QTRY_COMPARE(popup.js("String(window.settled)"), QStringLiteral("2"));
    QCOMPARE(state(), QStringLiteral("default 1"));
}

// Choosing a recording in the audio menu remembers its source and the name
// before ':' through the host, and this document plays that kind at once; a
// recording without a name is remembered as its source's first one. A choice
// made while the default recording loads is kept when the default arrives.
void PopupBridgeTest::a_menu_choice_becomes_the_preferred_recording() {
    MiningPopup popup;
    QSignalSpy remembered(&popup.probe, &MiningBridgeProbe::rememberReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.rememberRecording"),
                              QStringLiteral("object"), 2000);
    popup.js(QStringLiteral(R"JS(
        window.audioSources = ['local'];
        window.audioSourceNames = ['Local'];
        window.preferredRecording = null;
        let calls = 0;
        window.fetchAudioSources = async () => {
            calls += 1;
            if (calls === 1) {
                await new Promise(resolve => { window.releaseDefault = resolve; });
            }
            return [
                {name: 'OALD10 UK: /dɪˈsaɪd/', url: 'http://local/uk.mp3'},
                {name: 'OALD10 US: /dɪˈsaɪd/', url: 'http://local/us.mp3'},
                {url: 'http://local/unnamed.mp3'}
            ];
        };
        (async () => {
            const loading = playEntryAudio(0);
            await playEntryAudio(0, 1);
            window.releaseDefault();
            await loading;
            const kept = audioUrls[0];
            const preferred = await fetchAudioUrl('decide', 'decide');
            await playEntryAudio(0, 2);
            const first = await fetchAudioUrl('decide', 'decide');
            window.audioProbe = [kept, preferred, first].join(' ');
        })();
        'sent';
    )JS"));
    QTRY_COMPARE(popup.js("window.audioProbe"),
                 QStringLiteral("http://local/us.mp3 http://local/us.mp3 http://local/uk.mp3"));
    QTRY_COMPARE(remembered.size(), 2);
    QCOMPARE(QJsonValue::fromVariant(remembered.at(0).at(0)).toObject(),
             (QJsonObject{{"source", "local"}, {"kind", "OALD10 US"}}));
    QCOMPARE(QJsonValue::fromVariant(remembered.at(1).at(0)).toObject(),
             (QJsonObject{{"source", "local"}, {"kind", ""}}));
}

// The {phonetic-transcriptions} markup is Yomitan's: the tags in italic
// parentheses before the IPA, joined by ", ", and no prefix without tags. One
// IPA string for two dialects stays two items. Tag names are escaped as
// Handlebars escapes them. The popup shows each tag before its transcription.
void PopupBridgeTest::phonetic_transcriptions_carry_their_tags() {
    MiningPopup popup;
    QVERIFY(popup.load());
    const QString html = popup.js(QStringLiteral(R"JS(
        window.transcriptionGroups = [
            {dictionary: 'IPA', pitchPositions: [], transcriptions: [
                {ipa: '/skwɪʃ/', tags: ['🇺🇸']},
                {ipa: '/skwɪʃ/', tags: ['🇬🇧']},
                {ipa: '/skwɪʃ/', tags: ['🇺🇸']}
            ]},
            {dictionary: 'Other', pitchPositions: [], transcriptions: [
                {ipa: '<x>', tags: []},
                {ipa: '/y/', tags: ['a' + String.fromCharCode(34) + 'b', 'c' + String.fromCharCode(39, 96, 61, 38)]}
            ]}
        ];
        constructPhoneticTranscriptionsHtml(window.transcriptionGroups);
    )JS"));
    const QString item = QStringLiteral(
        "<li class=\"pronunciation\" data-pronunciation-type=\"phonetic-transcription\">");
    QCOMPARE(
        html,
        QStringLiteral("<ul>") + item +
            QString::fromUtf8("<i>(<span class=\"tag\" data-details=\"🇺🇸\">🇺🇸</span>)</i> "
                              "/skwɪʃ/</li>") +
            item +
            QString::fromUtf8("<i>(<span class=\"tag\" data-details=\"🇬🇧\">🇬🇧</span>)</i> "
                              "/skwɪʃ/</li>") +
            item + QStringLiteral("&lt;x&gt;</li>") + item +
            QStringLiteral("<i>(<span class=\"tag\" data-details=\"a&quot;b\">a&quot;b</span>, "
                           "<span class=\"tag\" data-details=\"c&#x27;&#x60;&#x3D;&amp;\">"
                           "c&#x27;&#x60;&#x3D;&amp;</span>)</i> /y/</li>") +
            QStringLiteral("</ul>"));
    QCOMPARE(popup.js(QStringLiteral(R"JS(
        [...createPitchGroup(window.transcriptionGroups[0], '').querySelectorAll('li')]
            .map(li => li.querySelector('.transcription-tag').textContent + '|' + li.textContent)
            .join(' ');
    )JS")),
             QString::fromUtf8("🇺🇸|🇺🇸/skwɪʃ/ 🇬🇧|🇬🇧/skwɪʃ/ 🇺🇸|🇺🇸/skwɪʃ/"));
}

void PopupBridgeTest::mine_entry_posts_a_string_map_and_awaits_its_payload() {
    MiningPopup popup;
    QSignalSpy received(&popup.probe, &MiningBridgeProbe::mineReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.mineEntry"),
                              QStringLiteral("object"), 2000);
    popup.js(QStringLiteral(R"JS(
        window.mineReply = 'waiting';
        const mineHandler = window.webkit.messageHandlers.mineEntry;
        const postMine = mineHandler.postMessage.bind(mineHandler);
        mineHandler.postMessage = content => {
            const reply = postMine(content);
            window.mineIsPromise = typeof reply?.then === 'function';
            return reply;
        };
        mineEntry('decide', 'decide', [], [], [], 'decided', 0, 'selection')
            .then(reply => { window.mineReply = JSON.stringify(reply) ?? 'missing'; });
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(received.size(), 1, 2000);
    const auto body = QJsonValue::fromVariant(received.first().at(1)).toObject();
    QStringList keys{"expression",
                     "reading",
                     "matched",
                     "furigana",
                     "furiganaPlain",
                     "frequenciesHtml",
                     "freqHarmonicRank",
                     "glossary",
                     "glossaryFirst",
                     "singleGlossaries",
                     "pitchPositions",
                     "pitchCategories",
                     "phoneticTranscriptions",
                     "popupSelectionText",
                     "audio",
                     "selectedDictionary",
                     "dictionaryMedia"};
    keys.sort();
    QCOMPARE(body.keys(), keys);
    for (const auto& value : body) {
        QVERIFY(value.isString());
    }
    QCOMPARE(body.value("expression"), QJsonValue("decide"));
    QCOMPARE(body.value("matched"), QJsonValue("decided"));
    QCOMPARE(body.value("furigana"), QJsonValue("decide"));
    QCOMPARE(body.value("popupSelectionText"), QJsonValue("selection"));
    QCOMPARE(popup.js("String(window.mineIsPromise)"), QStringLiteral("true"));
    QCOMPARE(popup.js("window.mineReply"), QStringLiteral("waiting"));

    const QVariantMap payload{{"status", QStringLiteral("added")},
                              {"message", QStringLiteral("Added to Anki.")},
                              {"noteID", QStringLiteral("9007199254740993")}};
    emit popup.probe.replyReady(received.first().at(0).toInt(), payload);
    QTRY_VERIFY_WITH_TIMEOUT(popup.js("window.mineReply") != "waiting", 2000);
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.mineReply").toUtf8()).object(),
             QJsonObject::fromVariantMap(payload));
}

// One <ruby> per furigana segment with a reading, the bare text otherwise,
// nothing escaped.
void PopupBridgeTest::furigana_wraps_each_reading_segment_in_ruby() {
    MiningPopup popup;
    QVERIFY(popup.load());
    popup.js(QStringLiteral(R"JS(
        window.furiganaProbe = typeof constructFurigana !== 'function' ? 'missing'
            : JSON.stringify([
                ['決定', 'けってい'], ['読み込む', 'よみこむ'], ['お茶', 'おちゃ'],
                ['ひらがな', 'ひらがな'], ['<b>&', '']
            ].map(([expression, reading]) => constructFurigana(expression, reading)));
    )JS"));
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.furiganaProbe").toUtf8()).array(),
             (QJsonArray{"<ruby>決定<rt>けってい</rt></ruby>",
                         "<ruby>読<rt>よ</rt></ruby>み<ruby>込<rt>こ</rt></ruby>む",
                         "お<ruby>茶<rt>ちゃ</rt></ruby>", "ひらがな", "<b>&"}));
}

void PopupBridgeTest::duplicate_check_awaits_its_payload_and_reveals_note_button() {
    MiningPopup popup;
    QSignalSpy received(&popup.probe, &MiningBridgeProbe::duplicateReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(received.size(), 1, 2000);
    QCOMPARE(received.first().at(1).metaType(), QMetaType::fromType<QString>());
    QCOMPARE(received.first().at(1).toString(), QStringLiteral("decide"));
    QCOMPARE(popup.js("String(document.querySelector('[data-kind=viewNote]').hidden)"),
             QStringLiteral("true"));
    QCOMPARE(popup.js("String(document.querySelector('[data-kind=viewNote]').disabled)"),
             QStringLiteral("true"));

    const QVariantMap duplicate{{"isDuplicate", true},
                                {"noteIDs", QStringList{"9007199254740993", "18"}}};
    emit popup.probe.replyReady(received.first().at(0).toInt(), duplicate);
    QTRY_COMPARE_WITH_TIMEOUT(
        popup.js("document.querySelector('[data-kind=viewNote]').dataset.noteIds"),
        QStringLiteral("9007199254740993 18"), 2000);
    QCOMPARE(popup.js("String(document.querySelector('[data-kind=viewNote]').hidden)"),
             QStringLiteral("false"));
    QCOMPARE(popup.js("String(document.querySelector('[data-kind=viewNote]').disabled)"),
             QStringLiteral("false"));
    QCOMPARE(popup.js("String(document.querySelector('[data-kind=mine]').disabled)"),
             QStringLiteral("true"));

    // The button that adds the card says why it is off, or what it would do.
    const QString mine_title = QStringLiteral("document.querySelector('[data-kind=mine]').title");
    QCOMPARE(popup.js(mine_title), QStringLiteral("Already in Anki"));
    popup.js(QStringLiteral(R"JS(
        window.allowDupes = true;
        applyAnkiDuplicateLookup(0, {isDuplicate: true, noteIDs: ['18']});
    )JS"));
    QCOMPARE(popup.js(mine_title), QStringLiteral("Already in Anki, add again"));
    popup.js(QStringLiteral("applyAnkiDuplicateLookup(0, {isDuplicate: false});"));
    QCOMPARE(popup.js(mine_title), QStringLiteral("Add to Anki"));

    popup.js(QStringLiteral(R"JS(
        window.duplicateReply = 'waiting';
        window.webkit.messageHandlers.duplicateCheck.postMessage('unknown')
            .then(reply => { window.duplicateReply = JSON.stringify(reply) ?? 'missing'; });
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(received.size(), 2, 2000);
    QCOMPARE(received.last().at(1).toString(), QStringLiteral("unknown"));
    QCOMPARE(popup.js("window.duplicateReply"), QStringLiteral("waiting"));
    const QVariantMap absent{{"isDuplicate", false}, {"noteIDs", QStringList{}}};
    emit popup.probe.replyReady(received.last().at(0).toInt(), absent);
    QTRY_VERIFY_WITH_TIMEOUT(popup.js("window.duplicateReply") != "waiting", 2000);
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.duplicateReply").toUtf8()).object(),
             QJsonObject::fromVariantMap(absent));
}

// A history snapshot keeps each step's chosen audio source (audioUrls,
// audioLists) and dictionary (selectedDictionaries), so a step shows and mines
// its own choice again after Back or Forward.
void PopupBridgeTest::each_step_keeps_its_word_audio_choice() {
    MiningPopup popup;
    QSignalSpy mine(&popup.probe, &MiningBridgeProbe::mineReceived);
    NIRATAN_SETUP(load_with_other_step(popup));
    popup.js(QStringLiteral(R"JS(
        window.audioSources = ['first', 'second'];
        window.audioSourceNames = ['First', 'Second'];
        window.needsAudio = true;
        window.fetchAudioSources = async (template, expression) =>
            [{url: 'http://' + template + '/' + expression}];
        'done';
    )JS"));
    // The audio source menu's choice: playEntryAudio(entry, source).
    const auto choose_second = [&] {
        popup.js(
            QStringLiteral("window.chosen = 'waiting'; "
                           "playEntryAudio(0, 1).then(() => { window.chosen = 'done'; }); 'sent'"));
        return QTest::qWaitFor([&] { return popup.js("window.chosen") == "done"; }, 2000);
    };
    const auto selected_source = [&] {
        popup.js(QStringLiteral(
            "window.menuProbe = 'waiting'; "
            "getAudioMenu(0).then(menu => { window.menuProbe = String(menu.selected); }); 'sent'"));
        if (!QTest::qWaitFor([&] { return popup.js("window.menuProbe") != "waiting"; }, 2000)) {
            return QStringLiteral("no menu");
        }
        return popup.js("window.menuProbe");
    };
    const auto mined_audio = [&] {
        const auto before = mine.size();
        popup.js(QStringLiteral("mineEntryAtIndex(0); 'sent'"));
        if (!QTest::qWaitFor([&] { return mine.size() > before; }, 2000)) {
            return QStringLiteral("no mine");
        }
        return mine.last().at(1).toMap().value(QStringLiteral("audio")).toString();
    };

    QVERIFY(choose_second());
    QCOMPARE(selected_source(), QStringLiteral("1"));

    popup.js(QStringLiteral("redirect(1); 'done'"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("String(window.lookupEntries?.[0]?.expression)"),
                              QStringLiteral("other"), 2000);
    QCOMPARE(selected_source(), QStringLiteral("-1"));
    QVERIFY(choose_second());

    popup.js(QStringLiteral("window.navigateBack(); 'done'"));
    QCOMPARE(popup.js("String(window.lookupEntries?.[0]?.expression)"), QStringLiteral("decide"));
    QCOMPARE(selected_source(), QStringLiteral("1"));
    QCOMPARE(mined_audio(), QStringLiteral("http://second/decide"));

    popup.js(QStringLiteral("window.navigateForward(); 'done'"));
    QCOMPARE(popup.js("String(window.lookupEntries?.[0]?.expression)"), QStringLiteral("other"));
    QCOMPARE(selected_source(), QStringLiteral("1"));
    QCOMPARE(mined_audio(), QStringLiteral("http://second/other"));
}

// A host with reserveMine hears of the mine before its word audio loads; the
// content follows under the reserved id, and a content that cannot be
// prepared cancels the reservation with its failure feedback.
void PopupBridgeTest::a_card_mine_reserves_its_step_before_the_word_audio() {
    ReservingBridgeProbe probe;
    QSignalSpy reserved(&probe, &ReservingBridgeProbe::reserveReceived);
    QSignalSpy cancelled(&probe, &ReservingBridgeProbe::cancelReceived);
    QSignalSpy mine(&probe, &MiningBridgeProbe::mineReceived);
    MiningPopup popup;
    QVERIFY(popup.load(&probe));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.mineEntry"),
                              QStringLiteral("object"), 2000);
    popup.js(QString::fromLatin1(kDelayedDecideAudio));
    popup.js(QStringLiteral("mineEntryAtIndex(0); 'sent'"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.releaseDecide"), QStringLiteral("function"),
                              2000);
    QCOMPARE(reserved.size(), 1);
    QCOMPARE(mine.size(), 0);
    popup.js(QStringLiteral("window.releaseDecide(); 'done'"));
    QTRY_COMPARE_WITH_TIMEOUT(mine.size(), 1, 2000);
    QCOMPARE(mine.first().at(0).toInt(), reserved.first().at(0).toInt());

    popup.js(QStringLiteral("window.constructGlossaryHtml = () => { throw new Error('broken'); }; "
                            "mineEntryAtIndex(0); 'sent'"));
    QTRY_COMPARE_WITH_TIMEOUT(cancelled.size(), 1, 2000);
    QCOMPARE(reserved.size(), 2);
    QCOMPARE(cancelled.first().at(0).toInt(), reserved.last().at(0).toInt());
    // The failure travels with the cancellation, to the step it came from.
    QCOMPARE(cancelled.first().at(1).toMap().value(QStringLiteral("status")).toString(),
             QStringLiteral("failed"));
    QCOMPARE(mine.size(), 1);
}

// A loaded popup whose nested step's lookup answers with another word, "other".
void PopupBridgeTest::load_with_other_step(MiningPopup& popup) {
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.mineEntry"),
                              QStringLiteral("object"), 2000);
    connect(&popup.probe, &MiningBridgeProbe::entriesReceived, this,
            [&popup](int id, const QVariant&) {
                QJsonObject other = entries_fixture().first().toObject();
                other.insert(QStringLiteral("expression"), QStringLiteral("other"));
                other.insert(QStringLiteral("reading"), QStringLiteral("other"));
                emit popup.probe.replyReady(id, QJsonArray{other}.toVariantList());
            });
}

// The word audio of "decide" waits until window.releaseDecide() runs; once
// that wait has begun, a link redirect shows the "other" step.
void PopupBridgeTest::redirect_while_decide_audio_waits(MiningPopup& popup) {
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.releaseDecide"), QStringLiteral("function"),
                              2000);
    popup.js(QStringLiteral("redirect(1); 'done'"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("String(window.lookupEntries?.[0]?.expression)"),
                              QStringLiteral("other"), 2000);
}

// miningContent reads the word audio and the chosen dictionary of
// the entry it mines. A link redirect while the source lookup waits shows
// another word, whose own recording plays; the note still carries the mined
// word's recording and dictionary.
void PopupBridgeTest::a_mine_keeps_its_steps_audio_while_the_step_changes() {
    MiningPopup popup;
    QSignalSpy mine(&popup.probe, &MiningBridgeProbe::mineReceived);
    NIRATAN_SETUP(load_with_other_step(popup));
    popup.js(QString::fromLatin1(kDelayedDecideAudio));
    popup.js(QStringLiteral(
        "selectedDictionaries[0] = {name: 'Mined', label: 'Mined'}; mineEntryAtIndex(0); 'sent'"));
    NIRATAN_SETUP(redirect_while_decide_audio_waits(popup));
    popup.js(QStringLiteral(
        "selectedDictionaries[0] = {name: 'Shown', label: 'Shown'}; window.played = 'waiting'; "
        "playEntryAudio(0).then(() => { window.played = 'done'; }); 'sent'"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("window.played"), QStringLiteral("done"), 2000);
    QCOMPARE(mine.size(), 0);

    popup.js(QStringLiteral("window.releaseDecide(); 'done'"));
    QTRY_COMPARE_WITH_TIMEOUT(mine.size(), 1, 2000);
    const auto body = mine.first().at(1).toMap();
    QCOMPARE(body.value(QStringLiteral("expression")).toString(), QStringLiteral("decide"));
    QCOMPARE(body.value(QStringLiteral("audio")).toString(), QStringLiteral("http://first/decide"));
    QCOMPARE(body.value(QStringLiteral("selectedDictionary")).toString(), QStringLiteral("Mined"));
}

// fetchAudioList caches the sources of the entry it was asked for.
// When the step changes while the list loads, the list stays with the step it
// belongs to, so a source chosen on the new step mines the new word.
void PopupBridgeTest::an_audio_list_stays_with_the_step_that_asked_for_it() {
    MiningPopup popup;
    QSignalSpy mine(&popup.probe, &MiningBridgeProbe::mineReceived);
    NIRATAN_SETUP(load_with_other_step(popup));
    popup.js(QString::fromLatin1(kDelayedDecideAudio));
    popup.js(QStringLiteral("window.menuProbe = 'waiting'; "
                            "getAudioMenu(0).then(() => { window.menuProbe = 'done'; }); 'sent'"));
    NIRATAN_SETUP(redirect_while_decide_audio_waits(popup));
    popup.js(QStringLiteral("window.releaseDecide(); 'done'"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("window.menuProbe"), QStringLiteral("done"), 2000);

    // The audio source menu's first choice on the shown step, then its mine.
    popup.js(QStringLiteral("playEntryAudio(0, 0).then(() => mineEntryAtIndex(0)); 'sent'"));
    QTRY_COMPARE_WITH_TIMEOUT(mine.size(), 1, 2000);
    QCOMPARE(mine.first().at(1).toMap().value(QStringLiteral("expression")).toString(),
             QStringLiteral("other"));
    QCOMPARE(mine.first().at(1).toMap().value(QStringLiteral("audio")).toString(),
             QStringLiteral("http://first/other"));
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();

    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    QGuiApplication app(argc, argv);
    PopupBridgeTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_popup_bridge.moc"
