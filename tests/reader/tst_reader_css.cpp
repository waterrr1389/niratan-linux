// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/reader/reader_css.h"

#include <QTest>

#include <string>

using niratan::reader::Appearance;
using niratan::reader::Colors;
using niratan::reader::PageSize;
using niratan::reader::reader_css;

namespace {

Appearance base() {
    Appearance appearance;
    appearance.selected_font = "Noto Serif JP";
    return appearance;
}

PageSize page() {
    return PageSize{800, 600};
}

Colors colors() {
    return Colors{"#111111", "#FAFAFA", "#222222", "#EEEEEE"};
}

bool has(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

}  // namespace

class ReaderCssTest : public QObject {
    Q_OBJECT

   private slots:
    void two_columns_only_apply_to_paged_horizontal_writing();
    void typography_switches_apply_only_when_advanced();
    void furigana_modes_change_the_rules();
};

void ReaderCssTest::two_columns_only_apply_to_paged_horizontal_writing() {
    Appearance appearance = base();
    appearance.vertical_writing = false;
    appearance.two_column = true;
    QVERIFY(has(reader_css(appearance, page(), colors(), ""), "column-count: 2 !important;"));

    appearance.paragraph_mode = true;
    QVERIFY(!has(reader_css(appearance, page(), colors(), ""), "column-count: 2"));

    appearance.paragraph_mode = false;
    appearance.continuous = true;
    QVERIFY(!has(reader_css(appearance, page(), colors(), ""), "column-count: 2"));

    appearance.continuous = false;
    appearance.vertical_writing = true;
    QVERIFY(!has(reader_css(appearance, page(), colors(), ""), "column-count: 2"));
}

void ReaderCssTest::typography_switches_apply_only_when_advanced() {
    Appearance appearance = base();
    appearance.line_height = 1.8;
    appearance.character_spacing = 0.1;
    QVERIFY(!has(reader_css(appearance, page(), colors(), ""), "line-height: 1.8"));

    appearance.layout_advanced = true;
    const std::string css = reader_css(appearance, page(), colors(), "");
    QVERIFY(has(css, "line-height: 1.8 !important;"));
    QVERIFY(has(css, "letter-spacing: 0.001em !important;"));
    QVERIFY(has(css, "text-align: start !important;"));

    appearance.justify_text = true;
    QVERIFY(!has(reader_css(appearance, page(), colors(), ""), "text-align: start !important;"));
}

void ReaderCssTest::furigana_modes_change_the_rules() {
    Appearance appearance = base();
    const std::string off = reader_css(appearance, page(), colors(), "");
    QVERIFY(!has(off, "opacity: 0.4"));
    QVERIFY(has(off, "ruby.furigana-hidden > rt"));

    appearance.furigana_mode = "Dimmed";
    QVERIFY(has(reader_css(appearance, page(), colors(), ""),
                "ruby > rt, ruby > rp { opacity: 0.4 !important; }"));

    appearance.furigana_mode = "Toggle";
    const std::string toggle = reader_css(appearance, page(), colors(), "");
    QVERIFY(has(toggle, "ruby.furigana-hidden > rt {"));
    QVERIFY(has(toggle, "background-size: 0.14em 100% !important;"));

    appearance.vertical_writing = false;
    QVERIFY(has(reader_css(appearance, page(), colors(), ""),
                "background-size: 100% 0.14em !important;"));
}

QTEST_APPLESS_MAIN(ReaderCssTest)
#include "tst_reader_css.moc"
