// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glossary HTML the popup script builds for Anki fields, following
// Features/Popup/popup.js (constructGlossaryHtml, constructSingleGlossaryHtml)
// at Niratan 609d2d7. The popup shell from services/dictionary/popup_html
// runs in a headless page; both functions read window.lookupEntries,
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

}  // namespace

class PopupGlossaryTest : public QObject {
    Q_OBJECT

   private slots:
    void glossary_html_numbers_groups_and_styles_each_dictionary();
};

void PopupGlossaryTest::glossary_html_numbers_groups_and_styles_each_dictionary() {
    const auto assets = niratan::dictionary::load_popup_assets();
    QVERIFY(!assets.js.empty());
    const auto shell =
        niratan::dictionary::popup_shell_html(QJsonArray{}, {}, niratan::dictionary::PopupConfig{},
                                              assets.css, assets.selection, assets.js);
    QWebEnginePage page;
    QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QString::fromStdString(shell));
    QVERIFY(loaded.wait(15000));
    QVERIFY(loaded.last().at(0).toBool());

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

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    PopupGlossaryTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_popup_glossary.moc"
