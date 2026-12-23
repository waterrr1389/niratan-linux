// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glossary HTML the popup script builds for Anki fields. The shell runs in a
// headless page; constructGlossaryHtml and constructSingleGlossaryHtml read
// window.lookupEntries,
// window.dictionaryStyles, window.excludedDictionaries and
// window.compactGlossariesAnki, which the test assigns.

#include "services/dictionary/popup_assets.h"
#include "services/dictionary/popup_html.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QWebEnginePage>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <initializer_list>
#include <string>
#include <string_view>

#include "../web/reader_web_page.h"

namespace {

// One entry whose glossaries cover every rule both functions apply: a
// numeric tag, a part-of-speech tag repeated and then changed, structured
// content, an excluded dictionary and a dictionary change.
constexpr auto glossary_fixture = R"JS(
window.lookupEntries = [{
    expression: 'decide', reading: 'decide', matched: 'decide',
    deinflectionTraces: [], deinflectionTrace: [], frequencies: [], pitches: [], rules: [],
    glossaries: [
        { dictionary: 'A', definitionTags: 'n 1', content: 'one' },
        { dictionary: 'A', definitionTags: 'n',
          content: '{"type":"structured-content","content":"two"}' },
        { dictionary: 'A', definitionTags: 'v1', content: 'three' },
        { dictionary: 'C', definitionTags: '', content: 'hidden' },
        { dictionary: 'B', definitionTags: '', content: 'four' },
    ],
}];
window.dictionaryStyles = { A: '.x { color: red; }' };
window.excludedDictionaries = ['C'];
window.compactGlossariesAnki = true;
JSON.stringify([constructGlossaryHtml(0), constructSingleGlossaryHtml(0)]);
)JS";

// The compact-glossary style both functions append when
// window.compactGlossariesAnki is set (COMPACT_GLOSSARIES_ANKI).
constexpr auto compact_style =
    R"(<style>.yomitan-glossary ul[data-sc-content="glossary"] > li:not(:first-child)::before, )"
    R"(.yomitan-glossary .glossary-list > li:not(:first-child)::before { white-space: pre-wrap; )"
    R"(content: " | "; display: inline; color: rgb(119, 119, 119); })"
    "\n"
    R"(.yomitan-glossary ul[data-sc-content="glossary"] > li, .yomitan-glossary .glossary-list > li )"
    R"({ display: inline; })"
    "\n"
    R"(.yomitan-glossary ul[data-sc-content="glossary"], .yomitan-glossary .glossary-list )"
    R"({ display: inline; list-style: none; padding-left: 0px; }</style>)";

// A's stylesheet scoped to its items and folded to one rule per line.
constexpr auto a_style =
    R"(<style>.yomitan-glossary [data-dictionary="A"] .x { color: red; }</style>)";

QString html_of(std::initializer_list<std::string_view> parts) {
    std::string text;
    for (const auto part : parts) {
        text += part;
    }
    return QString::fromStdString(text);
}

bool load_popup(QWebEnginePage& page, const niratan::dictionary::PopupConfig& config = {}) {
    const auto assets = niratan::dictionary::load_popup_assets();
    if (assets.js.empty()) {
        return false;
    }
    const auto shell = niratan::dictionary::popup_shell_html(QJsonArray{}, {}, config, assets.css,
                                                             assets.selection, assets.js);
    QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QString::fromStdString(shell));
    return loaded.wait(15000) && loaded.last().at(0).toBool();
}

}  // namespace

class PopupGlossaryTest : public QObject {
    Q_OBJECT

   private slots:
    void structured_table_and_embedded_image_html();
    void glossary_html_numbers_groups_and_styles_each_dictionary();
    void pitch_fields_are_empty_without_positions();
    void frequency_fields_without_values();
    void definitions_follow_the_popup_theme_data();
    void definitions_follow_the_popup_theme();
};

void PopupGlossaryTest::structured_table_and_embedded_image_html() {
    QWebEnginePage page;
    QVERIFY(load_popup(page));
    // As in popup_mining.js, each export starts with an empty media map.
    const auto nodes = niratan::test::evaluate(page, QStringLiteral(R"JS(
        window.embedMedia = true;
        currentDictionaryMedia = new Map();
        JSON.stringify([
            {tag:'table', content:{tag:'tr', content:[
                {tag:'th', content:'Key'}, {tag:'td', content:'Value'}]}},
            {tag:'img', path:'cat.png', width:80, height:40, data:{alt:'Cat'}}
        ].map(node => glossaryItemContent({
            content: JSON.stringify({type:'structured-content', content:node})
        }, 'A')))
    )JS"))
                           .toString();
    const auto html = QJsonDocument::fromJson(nodes.toUtf8()).array();
    QCOMPARE(html.size(), 2);
    QCOMPARE(
        html.at(0).toString(),
        QStringLiteral(
            R"(<span class="structured-content"><div class="gloss-sc-table-container">)"
            R"(<table style="table-layout:auto;border-collapse:collapse;" class="gloss-sc-table">)"
            R"(<tr class="gloss-sc-tr"><th style="font-weight:bold;border-style:solid;)"
            R"(padding:0.25em;vertical-align:top;border-width:1px;border-color:currentColor;")"
            R"( class="gloss-sc-th">Key</th><td style="border-style:solid;padding:0.25em;)"
            R"(vertical-align:top;border-width:1px;border-color:currentColor;" class="gloss-sc-td">)"
            R"(Value</td></tr></table></div></span>)"));
    QCOMPARE(
        html.at(1).toString(),
        QStringLiteral(
            R"(<span class="structured-content"><span class="gloss-image-link" data-path="cat.png")"
            R"( data-dictionary="A" data-has-aspect-ratio="true" data-image-rendering="auto")"
            R"( data-appearance="auto" data-background="true" data-collapsed="false")"
            R"( data-collapsible="true" style="display: inline-block; position: relative;)"
            R"( line-height: 1; max-width: 100%;"><span class="gloss-image-container")"
            R"( style="width: 80em; display: inline-block; white-space: nowrap; max-width: 100%;)"
            R"( max-height: 100vh; position: relative; vertical-align: top; line-height: 0;)"
            R"( overflow: hidden; font-size: 1px;"><span class="gloss-image-sizer")"
            R"( style="padding-top: 50%; display: inline-block; width: 0px; vertical-align: top;)"
            R"( font-size: 0px;"></span><span class="gloss-image-background"></span>)"
            R"(<span class="gloss-image-container-overlay"></span><img class="gloss-image")"
            R"( alt="Cat" src="hoshi_dict_0.png" width="80" height="40" style="display: inline-block;)"
            R"( vertical-align: top; object-fit: contain; border: none; outline: none;)"
            R"( position: absolute; left: 0px; top: 0px; width: 100%; height: 100%;"></span></span></span>)"));
}

void PopupGlossaryTest::glossary_html_numbers_groups_and_styles_each_dictionary() {
    QWebEnginePage page;
    QVERIFY(load_popup(page));

    const QString result =
        niratan::test::evaluate(page, QString::fromUtf8(glossary_fixture)).toString();
    const QJsonArray html = QJsonDocument::fromJson(result.toUtf8()).array();
    QCOMPARE(html.size(), 2);

    // constructGlossaryHtml: numbered labels restarting per dictionary, the
    // numeric tag "1" dropped, "n" dropped on the second item because the
    // part-of-speech tags repeat, the dictionary name on each change, C
    // excluded, A's scoped and folded stylesheet, then the compact style.
    QCOMPARE(html.at(0).toString(),
             html_of({R"(<div style="text-align: left;" class="yomitan-glossary"><ol>)",
                      R"(<li data-dictionary="A"><i>(1, n, A)</i> <span>one</span></li>)",
                      R"(<li data-dictionary="A"><i>(2)</i> )",
                      R"(<span><span class="structured-content">two</span></span></li>)",
                      R"(<li data-dictionary="A"><i>(3, v1)</i> <span>three</span></li>)",
                      R"(<li data-dictionary="B"><i>(1, B)</i> <span>four</span></li></ol>)",
                      a_style, compact_style, "</div>"}));

    // constructSingleGlossaryHtml: one block per dictionary, C kept because
    // only constructGlossaryHtml excludes, unnumbered labels with the same
    // tag rules and the dictionary name on its first item, A's scoped and
    // folded stylesheet in A's block and the compact style in every block.
    const QJsonObject single = html.at(1).toObject();
    QCOMPARE(single.keys(),
             (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));
    QCOMPARE(single.value(QStringLiteral("A")).toString(),
             html_of({R"(<div style="text-align: left;" class="yomitan-glossary"><ol>)",
                      R"(<li data-dictionary="A"><i>(n, A)</i> <span>one</span></li>)",
                      R"(<li data-dictionary="A"><i></i> )",
                      R"(<span><span class="structured-content">two</span></span></li>)",
                      R"(<li data-dictionary="A"><i>(v1)</i> <span>three</span></li></ol>)",
                      a_style, compact_style, "</div>"}));
    QCOMPARE(single.value(QStringLiteral("B")).toString(),
             html_of({R"(<div style="text-align: left;" class="yomitan-glossary"><ol>)",
                      R"(<li data-dictionary="B"><i>(B)</i> <span>four</span></li></ol>)",
                      compact_style, "</div>"}));
    QCOMPARE(single.value(QStringLiteral("C")).toString(),
             html_of({R"(<div style="text-align: left;" class="yomitan-glossary"><ol>)",
                      R"(<li data-dictionary="C"><i>(C)</i> <span>hidden</span></li></ol>)",
                      compact_style, "</div>"}));
}

// English entries carry transcriptions without accent positions; as in
// Yomitan, the position list is then empty rather than an empty <ol>.
void PopupGlossaryTest::pitch_fields_are_empty_without_positions() {
    QWebEnginePage page;
    QVERIFY(load_popup(page));
    const auto fields = niratan::test::evaluate(page, QStringLiteral(R"JS(
        const ipaOnly = [{ dictionary: 'IPA', pitchPositions: [], transcriptions: [{ ipa: '/dɪˈsaɪd/', tags: ['🇺🇸'] }] }];
        const accented = [{ dictionary: 'P', pitchPositions: [0], transcriptions: [] }];
        JSON.stringify([
            constructPitchPositionHtml(ipaOnly),
            constructPitchCategories(ipaOnly, 'decide', []),
            constructPhoneticTranscriptionsHtml(accented),
            constructPitchPositionHtml(accented),
        ])
    )JS"))
                            .toString();
    const auto values = QJsonDocument::fromJson(fields.toUtf8()).array();
    QCOMPARE(values.size(), 4);
    QCOMPARE(values.at(0).toString(), QString());
    QCOMPARE(values.at(1).toString(), QString());
    QCOMPARE(values.at(2).toString(), QString());
    QCOMPARE(values.at(3).toString(),
             QStringLiteral(R"(<ol><li><span style="display:inline;"><span>[</span>)"
                            R"(<span>0</span><span>]</span></span></li></ol>)"));
}

// Groups without values give an empty frequency list and the default
// harmonic rank, as Yomitan's templates do.
void PopupGlossaryTest::frequency_fields_without_values() {
    QWebEnginePage page;
    QVERIFY(load_popup(page));
    const auto fields = niratan::test::evaluate(page, QStringLiteral(R"JS(
        const empty = [{ dictionary: 'F', frequencies: [] }, { dictionary: 'G', frequencies: [] }];
        const ranked = [{ dictionary: 'F', frequencies: [{ value: 120, displayValue: '120' }] }];
        JSON.stringify([
            constructFrequencyHtml(empty),
            getFrequencyHarmonicRank(empty),
            constructFrequencyHtml(ranked),
        ])
    )JS"))
                            .toString();
    const auto values = QJsonDocument::fromJson(fields.toUtf8()).array();
    QCOMPARE(values.size(), 3);
    QCOMPARE(values.at(0).toString(), QString());
    QCOMPARE(values.at(1).toString(), QStringLiteral("9999999"));
    QCOMPARE(values.at(2).toString(),
             QStringLiteral(R"(<ul style="text-align: left;">)"
                            R"(<li>F: 120</li></ul>)"));
}

void PopupGlossaryTest::definitions_follow_the_popup_theme_data() {
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("muted");
    QTest::newRow("dark") << true << QStringLiteral("rgb(255, 255, 255)")
                          << QStringLiteral("#888888");
    QTest::newRow("light") << false << QStringLiteral("rgb(0, 0, 0)") << QStringLiteral("#777777");
}

// A profile can be dark on a light desktop and the other way round. The page
// sees the desktop's prefers-color-scheme, so one row always disagrees with it.
void PopupGlossaryTest::definitions_follow_the_popup_theme() {
    QFETCH(const bool, dark);
    QFETCH(const QString, text);
    QFETCH(const QString, muted);
    niratan::dictionary::PopupConfig config;
    config.theme.dark = dark;
    config.theme.background = "#123456";
    config.display.custom_css =
        "@media (prefers-color-scheme: dark) { .glossary-content { opacity: 0.5; } }";
    QWebEnginePage page;
    QVERIFY(load_popup(page, config));
    const auto colors = niratan::test::evaluate(page, QStringLiteral(R"JS(
        document.body.appendChild(createGlossarySection('A', [{ content: '"one"' }], true, 0));
        applyCustomCSS();
        const root = getComputedStyle(document.documentElement);
        JSON.stringify([
            getComputedStyle(document.querySelector('.glossary-content')).color,
            root.getPropertyValue('--text-color-light3').trim(),
            root.getPropertyValue('--background-color').trim(),
            getComputedStyle(document.querySelector('.glossary-content')).opacity,
        ])
    )JS"))
                            .toString();
    const auto values = QJsonDocument::fromJson(colors.toUtf8()).array();
    QCOMPARE(values.size(), 4);
    QCOMPARE(values.at(0).toString(), text);
    QCOMPARE(values.at(1).toString(), muted);
    // The configured background still wins over the stylesheet's default.
    QCOMPARE(values.at(2).toString(), QStringLiteral("#123456"));
    QCOMPARE(values.at(3).toString(), dark ? QStringLiteral("0.5") : QStringLiteral("1"));

    // Open results follow a later change of the theme.
    config.theme.dark = !dark;
    const auto opacity = niratan::test::evaluate(
        page,
        QString::fromStdString(niratan::dictionary::popup_theme_script(config.theme)) +
            QStringLiteral(
                "getComputedStyle(document.querySelector('.glossary-content')).opacity"));
    QCOMPARE(opacity.toString(), dark ? QStringLiteral("1") : QStringLiteral("0.5"));
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    PopupGlossaryTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_popup_glossary.moc"
