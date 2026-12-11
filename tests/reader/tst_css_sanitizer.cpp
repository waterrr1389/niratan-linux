// SPDX-License-Identifier: GPL-3.0-or-later
//
// Follows Niratan 609d2d7 Util/CSSSanitizer.swift: calibreRule,
// writingModeProperties, sanitizeCSS, sanitizeDeclaration and propertyName.

#include "services/reader/css_sanitizer.h"

#include <QByteArray>
#include <QTest>

#include <string>

using niratan::reader::sanitize_css;

namespace {

// sanitizeCSS appends this once when any rule lost a line-height.
const QByteArray kBodyLineHeight("\nbody { line-height: 1.65; }\n");

}  // namespace

class CssSanitizerTest : public QObject {
    Q_OBJECT

   private slots:
    void calibre_rules_are_sanitized_data();
    void calibre_rules_are_sanitized();
};

void CssSanitizerTest::calibre_rules_are_sanitized_data() {
    QTest::addColumn<QByteArray>("css");
    QTest::addColumn<QByteArray>("expected");

    // B1: calibreRule.
    QTest::newRow("B1-calibre-with-digits")
        << QByteArray(".calibre1 {line-height:2}") << QByteArray(".calibre1 {}") + kBodyLineHeight;
    QTest::newRow("B1-bare-calibre-body-c-and-p-digits")
        << QByteArray(".calibre{line-height:2}\n.body{line-height:2}\n.c{line-height:2}\n"
                      ".p7{line-height:2}")
        << QByteArray(".calibre{}\n.body{}\n.c{}\n.p7{}") + kBodyLineHeight;
    QTest::newRow("B1-a-rule-on-a-later-line")
        << QByteArray("p{color:red}\n.c2{line-height:2}")
        << QByteArray("p{color:red}\n.c2{}") + kBodyLineHeight;
    QTest::newRow("B1-leading-blank-lines-and-whitespace-stay-in-the-selector")
        << QByteArray("\n\n  \t.c2\n{writing-mode:vertical-rl}") << QByteArray("\n\n  \t.c2\n{}");
    QTest::newRow("B1-unicode-whitespace-around-the-selector")
        << QByteArray("　.c1　{writing-mode:vertical-rl}") << QByteArray("　.c1　{}");
    QTest::newRow("B1-the-body-spans-lines-to-the-first-brace")
        << QByteArray(".c1{\n  color: red;\n  line-height: 2\n}")
        << QByteArray(".c1{\n  color: red}") + kBodyLineHeight;
    for (const char* unmatched :
         {"p.calibre1 {line-height:2}", ".calibre1, .calibre2 {line-height:2}",
          ".c3 p {line-height:2}", ".p {line-height:2}", ".calibrex {line-height:2}",
          ".Calibre1 {line-height:2}", "x .c1 {line-height:2}"}) {
        QTest::addRow("B1-not-matched: %s", unmatched)
            << QByteArray(unmatched) << QByteArray(unmatched);
    }

    // B2: split on ";" keeping empty pieces.
    QTest::newRow("B2-empty-pieces-are-kept")
        << QByteArray(".calibre1 { color: red; ; margin: 0 }")
        << QByteArray(".calibre1 { color: red; ; margin: 0 }");

    // B3: writingModeProperties and propertyName.
    QTest::newRow("B3-writing-mode-name-is-trimmed-and-lowercased")
        << QByteArray(".c1{ Writing-Mode : vertical-rl;color:red}") << QByteArray(".c1{color:red}");
    QTest::newRow("B3-prefixed-writing-modes")
        << QByteArray(".c1{-webkit-writing-mode:vertical-rl;-epub-writing-mode:vertical-rl;"
                      "color:red}")
        << QByteArray(".c1{color:red}");

    // B4: didStripLineHeight.
    QTest::newRow("B4-body-line-height-is-appended-once")
        << QByteArray(".p1{line-height:2;color:red}\n.p2{line-height:3}")
        << QByteArray(".p1{color:red}\n.p2{}") + kBodyLineHeight;

    // B5: stripHeight.
    QTest::newRow("B5-height-goes-beside-a-writing-mode")
        << QByteArray(".c1{height:100%;writing-mode:vertical-rl}") << QByteArray(".c1{}");
    QTest::newRow("B5-height-stays-without-a-writing-mode")
        << QByteArray(".c1{height:100%;color:red}") << QByteArray(".c1{height:100%;color:red}");
    QTest::newRow("B5-max-height-stays")
        << QByteArray(".c1{max-height:100%;-epub-writing-mode:vertical-rl}")
        << QByteArray(".c1{max-height:100%}");
    QTest::newRow("B5-writing-mode-in-another-rule-does-not-count")
        << QByteArray(".c1{writing-mode:vertical-rl}\n.c2{height:1em}")
        << QByteArray(".c1{}\n.c2{height:1em}");

    // B6: text-indent.
    QTest::newRow("B6-negative-indent-is-kept")
        << QByteArray(".calibre{text-indent:-1em;}") << QByteArray(".calibre{text-indent:-1em;}");
    QTest::newRow("B6-negative-indent-is-kept-as-written")
        << QByteArray(".c1{  TEXT-INDENT :  -2em }") << QByteArray(".c1{  TEXT-INDENT :  -2em }");
    QTest::newRow("B6-other-indent-becomes-zero")
        << QByteArray(".calibre{text-indent: 2em}") << QByteArray(".calibre{ text-indent: 0}");
    QTest::newRow("B6-zero-indent-is-rewritten-too")
        << QByteArray(".c1{text-indent:0;color:red}")
        << QByteArray(".c1{ text-indent: 0;color:red}");

    // B7: propertyName without ":", untouched text, several rules, CRLF.
    QTest::newRow("B7-a-piece-without-colon-is-its-own-name")
        << QByteArray(".c1{ LINE-HEIGHT }") << QByteArray(".c1{}") + kBodyLineHeight;
    QTest::newRow("B7-text-outside-rules-is-untouched")
        << QByteArray("/* note */\np { line-height: 2 }\n.c1{color:red}\n")
        << QByteArray("/* note */\np { line-height: 2 }\n.c1{color:red}\n");
    QTest::newRow("B7-several-rules-are-each-processed")
        << QByteArray(".c1{writing-mode:x;color:red}\n.p2{height:1px;writing-mode:x}\n"
                      ".calibre3{text-indent:1em}")
        << QByteArray(".c1{color:red}\n.p2{}\n.calibre3{ text-indent: 0}");
    QTest::newRow("B7-crlf-lines") << QByteArray(".c1{line-height:2}\r\n.c2{writing-mode:x}\r\n")
                                   << QByteArray(".c1{}\r\n.c2{}\r\n") + kBodyLineHeight;
}

void CssSanitizerTest::calibre_rules_are_sanitized() {
    QFETCH(QByteArray, css);
    QFETCH(QByteArray, expected);

    QCOMPARE(QByteArray::fromStdString(sanitize_css(css.toStdString())), expected);
}

QTEST_APPLESS_MAIN(CssSanitizerTest)
#include "tst_css_sanitizer.moc"
