// SPDX-License-Identifier: GPL-3.0-or-later
//
// The script bridge between the generated dictionary popup and the C++ side,
// loaded the way DictionaryPage.qml does it: the popup shell from
// services/dictionary/popup_html, then the WebChannel library and bridge.js
// injected into the loaded document. A message posted through
// window.webkit.messageHandlers.playWordAudio must reach the registered
// dictionaryBridge object.

#include "services/dictionary/popup_assets.h"
#include "services/dictionary/popup_html.h"

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"

#include <QGuiApplication>
#include <QElapsedTimer>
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

// Runs the WebChannel and bridge scripts and returns the type of the
// playWordAudio handler, waiting up to 10 s for "object": the bridge installs
// the handlers once the WebChannel handshake resolves.
QString install_bridge(QWebEnginePage& page, const niratan::dictionary::PopupAssets& assets) {
    evaluate(page,
             QString::fromStdString(assets.web_channel) + QStringLiteral("\n") +
                 QString::fromStdString(assets.bridge));

    QElapsedTimer timer;
    timer.start();
    QString handler_type;
    while (timer.elapsed() < 10000) {
        handler_type =
            evaluate(page, QStringLiteral("typeof window.webkit?.messageHandlers?.playWordAudio"));
        if (handler_type == QStringLiteral("object")) {
            break;
        }
        QTest::qWait(50);
    }
    return handler_type;
}

}  // namespace

class DictionaryBridgeProbe : public QObject {
    Q_OBJECT

   public slots:
    void playWordAudio(const QString& url) { emit audioReceived(url); }

   signals:
    void audioReceived(const QString& url);
};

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

   signals:
    void mineReceived(int id, const QVariant& data);
    void duplicateReceived(int id, const QVariant& word);
    void openReceived(const QVariant& ids);
    void feedbackReceived(const QVariant& data);
    void entriesReceived(int id, const QVariant& data);
    void redirectReceived(int id, const QVariant& query);
    void querySelectedReceived(int id, const QVariant& data);
    void textSelectedReceived(const QVariant& data);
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
    void play_word_audio_reaches_the_bridge();
    void preferred_word_audio_falls_back_on_missing_or_unavailable_source();
    void play_entry_audio_uses_the_entry_reading();
    void mine_entry_posts_a_string_map_and_awaits_its_payload();
    void furigana_wraps_each_reading_segment_in_ruby();
    void duplicate_check_awaits_its_payload_and_reveals_note_button();
    void open_anki_note_posts_the_button_ids();
    void mining_feedback_posts_pending_before_mining();
    void missing_mine_callback_resolves_with_failure();
    void the_shell_defines_the_selection_object();
    void inline_lookup_requests_reach_the_bridge();
    void history_navigation_moves_between_snapshots();
    void a_popup_selection_posts_its_text_sentence_and_rect();
    void a_selection_step_clears_the_selection_and_redirects();
    void each_step_keeps_its_word_audio_choice();
    void a_mine_keeps_its_steps_audio_while_the_step_changes();
    void an_audio_list_stays_with_the_step_that_asked_for_it();
    void a_card_mine_reserves_its_step_before_the_word_audio();
    void a_late_autoplay_does_not_play_a_restored_step();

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
                throw new Error("Connection refused");
            const sources = url.hostname === "localhost" && window.failure === "empty"
                ? [] : [{url: url.origin + "/word.mp3"}];
            return {json: async () => ({type: "audioSourceList", audioSources: sources})};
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

void PopupBridgeTest::play_word_audio_reaches_the_bridge() {
    const auto assets = niratan::dictionary::load_popup_assets();
    QVERIFY(!assets.js.empty());
    QVERIFY(!assets.web_channel.empty());
    QVERIFY(!assets.bridge.empty());

    const std::string shell = niratan::dictionary::popup_shell_html(
        entries_fixture(), {}, niratan::dictionary::PopupConfig{}, assets.css, assets.selection,
        assets.js);

    QWebEnginePage page;
    QWebChannel channel(&page);
    page.setWebChannel(&channel);
    DictionaryBridgeProbe probe;
    channel.registerObject(QStringLiteral("dictionaryBridge"), &probe);
    QSignalSpy audio_spy(&probe, &DictionaryBridgeProbe::audioReceived);

    QSignalSpy load_spy(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QString::fromStdString(shell));
    QVERIFY(load_spy.wait(15000));
    QVERIFY(load_spy.last().at(0).toBool());

    const QString handler_type = install_bridge(page, assets);
    QCOMPARE(handler_type, QStringLiteral("object"));

    evaluate(page,
             QStringLiteral("window.webkit.messageHandlers.playWordAudio.postMessage("
                            "{url: 'https://example.test/audio.mp3'});"));

    QTRY_COMPARE_WITH_TIMEOUT(audio_spy.count(), 1, 10000);
    QCOMPARE(audio_spy.first().first().toString(),
             QStringLiteral("https://example.test/audio.mp3"));
}

// Features/Popup/popup.js playEntryAudio passes entry.reading only, while
// fetchAudioList keeps the reading || expression fallback.
void PopupBridgeTest::play_entry_audio_uses_the_entry_reading() {
    const auto assets = niratan::dictionary::load_popup_assets();
    QVERIFY(!assets.js.empty());
    QVERIFY(!assets.web_channel.empty());
    QVERIFY(!assets.bridge.empty());
    QVERIFY(!assets.selection.empty());

    QJsonArray entries = entries_fixture();
    QJsonObject entry = entries.first().toObject();
    entry.insert(QStringLiteral("reading"), QString());
    entries = QJsonArray{entry};

    niratan::dictionary::PopupConfig config;
    config.audio.sources = {"http://localhost/audio?reading={reading}"};
    config.audio.source_names = {"Local"};

    const std::string shell = niratan::dictionary::popup_shell_html(entries, {}, config, assets.css,
                                                                    assets.selection, assets.js);

    QWebEnginePage page;
    QWebChannel channel(&page);
    page.setWebChannel(&channel);
    DictionaryBridgeProbe probe;
    channel.registerObject(QStringLiteral("dictionaryBridge"), &probe);
    QSignalSpy audio_spy(&probe, &DictionaryBridgeProbe::audioReceived);

    QSignalSpy load_spy(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QString::fromStdString(shell));
    QVERIFY(load_spy.wait(15000));
    QVERIFY(load_spy.last().at(0).toBool());

    const QString handler_type = install_bridge(page, assets);
    QCOMPARE(handler_type, QStringLiteral("object"));

    evaluate(page, QStringLiteral(R"JS(
        window.audioProbe = [];
        window.fetchAudioSources = async (template, expression, reading) => {
            window.audioProbe.push(reading);
            return [{url: 'http://localhost/audio.mp3'}];
        };
        window.fetchAudioList(0);
        window.playEntryAudio(0);
    )JS"));

    QTRY_COMPARE_WITH_TIMEOUT(audio_spy.count(), 1, 10000);
    QCOMPARE(audio_spy.first().first().toString(), QStringLiteral("http://localhost/audio.mp3"));
    // fetchAudioList falls back to the expression; playEntryAudio passes the
    // empty reading unchanged.
    QCOMPARE(evaluate(page, QStringLiteral("String(window.audioProbe[0])")),
             QStringLiteral("decide"));
    QCOMPARE(evaluate(page, QStringLiteral("String(window.audioProbe[1])")), QString());
}

// PopupWebView.Coordinator.userContentController (async),
// AnkiMiningResult.webPayload and popup.js miningContent/mineEntry.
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
    // Hoshi Reader ebb85c7 mineEntry adds furigana.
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

// Hoshi Reader ebb85c7 popup.js constructFurigana: one <ruby> per segmentFurigana
// segment with a reading, the bare text otherwise, nothing escaped.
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

// PopupWebView.Coordinator.userContentController,
// AnkiDuplicateLookupResult.webPayload and popup.js createEntryHeader/applyAnkiDuplicateLookup.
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

// PopupWebView.updateUIView/userContentController
// and popup.js showAnkiNoteButton/openAnkiNoteAtIndex.
void PopupBridgeTest::open_anki_note_posts_the_button_ids() {
    MiningPopup popup;
    QSignalSpy received(&popup.probe, &MiningBridgeProbe::openReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.openAnkiNote"),
                              QStringLiteral("object"), 2000);
    popup.js("window.hoshiShowAnkiNoteButton(0, '9007199254740993');");
    QCOMPARE(popup.js("document.querySelector('[data-kind=viewNote]').dataset.noteIds"),
             QStringLiteral("9007199254740993"));
    const auto disabled_during_open = popup.js(QStringLiteral(R"JS(
        window.hoshiShowAnkiNoteButton(0, ['9007199254740993', '18']);
        const button = document.querySelector('[data-kind=viewNote]');
        button.click();
        String(button.disabled);
    )JS"));
    QCOMPARE(disabled_during_open, QStringLiteral("true"));
    QTRY_COMPARE_WITH_TIMEOUT(received.size(), 1, 2000);
    QCOMPARE(QJsonValue::fromVariant(received.first().at(0)),
             (QJsonValue(QJsonArray{"9007199254740993", "18"})));
    QTRY_COMPARE_WITH_TIMEOUT(
        popup.js("String(document.querySelector('[data-kind=viewNote]').disabled)"),
        QStringLiteral("false"), 2000);
}

// PopupWebView.Coordinator.userContentController (one-way),
// PopupView.onMiningFeedback and popup.js mineEntryAtIndex/showAnkiNoteButton.
void PopupBridgeTest::mining_feedback_posts_pending_before_mining() {
    MiningPopup popup;
    QStringList order;
    connect(&popup.probe, &MiningBridgeProbe::feedbackReceived, this,
            [&] { order.append("feedback"); });
    connect(&popup.probe, &MiningBridgeProbe::mineReceived, this, [&] { order.append("mine"); });
    QSignalSpy received(&popup.probe, &MiningBridgeProbe::feedbackReceived);
    QSignalSpy mine(&popup.probe, &MiningBridgeProbe::mineReceived);
    QSignalSpy duplicate(&popup.probe, &MiningBridgeProbe::duplicateReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.miningFeedback"),
                              QStringLiteral("object"), 2000);
    QTRY_COMPARE_WITH_TIMEOUT(duplicate.size(), 1, 2000);
    popup.js("mineEntryAtIndex(0); 'sent';");
    QTRY_COMPARE_WITH_TIMEOUT(order, (QStringList{"feedback", "mine"}), 2000);
    QCOMPARE(received.size(), 1);
    const QJsonObject pending{{"status", "pending"},
                              {"message", QString::fromUtf8("Preparing card…")}};
    QCOMPARE(QJsonValue::fromVariant(received.first().at(0)).toObject(), pending);
    QCOMPARE(mine.size(), 1);
    const QVariantMap added{{"status", QStringLiteral("added")},
                            {"message", QStringLiteral("Added to Anki.")},
                            {"noteID", QStringLiteral("9007199254740993")}};
    emit popup.probe.replyReady(mine.first().at(0).toInt(), added);
    QTRY_COMPARE_WITH_TIMEOUT(duplicate.size(), 2, 2000);
    QCOMPARE(duplicate.last().at(1).toString(), QStringLiteral("decide"));
    QCOMPARE(popup.js("document.querySelector('[data-kind=viewNote]').dataset.noteIds"),
             QStringLiteral("9007199254740993"));
}

// PopupWebView.Coordinator.userContentController returns a failure when onMine is nil.
void PopupBridgeTest::missing_mine_callback_resolves_with_failure() {
    DictionaryBridgeProbe audio_only;
    MiningPopup popup;
    QVERIFY(popup.load(&audio_only));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.mineEntry"),
                              QStringLiteral("object"), 2000);
    popup.js(QStringLiteral(R"JS(
        window.mineReply = 'waiting';
        window.webkit.messageHandlers.mineEntry.postMessage({expression: 'decide'})
            .then(reply => { window.mineReply = JSON.stringify(reply) ?? 'missing'; });
        'sent';
    )JS"));
    QTRY_VERIFY_WITH_TIMEOUT(popup.js("window.mineReply") != "waiting", 2000);
    const QJsonObject expected{{"status", "failed"}, {"message", "Unable to add card."}};
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.mineReply").toUtf8()).object(), expected);
}

// PopupWebView.constructHtml loads selection.js before the language
// assignment, so the popup document owns window.hoshiSelection.
void PopupBridgeTest::the_shell_defines_the_selection_object() {
    const auto assets = niratan::dictionary::load_popup_assets();
    QVERIFY(!assets.selection.empty());
    niratan::dictionary::PopupConfig config;
    config.display.content_language_id = "en";
    const std::string shell = niratan::dictionary::popup_shell_html(
        entries_fixture(), {}, config, assets.css, assets.selection, assets.js);

    QWebEnginePage page;
    QSignalSpy load_spy(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QString::fromStdString(shell));
    QVERIFY(load_spy.wait(15000));
    QVERIFY(load_spy.last().at(0).toBool());

    QCOMPARE(evaluate(page, QStringLiteral("typeof window.hoshiSelection")),
             QStringLiteral("object"));
    QCOMPARE(evaluate(page, QStringLiteral("window.hoshiSelection.language")),
             QStringLiteral("en"));
    QCOMPARE(evaluate(page, QStringLiteral("typeof window.hoshiSelection.selectText")),
             QStringLiteral("function"));
}

// PopupWebView.Coordinator.getEntries, lookupRedirect and
// queryTextSelected settle the page's promises; textSelected is one-way.
void PopupBridgeTest::inline_lookup_requests_reach_the_bridge() {
    MiningPopup popup;
    QSignalSpy entries(&popup.probe, &MiningBridgeProbe::entriesReceived);
    QSignalSpy redirect(&popup.probe, &MiningBridgeProbe::redirectReceived);
    QSignalSpy selected(&popup.probe, &MiningBridgeProbe::querySelectedReceived);
    QSignalSpy one_way(&popup.probe, &MiningBridgeProbe::textSelectedReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.getEntries"),
                              QStringLiteral("object"), 2000);
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.lookupRedirect"),
                              QStringLiteral("object"), 2000);
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.queryTextSelected"),
                              QStringLiteral("object"), 2000);
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.textSelected"),
                              QStringLiteral("object"), 2000);

    popup.js(QStringLiteral(R"JS(
        window.entriesReply = 'waiting';
        window.webkit.messageHandlers.getEntries.postMessage({start: 0, count: 1})
            .then(reply => { window.entriesReply = JSON.stringify(reply) ?? 'missing'; });
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(entries.size(), 1, 2000);
    const auto request = entries.first().at(1).toMap();
    QCOMPARE(request.value(QStringLiteral("start")).toInt(), 0);
    QCOMPARE(request.value(QStringLiteral("count")).toInt(), 1);
    QCOMPARE(popup.js("window.entriesReply"), QStringLiteral("waiting"));
    const QVariantList slice{QVariantMap{{QStringLiteral("expression"), QStringLiteral("decide")}}};
    emit popup.probe.replyReady(entries.first().at(0).toInt(), slice);
    QTRY_VERIFY_WITH_TIMEOUT(popup.js("window.entriesReply") != "waiting", 2000);
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.entriesReply").toUtf8()).array(),
             (QJsonArray{QJsonObject{{"expression", "decide"}}}));

    popup.js(QStringLiteral(R"JS(
        window.redirectReply = 'waiting';
        window.webkit.messageHandlers.lookupRedirect.postMessage('decide')
            .then(reply => { window.redirectReply = String(reply); });
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(redirect.size(), 1, 2000);
    QCOMPARE(redirect.first().at(1).toString(), QStringLiteral("decide"));
    emit popup.probe.replyReady(redirect.first().at(0).toInt(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("window.redirectReply"), QStringLiteral("1"), 2000);

    popup.js(QStringLiteral(R"JS(
        window.queryReply = 'waiting';
        window.webkit.messageHandlers.queryTextSelected.postMessage({text: 'decide'})
            .then(reply => { window.queryReply = JSON.stringify(reply) ?? 'missing'; });
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(selected.size(), 1, 2000);
    QCOMPARE(selected.first().at(1).toMap().value(QStringLiteral("text")).toString(),
             QStringLiteral("decide"));
    const QVariantMap result{{QStringLiteral("entryCount"), 1},
                             {QStringLiteral("matchedCharacterCount"), 6}};
    emit popup.probe.replyReady(selected.first().at(0).toInt(), result);
    QTRY_VERIFY_WITH_TIMEOUT(popup.js("window.queryReply") != "waiting", 2000);
    QCOMPARE(QJsonDocument::fromJson(popup.js("window.queryReply").toUtf8()).object(),
             QJsonObject::fromVariantMap(result));

    popup.js(QStringLiteral(
        "window.webkit.messageHandlers.textSelected.postMessage({text: 'decide'}); 'sent';"));
    QTRY_COMPARE_WITH_TIMEOUT(one_way.size(), 1, 2000);
    QCOMPARE(one_way.first().at(0).toMap().value(QStringLiteral("text")).toString(),
             QStringLiteral("decide"));
}

// popup.js redirect pushes one back snapshot and clears forward;
// window.navigateBack/navigateForward move one snapshot and do nothing on an
// empty stack (PopupView's backTrigger and forwardTrigger).
void PopupBridgeTest::history_navigation_moves_between_snapshots() {
    MiningPopup popup;
    QVERIFY(popup.load());
    const auto depth = [&] {
        return popup.js(QStringLiteral("backStack.length + ',' + forwardStack.length"));
    };
    QCOMPARE(depth(), QStringLiteral("0,0"));
    popup.js(QStringLiteral("window.navigateBack(); window.navigateForward(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("0,0"));

    popup.js(QStringLiteral("redirect(1); redirect(1); 'done'"));
    QCOMPARE(depth(), QStringLiteral("2,0"));
    popup.js(QStringLiteral("window.navigateBack(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("1,1"));
    popup.js(QStringLiteral("window.navigateBack(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("0,2"));
    popup.js(QStringLiteral("window.navigateBack(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("0,2"));
    popup.js(QStringLiteral("window.navigateForward(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("1,1"));
    popup.js(QStringLiteral("redirect(1); 'done'"));
    QCOMPARE(depth(), QStringLiteral("2,0"));
}

// PopupWebView.Coordinator.didReceive textSelected carries the
// selected text, its sentence and the rectangle in the document. A card host
// looks the text up in place; the dictionary page anchors its card at the
// rectangle of a selection in its own results.
void PopupBridgeTest::a_popup_selection_posts_its_text_sentence_and_rect() {
    MiningPopup popup;
    QSignalSpy selected(&popup.probe, &MiningBridgeProbe::textSelectedReceived);
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("typeof window.webkit?.messageHandlers?.textSelected"),
                              QStringLiteral("object"), 2000);
    popup.js(QStringLiteral(R"JS(
        const probe = document.createElement('div');
        probe.className = 'glossary-content';
        probe.id = 'probe';
        probe.style.cssText = 'position:fixed;left:2px;top:2px;font-size:24px;';
        probe.textContent = '決める。';
        document.body.appendChild(probe);
        // A page without a view has no viewport to hit-test, so the caret
        // lookup is answered from the probe text and the rest runs unchanged.
        const range = document.createRange();
        range.setStart(probe.firstChild, 0);
        range.setEnd(probe.firstChild, 1);
        const box = range.getBoundingClientRect();
        window.hoshiSelection.getCaretRange = () => {
            const caret = document.createRange();
            caret.setStart(probe.firstChild, 0);
            caret.collapse(true);
            return caret;
        };
        window.hoshiSelection.selectText(box.left + 2, box.top + box.height / 2, 16);
        'done';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(selected.size(), 1, 2000);
    const QVariantMap payload = selected.first().at(0).toMap();
    QVERIFY(payload.value(QStringLiteral("text")).toString().startsWith(QStringLiteral("決")));
    QVERIFY(payload.value(QStringLiteral("sentence")).toString().contains(QStringLiteral("決")));
    const QVariantMap rect = payload.value(QStringLiteral("rect")).toMap();
    for (const char* key : {"x", "y", "width", "height"}) {
        QVERIFY2(rect.contains(QString::fromLatin1(key)), key);
    }
    QVERIFY(rect.value(QStringLiteral("width")).toDouble() > 0);
    QVERIFY(rect.value(QStringLiteral("y")).toDouble() >= 0);
}

// Unlike Swift's PopupPresentationCoordinator.present, the host answers a
// selection with entries by showing them in the same document as one more
// history step. The selection's highlight goes first, so the step it came from
// shows none when Back restores it, and forward steps are dropped as popup.js
// redirect drops them.
void PopupBridgeTest::a_selection_step_clears_the_selection_and_redirects() {
    MiningPopup popup;
    QVERIFY(popup.load());
    QTRY_COMPARE_WITH_TIMEOUT(popup.js(QStringLiteral("typeof window.hoshiShowSelectionStep")),
                              QStringLiteral("function"), 2000);
    const auto depth = [&] {
        return popup.js(QStringLiteral("backStack.length + ',' + forwardStack.length"));
    };
    popup.js(QStringLiteral("redirect(1); window.navigateBack(); 'done'"));
    QCOMPARE(depth(), QStringLiteral("0,1"));
    popup.js(QStringLiteral(R"JS(
        window.hoshiSelection.selection = { text: '決' };
        window.hoshiShowSelectionStep(1);
        'done';
    )JS"));
    QCOMPARE(depth(), QStringLiteral("1,0"));
    QCOMPARE(popup.js(QStringLiteral("String(window.hoshiSelection.selection)")),
             QStringLiteral("null"));
    QCOMPARE(popup.js(QStringLiteral("String(window.entryCount)")), QStringLiteral("1"));
}

// Unlike Swift's popup.js, whose redirect and restore drop the word-audio
// choices, a history snapshot keeps each step's chosen audio source
// (audioUrls, audioLists) and dictionary (selectedDictionaries), so a step
// shows and mines its own choice again after Back or Forward.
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

// popup.js renderPopup plays the first entry's audio 70 ms after rendering
// it. Back within that time shows another step, which the late callback must
// not play.
void PopupBridgeTest::a_late_autoplay_does_not_play_a_restored_step() {
    MiningPopup popup;
    NIRATAN_SETUP(load_with_other_step(popup));
    popup.js(QStringLiteral(R"JS(
        window.audioSources = ['first'];
        window.fetchAudioSources = async (template, expression) =>
            [{url: 'http://' + template + '/' + expression}];
        window.played = [];
        window.playWordAudio = url => { window.played.push(url); return true; };
        window.audioEnableAutoplay = true;
        redirect(1);
        (function backOnceShown() {
            if (window.lookupEntries?.[0]?.expression === 'other') {
                window.navigateBack();
                window.wentBack = true;
            } else {
                setTimeout(backOnceShown, 0);
            }
        })();
        'sent';
    )JS"));
    QTRY_COMPARE_WITH_TIMEOUT(popup.js("String(window.wentBack)"), QStringLiteral("true"), 2000);
    QTest::qWait(300);
    QCOMPARE(popup.js("window.played.join()"), QString());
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

// popup.js miningContent reads the word audio and the chosen dictionary of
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

// popup.js fetchAudioList caches the sources of the entry it was asked for.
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
