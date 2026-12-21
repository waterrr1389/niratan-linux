// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/dictionary/popup_html.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTest>

#include <string>

using niratan::dictionary::popup_shell_html;
using niratan::dictionary::PopupConfig;
using niratan::dictionary::PopupDisplaySettings;
using niratan::dictionary::PopupTheme;

namespace {

// The JSON value of a `window.<name> = <value>;` assignment.
std::string array_section(const std::string& html, const std::string& name) {
    const std::string marker = "window." + name + " = ";
    const std::size_t start = html.find(marker);
    if (start == std::string::npos) {
        return {};
    }
    const std::size_t value_start = start + marker.size();
    const std::size_t end = html.find(";\n", value_start);
    if (end == std::string::npos) {
        return {};
    }
    return html.substr(value_start, end - value_start);
}

}  // namespace

class PopupHtmlTest : public QObject {
    Q_OBJECT

   private slots:
    void closing_tags_in_data_are_escaped();
    void only_shell_scripts_can_use_the_web_channel();
    void selection_script_runs_before_the_popup_script();
    void query_source_global_is_json_escaped();
    void accent_overrides_the_stylesheet_only_when_set();
};

void PopupHtmlTest::closing_tags_in_data_are_escaped() {
    const QString text = "</script><script>alert(1)</script>";
    QJsonObject entry;
    entry.insert("expression", text);
    const QJsonArray entries{entry};

    const std::string html = popup_shell_html(entries, {}, PopupConfig{}, "", "", "");
    const std::string section = array_section(html, "lookupEntries");

    QVERIFY(!section.empty());
    QVERIFY(section.find("</script>") == std::string::npos);
    const QJsonDocument embedded = QJsonDocument::fromJson(QByteArray::fromStdString(section));
    QCOMPARE(embedded.array().first().toObject().value("expression").toString(), text);
}

// The globals, selection.js, the language assignment and the popup bundle form one
// nonced script sequence.
void PopupHtmlTest::only_shell_scripts_can_use_the_web_channel() {
    const auto html =
        QString::fromStdString(popup_shell_html({}, {}, PopupConfig{}, "", "//selection", "//JS"));
    const auto policy = QRegularExpression("script-src 'nonce-([a-f0-9-]+)'").match(html);
    QVERIFY(policy.hasMatch());
    QCOMPARE(html.count("<script nonce=\"" + policy.captured(1) + "\">"), 4);
    QVERIFY(!html.contains("<script>"));
}

// The selection script runs before the language assignment, which runs
// before the popup bundle.
void PopupHtmlTest::selection_script_runs_before_the_popup_script() {
    PopupConfig config;
    config.display.content_language_id = "en";
    const std::string selection = "window.hoshiSelection = {language: 'ja'};";
    const std::string popup_script = "//POPUP";

    const std::string html = popup_shell_html({}, {}, config, "", selection, popup_script);

    const std::size_t selection_at = html.find(selection);
    const std::size_t language_at = html.find("window.hoshiSelection.language = 'en';");
    const std::size_t popup_at = html.find(popup_script);
    QVERIFY(selection_at != std::string::npos);
    QVERIFY(language_at != std::string::npos);
    QVERIFY(popup_at != std::string::npos);
    QVERIFY(selection_at < language_at);
    QVERIFY(language_at < popup_at);
    QVERIFY(html.find("window.scanNonJapaneseText") < selection_at);
}

// The query reaches the popup as a JSON string and cannot close the script.
void PopupHtmlTest::query_source_global_is_json_escaped() {
    PopupConfig config;
    config.display.query_source = "a\"b</script>";

    const std::string html = popup_shell_html({}, {}, config, "", "", "");

    const std::string section = array_section(html, "dictionaryQuerySource");
    QVERIFY(!section.empty());
    QVERIFY(section.find("</") == std::string::npos);
    const QJsonArray decoded =
        QJsonDocument::fromJson(QByteArray::fromStdString("[" + section + "]")).array();
    QCOMPARE(decoded.size(), 1);
    QCOMPARE(decoded.at(0).toString(), QStringLiteral("a\"b</script>"));
}

void PopupHtmlTest::accent_overrides_the_stylesheet_only_when_set() {
    PopupConfig config;
    QVERIFY(!popup_shell_html({}, {}, config, "", "", "").contains("accent"));
    config.theme.accent = "#8A5023";
    const std::string html = popup_shell_html({}, {}, config, "", "", "");
    QVERIFY(html.contains("--accent-color: #8A5023;"));
    QVERIFY(html.contains("--interface-accent: #8A5023;"));
}

QTEST_APPLESS_MAIN(PopupHtmlTest)
#include "tst_popup_html.moc"
