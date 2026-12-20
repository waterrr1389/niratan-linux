// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/anki/field_content.h"

#include <QTest>

using niratan::anki::DictionaryCategory;
using niratan::anki::MiningContext;
using niratan::anki::rename_single_glossary;
using niratan::anki::render_field;
using niratan::anki::Strings;
using niratan::anki::TermDictionary;
using niratan::anki::video_timestamp;
using niratan::anki::VideoMiningContext;

namespace {

std::string render(std::string_view field, const MiningContext& context = {},
                   const Strings& content = {}, const Strings& singles = {},
                   const std::vector<TermDictionary>& dictionaries = {}) {
    return render_field(field, context, content, singles, dictionaries);
}

std::string render_with_fallback(std::string_view field, std::string_view fallback,
                                 const Strings& content, const Strings& singles = {},
                                 const std::vector<TermDictionary>& dictionaries = {}) {
    return render_field(field, {}, content, singles, dictionaries, fallback);
}

const std::string kHeader = R"q(<li data-dictionary="A"><i>(n, A)</i> x)q";

VideoMiningContext video() {
    VideoMiningContext v;
    v.file_name = "ep1.mkv";
    v.cue_text = "こんにちは";
    v.cue_start = 3725.5;
    v.cue_end = 3727;
    v.previous_cue_text = "prev";
    v.screenshot_filename = "s.png";
    v.audio_clip_filename = "a.m4a";
    return v;
}

}  // namespace

class FieldContentTest : public QObject {
    Q_OBJECT

   private slots:
    void text_without_handlebars_is_unchanged();
    void simple_values_come_from_content();
    void missing_values_and_unknown_handlebars_are_empty();
    void a_handlebar_ends_at_the_first_closing_brace();
    void an_unclosed_or_broken_brace_is_plain_text();
    void glossary_variants_strip_the_header();
    void single_glossary_by_dictionary_name();
    void single_glossary_by_yomitan_marker_name();
    void rename_keeps_the_form_of_each_single_glossary();
    void selected_glossary_and_its_fallback();
    void selected_glossary_variants_use_the_swift_names();
    void category_glossary_skips_empty_and_follows_order();
    void category_fallback_tries_the_other_category_once();
    void sentence_marks_every_matched_occurrence();
    void cloze_splits_around_the_first_match();
    void document_title_and_cover_and_sasayaki();
    void video_values();
    void video_screenshot_falls_back_to_the_path();
    void video_handlebars_are_empty_without_a_video();
    void timestamps_round_to_milliseconds();
    void furigana_comes_from_content();
    void a_non_empty_selection_ignores_the_fallback();
    void an_empty_selection_resolves_the_fallback_handlebar();
    void the_default_fallback_is_empty();
    void guarded_fallbacks_are_empty();
    void the_fallback_is_one_whole_handlebar();
    void the_fallback_fills_its_place_in_the_field();
};

void FieldContentTest::text_without_handlebars_is_unchanged() {
    QCOMPARE(render("abc 決定"), std::string("abc 決定"));
    QCOMPARE(render(""), std::string());
}

void FieldContentTest::simple_values_come_from_content() {
    const Strings content = {{"expression", "決定"},
                             {"reading", "けってい"},
                             {"furiganaPlain", "決定[けってい]"},
                             {"frequenciesHtml", "f"},
                             {"freqHarmonicRank", "7"},
                             {"pitchPositions", "p"},
                             {"pitchCategories", "c"},
                             {"phoneticTranscriptions", "t"},
                             {"popupSelectionText", "s"},
                             {"audio", "u"}};
    QCOMPARE(render("{expression}・{reading}", {}, content), std::string("決定・けってい"));
    QCOMPARE(render("{furigana-plain}", {}, content), std::string("決定[けってい]"));
    QCOMPARE(render("{frequencies}{frequency-harmonic-rank}", {}, content), std::string("f7"));
    QCOMPARE(render("{pitch-accent-positions}{pitch-accent-categories}", {}, content),
             std::string("pc"));
    QCOMPARE(render("{phonetic-transcriptions}{popup-selection-text}{audio}", {}, content),
             std::string("tsu"));
}

void FieldContentTest::missing_values_and_unknown_handlebars_are_empty() {
    QCOMPARE(render("[{reading}]"), std::string("[]"));
    QCOMPARE(render("a{nope}b"), std::string("ab"));
    QCOMPARE(render("a{}b"), std::string("ab"));
}

void FieldContentTest::a_handlebar_ends_at_the_first_closing_brace() {
    const Strings content = {{"expression", "E"}, {"reading", "R"}};
    QCOMPARE(render("{expression} {reading}", {}, content), std::string("E R"));
    QCOMPARE(render("x{{expression}y", {}, content), std::string("xy"));
    QCOMPARE(render("{expression}}", {}, content), std::string("E}"));
}

void FieldContentTest::an_unclosed_or_broken_brace_is_plain_text() {
    const Strings content = {{"expression", "E"}};
    QCOMPARE(render("{expression", {}, content), std::string("{expression"));
    QCOMPARE(render("{expression\n}", {}, content), std::string("{expression\n}"));
    QCOMPARE(render("{ {expression}", {}, content), std::string(""));
}

void FieldContentTest::glossary_variants_strip_the_header() {
    const Strings content = {{"glossary", kHeader}, {"glossaryFirst", kHeader}};
    const std::string brief = R"q(<li data-dictionary="A">x)q";
    const std::string bare = R"q(<li data-dictionary="A"><i>(n)</i> x)q";
    QCOMPARE(render("{glossary}", {}, content), kHeader);
    QCOMPARE(render("{glossary-brief}", {}, content), brief);
    QCOMPARE(render("{glossary-no-dictionary}", {}, content), bare);
    QCOMPARE(render("{glossary-first}", {}, content), kHeader);
    QCOMPARE(render("{glossary-first-brief}", {}, content), brief);
    QCOMPARE(render("{glossary-first-no-dictionary}", {}, content), bare);
}

void FieldContentTest::single_glossary_by_dictionary_name() {
    const Strings singles = {{"A", kHeader}, {"B", "b"}};
    QCOMPARE(render("{single-glossary-B}", {}, {}, singles), std::string("b"));
    QCOMPARE(render("{single-glossary-A-brief}", {}, {}, singles),
             std::string(R"q(<li data-dictionary="A">x)q"));
    QCOMPARE(render("{single-glossary-A-no-dictionary}", {}, {}, singles),
             std::string(R"q(<li data-dictionary="A"><i>(n)</i> x)q"));
    QCOMPARE(render("[{single-glossary-Z}]", {}, {}, singles), std::string("[]"));
    QCOMPARE(render("[{single-glossary-B-brief}]", {}, {}, singles), std::string("[b]"));
}

// Yomitan names the marker with getKebabCase of the title; the exact title
// still wins, so mappings saved with it keep their dictionary.
void FieldContentTest::single_glossary_by_yomitan_marker_name() {
    const Strings singles = {{"OALDPE10", kHeader},
                             {"Jitendex.org [2024-05-01]", "jitendex"},
                             {"大辞林 第四版", "daijirin"},
                             {"ΛΕΞΙΚΟΣ", "lexikos"},
                             {"oaldpe10", "exact"}};
    QCOMPARE(render("{single-glossary-OALDPE10}", {}, {}, singles), kHeader);
    QCOMPARE(render("{single-glossary-oaldpe10}", {}, {}, singles), std::string("exact"));
    QCOMPARE(render("{single-glossary-jitendexorg-2024-05-01}", {}, {}, singles),
             std::string("jitendex"));
    QCOMPARE(render("{single-glossary-大辞林-第四版}", {}, {}, singles), std::string("daijirin"));
    // A final capital sigma lowercases to ς, as JavaScript's toLowerCase does.
    QCOMPARE(render("{single-glossary-λεξικος}", {}, {}, singles), std::string("lexikos"));

    const Strings oald = {{"OALDPE10", kHeader}};
    QCOMPARE(render("{single-glossary-oaldpe10}", {}, {}, oald), kHeader);
    QCOMPARE(render("{single-glossary-oaldpe10-brief}", {}, {}, oald),
             std::string(R"q(<li data-dictionary="A">x)q"));
    QCOMPARE(render("{single-glossary-oaldpe10-no-dictionary}", {}, {}, oald),
             std::string(R"q(<li data-dictionary="A"><i>(n)</i> x)q"));
    QCOMPARE(render("[{single-glossary-Oaldpe10}]", {}, {}, oald), std::string("[]"));
}

// A dictionary update renames the title: exact names take the new title,
// marker names the new marker name, each with its suffix, in one pass.
void FieldContentTest::rename_keeps_the_form_of_each_single_glossary() {
    const std::string_view old_title = "Jitendex.org [2024-05-01]";
    const std::string_view new_title = "Jitendex.org [2024-06-01]";
    QCOMPARE(rename_single_glossary("{single-glossary-Jitendex.org [2024-05-01]-brief}<br>"
                                    "{single-glossary-jitendexorg-2024-05-01}"
                                    "{single-glossary-jitendexorg-2024-05-01-no-dictionary}"
                                    "{single-glossary-Other}{glossary}{single-glossary-jitendex",
                                    old_title, new_title),
             std::string("{single-glossary-Jitendex.org [2024-06-01]-brief}<br>"
                         "{single-glossary-jitendexorg-2024-06-01}"
                         "{single-glossary-jitendexorg-2024-06-01-no-dictionary}"
                         "{single-glossary-Other}{glossary}{single-glossary-jitendex"));
    // The old title is also its marker name: the exact rule wins.
    QCOMPARE(rename_single_glossary("{single-glossary-new-brief}", "new", "New"),
             std::string("{single-glossary-New-brief}"));
    // Equal marker names leave marker handlebars as they are.
    QCOMPARE(rename_single_glossary("{single-glossary-Lex} {single-glossary-lex}", "Lex", "LEX"),
             std::string("{single-glossary-LEX} {single-glossary-lex}"));
}

void FieldContentTest::selected_glossary_and_its_fallback() {
    const Strings singles = {{"A", "a"}, {"B", "b"}, {"Z", ""}};
    Strings content = {{"selectedDictionary", "B"}, {"glossaryFirst", "first"}};
    QCOMPARE(render("{selected-glossary}", {}, content, singles), std::string("b"));
    QCOMPARE(render("{selected-glossary-fallback}", {}, content, singles), std::string("b"));

    content["selectedDictionary"] = "Q";
    QCOMPARE(render("{selected-glossary}", {}, content, singles), std::string());
    QCOMPARE(render("{selected-glossary-fallback}", {}, content, singles), std::string("first"));

    content["selectedDictionary"] = "Z";
    QCOMPARE(render("{selected-glossary-fallback}", {}, content, singles), std::string());

    content.erase("selectedDictionary");
    QCOMPARE(render("{selected-glossary-fallback}", {}, content, singles), std::string("first"));
}

// The handlebar names are selected-glossary-brief-fallback and
// selected-glossary-no-dictionary-fallback; the reverse order is not a name.
void FieldContentTest::selected_glossary_variants_use_the_swift_names() {
    const Strings singles = {{"A", kHeader}};
    const std::string brief = R"q(<li data-dictionary="A">x)q";
    const std::string bare = R"q(<li data-dictionary="A"><i>(n)</i> x)q";
    Strings content = {{"selectedDictionary", "A"}, {"glossaryFirst", kHeader}};
    QCOMPARE(render("{selected-glossary-brief}", {}, content, singles), brief);
    QCOMPARE(render("{selected-glossary-no-dictionary}", {}, content, singles), bare);
    QCOMPARE(render("{selected-glossary-brief-fallback}", {}, content, singles), brief);
    QCOMPARE(render("{selected-glossary-no-dictionary-fallback}", {}, content, singles), bare);
    QCOMPARE(render("[{selected-glossary-fallback-brief}]", {}, content, singles),
             std::string("[]"));
    QCOMPARE(render("[{selected-glossary-fallback-no-dictionary}]", {}, content, singles),
             std::string("[]"));

    content["selectedDictionary"] = "Q";
    QCOMPARE(render("[{selected-glossary-brief}]", {}, content, singles), std::string("[]"));
    QCOMPARE(render("{selected-glossary-brief-fallback}", {}, content, singles), brief);
    QCOMPARE(render("{selected-glossary-no-dictionary-fallback}", {}, content, singles), bare);
}

void FieldContentTest::category_glossary_skips_empty_and_follows_order() {
    const std::vector<TermDictionary> dictionaries = {{"M1", DictionaryCategory::monolingual},
                                                      {"X", DictionaryCategory::exclude},
                                                      {"B1", DictionaryCategory::bilingual},
                                                      {"M2", DictionaryCategory::monolingual},
                                                      {"M3", DictionaryCategory::monolingual}};
    const Strings singles = {
        {"M1", ""}, {"X", "x"}, {"B1", "bil"}, {"M2", "mono2"}, {"M3", "mono3"}};
    QCOMPARE(render("{monolingual-definition}", {}, {}, singles, dictionaries),
             std::string("mono2"));
    QCOMPARE(render("{bilingual-definition}", {}, {}, singles, dictionaries), std::string("bil"));
    QCOMPARE(render("[{monolingual-definition-brief}]", {}, {}, singles, dictionaries),
             std::string("[mono2]"));
    QCOMPARE(render("[{bilingual-definition-no-dictionary}]", {}, {}, singles, dictionaries),
             std::string("[bil]"));
}

void FieldContentTest::category_fallback_tries_the_other_category_once() {
    const std::vector<TermDictionary> dictionaries = {{"M1", DictionaryCategory::monolingual},
                                                      {"B1", DictionaryCategory::bilingual}};
    const Strings only_bilingual = {{"B1", "bil"}};
    QCOMPARE(render("{monolingual-definition}", {}, {}, only_bilingual, dictionaries),
             std::string());
    QCOMPARE(render("{monolingual-definition-fallback}", {}, {}, only_bilingual, dictionaries),
             std::string("bil"));
    const Strings only_monolingual = {{"M1", "mono"}};
    QCOMPARE(render("{bilingual-definition-fallback}", {}, {}, only_monolingual, dictionaries),
             std::string("mono"));
    QCOMPARE(render("{bilingual-definition-fallback-brief}", {}, {}, {}, dictionaries),
             std::string());
}

void FieldContentTest::sentence_marks_every_matched_occurrence() {
    MiningContext context;
    context.sentence = "決定を決定する";
    QCOMPARE(render("{sentence}", context), std::string("決定を決定する"));
    QCOMPARE(render("{sentence}", context, {{"matched", "決定"}}),
             std::string("<b>決定</b>を<b>決定</b>する"));
    QCOMPARE(render("{sentence}", context, {{"matched", ""}}), std::string("決定を決定する"));
    QCOMPARE(render("{sentence}", context, {{"matched", "無"}}), std::string("決定を決定する"));
}

void FieldContentTest::cloze_splits_around_the_first_match() {
    MiningContext context;
    context.sentence = "決定を決定する";
    const std::string_view cloze = "{cloze-prefix}<b>{cloze-body}</b>{cloze-suffix}";
    QCOMPARE(render(cloze, context, {{"matched", "決定"}}), std::string("<b>決定</b>を決定する"));
    QCOMPARE(render(cloze, context, {{"matched", "を決定"}}), std::string("決定<b>を決定</b>する"));
    QCOMPARE(render("{cloze-suffix}", context, {{"matched", "する"}}), std::string());
    // Nothing to split: the whole sentence stays in the prefix.
    for (const Strings& content :
         {Strings{}, Strings{{"matched", ""}}, Strings{{"matched", "無"}}}) {
        QCOMPARE(render(cloze, context, content), std::string("決定を決定する<b></b>"));
    }
}

void FieldContentTest::document_title_and_cover_and_sasayaki() {
    MiningContext context;
    QCOMPARE(render("[{document-title}]", context), std::string("[]"));
    context.document_title = "吾輩は猫である";
    context.cover_url = "http://localhost:1/cover/cover.png";
    context.sasayaki_audio_url = "http://localhost:1/sasayaki/audio.m4a";
    QCOMPARE(render("{document-title}", context), std::string("吾輩は猫である"));
    QCOMPARE(render("{book-cover}", context), context.cover_url);
    QCOMPARE(render("{sasayaki-audio}", context), context.sasayaki_audio_url);
}

void FieldContentTest::video_values() {
    MiningContext context;
    context.cover_url = "cover";
    context.sasayaki_audio_url = "audio";
    context.video = video();
    QCOMPARE(render("{video-file-name}", context), std::string("ep1.mkv"));
    QCOMPARE(render("{video-timestamp}", context), std::string("1:02:05.500"));
    QCOMPARE(render("{video-cue-start}", context), std::string("1:02:05.500"));
    QCOMPARE(render("{video-cue-end}", context), std::string("1:02:07.000"));
    QCOMPARE(render("{video-subtitle}", context), std::string("こんにちは"));
    QCOMPARE(render("{video-previous-subtitle}", context), std::string("prev"));
    QCOMPARE(render("[{video-next-subtitle}]", context), std::string("[]"));
    QCOMPARE(render("{video-screenshot}", context), std::string("s.png"));
    QCOMPARE(render("{video-audio-clip}", context), std::string("a.m4a"));
    QCOMPARE(render("{book-cover}", context), std::string("s.png"));
    QCOMPARE(render("{sasayaki-audio}", context), std::string("a.m4a"));
}

void FieldContentTest::video_screenshot_falls_back_to_the_path() {
    MiningContext context;
    VideoMiningContext v = video();
    v.screenshot_filename.reset();
    v.audio_clip_filename.reset();
    v.screenshot_path = "/tmp/s.png";
    context.video = v;
    QCOMPARE(render("{video-screenshot}", context), std::string("/tmp/s.png"));
    QCOMPARE(render("[{video-audio-clip}]", context), std::string("[]"));
    QCOMPARE(render("{book-cover}", context), std::string("/tmp/s.png"));
}

void FieldContentTest::video_handlebars_are_empty_without_a_video() {
    QCOMPARE(render("[{video-file-name}{video-timestamp}{video-subtitle}{video-screenshot}]"),
             std::string("[]"));
}

void FieldContentTest::timestamps_round_to_milliseconds() {
    QCOMPARE(video_timestamp(0), std::string("0:00:00.000"));
    QCOMPARE(video_timestamp(-4), std::string("0:00:00.000"));
    QCOMPARE(video_timestamp(59.9996), std::string("0:01:00.000"));
    QCOMPARE(video_timestamp(0.0005), std::string("0:00:00.001"));
    QCOMPARE(video_timestamp(36000.25), std::string("10:00:00.250"));
}

// {furigana} has no -brief or -no-dictionary variant.
void FieldContentTest::furigana_comes_from_content() {
    const Strings content = {{"furigana", "<ruby>決定<rt>けってい</rt></ruby>"},
                             {"furiganaPlain", "決定[けってい]"}};
    QCOMPARE(render("{furigana}", {}, content), std::string("<ruby>決定<rt>けってい</rt></ruby>"));
    QCOMPARE(render("{furigana}|{furigana-plain}", {}, content),
             std::string("<ruby>決定<rt>けってい</rt></ruby>|決定[けってい]"));
    QCOMPARE(render("[{furigana}]"), std::string("[]"));
    QCOMPARE(render("[{furigana-brief}{furigana-no-dictionary}]", {}, content), std::string("[]"));
}

void FieldContentTest::a_non_empty_selection_ignores_the_fallback() {
    const Strings content = {{"popupSelectionText", "選択"}, {"glossaryFirst", "first"}};
    QCOMPARE(render_with_fallback("{popup-selection-text}", "{glossary-first}", content),
             std::string("選択"));
    QCOMPARE(render_with_fallback("{popup-selection-text}", "{selected-glossary}", content),
             std::string("選択"));
}

// The fallback resolves on the same context, content and single glossaries.
void FieldContentTest::an_empty_selection_resolves_the_fallback_handlebar() {
    const std::vector<TermDictionary> dictionaries = {{"M1", DictionaryCategory::monolingual},
                                                      {"B1", DictionaryCategory::bilingual}};
    const Strings singles = {{"M1", "mono"}, {"B1", "bil"}, {"Other", "other"}};
    Strings content = {{"popupSelectionText", ""}, {"glossaryFirst", "first"}};
    const auto resolve = [&](std::string_view fallback, const Strings& glossaries) {
        return render_with_fallback("{popup-selection-text}", fallback, content, glossaries,
                                    dictionaries);
    };
    QCOMPARE(resolve("{glossary-first}", singles), std::string("first"));
    QCOMPARE(resolve("{monolingual-definition}", singles), std::string("mono"));
    QCOMPARE(resolve("{bilingual-definition}", singles), std::string("bil"));
    QCOMPARE(resolve("{monolingual-definition-fallback}", singles), std::string("mono"));
    QCOMPARE(resolve("{bilingual-definition-fallback}", singles), std::string("bil"));
    QCOMPARE(resolve("{single-glossary-Other}", singles), std::string("other"));

    const Strings only_bilingual = {{"B1", "bil"}};
    QCOMPARE(resolve("{monolingual-definition}", only_bilingual), std::string());
    QCOMPARE(resolve("{monolingual-definition-fallback}", only_bilingual), std::string("bil"));

    content.erase("popupSelectionText");
    QCOMPARE(resolve("{glossary-first}", singles), std::string("first"));
}

void FieldContentTest::the_default_fallback_is_empty() {
    const Strings content = {{"glossaryFirst", "first"}};
    QCOMPARE(render_with_fallback("[{popup-selection-text}]", "", content), std::string("[]"));
    QCOMPARE(render("[{popup-selection-text}]", {}, content), std::string("[]"));
}

// A selection cannot fall back to itself or to a selected-glossary field
// without the -fallback suffix, even when a glossary is selected.
void FieldContentTest::guarded_fallbacks_are_empty() {
    const Strings singles = {{"A", kHeader}};
    const Strings content = {{"selectedDictionary", "A"}, {"glossaryFirst", "first"}};
    for (const std::string_view fallback :
         {std::string_view("{selected-glossary}"), std::string_view("{selected-glossary-brief}"),
          std::string_view("{selected-glossary-no-dictionary}"),
          std::string_view("{popup-selection-text}")}) {
        QCOMPARE(render_with_fallback("[{popup-selection-text}]", fallback, content, singles),
                 std::string("[]"));
    }
    QCOMPARE(render_with_fallback("{popup-selection-text}", "{selected-glossary-fallback}", content,
                                  singles),
             kHeader);
}

// The fallback is one raw value: a single-glossary prefix drops the last
// character, anything else must be a whole handlebar name.
void FieldContentTest::the_fallback_is_one_whole_handlebar() {
    const Strings singles = {{"B", "b"}};
    const Strings content = {{"glossaryFirst", "first"}, {"reading", "R"}, {"expression", "E"}};
    for (const std::string_view fallback :
         {std::string_view("glossary-first"), std::string_view(" {glossary-first}"),
          std::string_view("{glossary-first}x"), std::string_view("{reading}{expression}"),
          std::string_view("{single-glossary-B}x")}) {
        QCOMPARE(render_with_fallback("[{popup-selection-text}]", fallback, content, singles),
                 std::string("[]"));
    }
    // The last character of a single-glossary fallback is dropped unchecked.
    QCOMPARE(
        render_with_fallback("{popup-selection-text}", "{single-glossary-Bx", content, singles),
        std::string("b"));
}

// The fallback value replaces the handlebar's own regex match.
void FieldContentTest::the_fallback_fills_its_place_in_the_field() {
    const Strings content = {{"popupSelectionText", ""}, {"glossaryFirst", "first"}};
    QCOMPARE(render_with_fallback("A {popup-selection-text} B", "{glossary-first}", content),
             std::string("A first B"));
}

QTEST_APPLESS_MAIN(FieldContentTest)
#include "tst_field_content.moc"
