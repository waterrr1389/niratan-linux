// SPDX-License-Identifier: GPL-3.0-or-later

#include "field_content.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <QChar>
#include <QString>

#include "glossary_markup.h"
#include "models/anki/mining_context.h"

namespace niratan::anki {
namespace {

// The pattern {.*?} holds no line break, so a '{' only starts a handlebar
// when the next '}' is on the same line.
constexpr char kOpen = '{';
constexpr char kClose = '}';

// Matched against handlebar names with the braces already removed.
constexpr std::string_view kSingleGlossaryPrefix = "single-glossary-";
constexpr std::string_view kBriefSuffix = "-brief";
constexpr std::string_view kNoDictionarySuffix = "-no-dictionary";

// Handlebars the popup-selection-text fallback may not name.
constexpr std::array<std::string_view, 4> kGuardedFallbacks = {
    "{selected-glossary}", "{selected-glossary-brief}", "{selected-glossary-no-dictionary}",
    "{popup-selection-text}"};

// Which glossary clean-up a -brief or -no-dictionary handlebar applies.
enum class Strip { none, glossary_headers, dictionary_name };

std::string lookup(const Strings& values, std::string_view key) {
    const auto it = values.find(key);
    return it == values.end() ? std::string{} : it->second;
}

// ECMAScript \s: the Zs category plus the listed format and line characters.
bool is_js_space(char32_t c) {
    return c == U'\t' || c == U'\n' || c == U'\v' || c == U'\f' || c == U'\r' || c == U'\uFEFF' ||
        c == U'\u2028' || c == U'\u2029' || QChar::category(c) == QChar::Separator_Space;
}

}  // namespace

std::string yomitan_kebab_case(std::string_view text) {
    const QString source = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
    std::u32string kept;
    for (char32_t c : source.toUcs4()) {
        if (c == U'_' || is_js_space(c)) {
            c = U'-';
        }
        if (c == U'-') {
            if (kept.empty() || kept.back() != U'-') {
                kept.push_back(c);
            }
        } else if (QChar::isLetter(c) || QChar::isNumber(c)) {
            kept.push_back(c);
        }
    }
    if (!kept.empty() && kept.front() == U'-') {
        kept.erase(0, 1);
    }
    if (!kept.empty() && kept.back() == U'-') {
        kept.pop_back();
    }
    // JavaScript's toLowerCase applies Final_Sigma; QString::toLower does not.
    // The case-ignorable characters that rule skips are gone after the filter
    // above, apart from modifier letters, so only direct neighbours are read.
    const auto cased = [](char32_t c) {
        return QChar::isUpper(c) || QChar::isLower(c) || QChar::isTitleCase(c);
    };
    for (std::size_t i = 1; i < kept.size(); ++i) {
        if (kept[i] == U'\u03A3' && cased(kept[i - 1]) &&
            (i + 1 == kept.size() || !cased(kept[i + 1]))) {
            kept[i] = U'\u03C2';
        }
    }
    return QString::fromUcs4(kept.data(), static_cast<qsizetype>(kept.size()))
        .toLower()
        .toStdString();
}

namespace {

// The title in a {single-glossary-...} handlebar, split from its strip suffix.
// The prefix is tested with its opening brace, and the last character is
// dropped as the closing brace without checking it.
struct SingleGlossaryName {
    std::string_view title;
    std::string_view suffix;
    Strip strip = Strip::none;
};

std::optional<SingleGlossaryName> single_glossary_name(std::string_view handlebar) {
    if (!handlebar.starts_with(kOpen) || !handlebar.substr(1).starts_with(kSingleGlossaryPrefix)) {
        return std::nullopt;
    }
    std::string_view title = handlebar.substr(1 + kSingleGlossaryPrefix.size());
    if (!title.empty()) {
        title.remove_suffix(1);
    }
    if (title.ends_with(kBriefSuffix)) {
        title.remove_suffix(kBriefSuffix.size());
        return SingleGlossaryName{title, kBriefSuffix, Strip::glossary_headers};
    }
    if (title.ends_with(kNoDictionarySuffix)) {
        title.remove_suffix(kNoDictionarySuffix.size());
        return SingleGlossaryName{title, kNoDictionarySuffix, Strip::dictionary_name};
    }
    return SingleGlossaryName{title, {}, Strip::none};
}

// Copies field_content with each handlebar, found as the contract describes,
// replaced by value(handlebar).
template <typename Value> std::string map_handlebars(std::string_view field_content, Value value) {
    std::string mapped;
    mapped.reserve(field_content.size());
    std::size_t pos = 0;
    while (pos < field_content.size()) {
        if (field_content[pos] != kOpen) {
            mapped.push_back(field_content[pos]);
            ++pos;
            continue;
        }
        std::size_t close = pos + 1;
        while (close < field_content.size() && field_content[close] != kClose &&
               field_content[close] != '\n' && field_content[close] != '\r') {
            ++close;
        }
        if (close == field_content.size() || field_content[close] != kClose) {
            mapped.push_back(field_content[pos]);
            ++pos;
            continue;
        }
        mapped.append(value(field_content.substr(pos, close - pos + 1)));
        pos = close + 1;
    }
    return mapped;
}

// The exact title first, so mappings saved with the title keep working, then
// the first title in key order whose Yomitan marker name is `name`.
std::string single_glossary(const Strings& singles, std::string_view name,
                            const std::vector<TermDictionary>& dictionaries) {
    if (const auto it = singles.find(name); it != singles.end()) {
        return it->second;
    }
    // `singles` lacks an installed dictionary without an entry for the word.
    if (std::ranges::contains(dictionaries, name, &TermDictionary::title)) {
        return {};
    }
    for (const auto& [title, glossary] : singles) {
        if (yomitan_kebab_case(title) == name) {
            return glossary;
        }
    }
    return {};
}

// Splits the sentence around the first occurrence of `matched`. Without a
// match the whole sentence is the prefix.
struct Cloze {
    std::string_view prefix;
    std::string_view body;
    std::string_view suffix;
};

Cloze cloze(std::string_view sentence, const Strings& content) {
    const auto matched = content.find("matched");
    if (matched == content.end() || matched->second.empty()) {
        return {sentence, {}, {}};
    }
    const std::size_t hit = sentence.find(matched->second);
    if (hit == std::string_view::npos) {
        return {sentence, {}, {}};
    }
    const std::size_t end = hit + matched->second.size();
    return {sentence.substr(0, hit), sentence.substr(hit, end - hit), sentence.substr(end)};
}

std::string apply_strip(std::string_view html, Strip strip) {
    switch (strip) {
        case Strip::glossary_headers:
            return strip_glossary_headers(html);
        case Strip::dictionary_name:
            return strip_dictionary_name(html);
        case Strip::none:
            break;
    }
    return std::string(html);
}

// The selected glossary falls back to glossaryFirst only when the key is
// absent; a present empty value wins.
std::string selected_glossary(const Strings& content, const Strings& singles, bool fallback) {
    const std::string key = lookup(content, "selectedDictionary");
    const auto it = singles.find(key);
    if (it != singles.end()) {
        return it->second;
    }
    return fallback ? lookup(content, "glossaryFirst") : std::string{};
}

// First non-empty single glossary of the category, in dictionary order.
std::string category_glossary(DictionaryCategory category, const Strings& singles,
                              const std::vector<TermDictionary>& dictionaries) {
    for (const TermDictionary& dictionary : dictionaries) {
        if (dictionary.category != category) {
            continue;
        }
        const auto it = singles.find(dictionary.title);
        if (it != singles.end() && !it->second.empty()) {
            return it->second;
        }
    }
    return {};
}

std::string definition_glossary(DictionaryCategory category, bool fallback, const Strings& singles,
                                const std::vector<TermDictionary>& dictionaries) {
    std::string glossary = category_glossary(category, singles, dictionaries);
    if (!glossary.empty() || !fallback) {
        return glossary;
    }
    const DictionaryCategory other = category == DictionaryCategory::monolingual
        ? DictionaryCategory::bilingual
        : DictionaryCategory::monolingual;
    return category_glossary(other, singles, dictionaries);
}

// The file name, else the path, else empty: an empty file name is kept, only an
// absent one falls through.
std::string media_value(const std::optional<std::string>& file_name,
                        const std::optional<std::string>& path) {
    if (file_name) {
        return *file_name;
    }
    if (path) {
        return *path;
    }
    return {};
}

std::string video_media(const VideoMiningContext& video, bool audio) {
    return audio ? media_value(video.audio_clip_filename, video.audio_clip_path)
                 : media_value(video.screenshot_filename, video.screenshot_path);
}

// Wraps every occurrence of `matched` in <b></b>, left to right and
// non-overlapping. An empty needle leaves the text alone, which also keeps the
// scan from looping.
std::string wrap_matches(std::string_view sentence, std::string_view matched) {
    if (matched.empty()) {
        return std::string(sentence);
    }
    std::string marked;
    marked.reserve(sentence.size() + 7);
    std::size_t pos = 0;
    while (pos <= sentence.size()) {
        const std::size_t hit = sentence.find(matched, pos);
        if (hit == std::string_view::npos) {
            break;
        }
        marked.append(sentence.substr(pos, hit - pos));
        marked.append("<b>");
        marked.append(matched);
        marked.append("</b>");
        pos = hit + matched.size();
    }
    if (pos < sentence.size()) {
        marked.append(sentence.substr(pos));
    }
    return marked;
}

std::string handlebar_value(std::string_view handlebar, const MiningContext& context,
                            const Strings& content, const Strings& singles,
                            const std::vector<TermDictionary>& dictionaries,
                            std::string_view fallback) {
    if (const auto single = single_glossary_name(handlebar)) {
        return apply_strip(single_glossary(singles, single->title, dictionaries), single->strip);
    }

    if (handlebar.size() < 2 || handlebar.front() != kOpen || handlebar.back() != kClose) {
        return {};
    }
    std::string_view name = handlebar.substr(1, handlebar.size() - 2);

    // Unlike every other name, the fallback variants of the selected glossary
    // put the strip suffix before "-fallback".
    if (name == "selected-glossary-brief-fallback") {
        return strip_glossary_headers(selected_glossary(content, singles, true));
    }
    if (name == "selected-glossary-no-dictionary-fallback") {
        return strip_dictionary_name(selected_glossary(content, singles, true));
    }

    // The suffix applies only to the names that have such a variant; the
    // remaining names are matched without it below.
    Strip strip = Strip::none;
    if (name.ends_with(kBriefSuffix)) {
        name.remove_suffix(kBriefSuffix.size());
        strip = Strip::glossary_headers;
    } else if (name.ends_with(kNoDictionarySuffix)) {
        name.remove_suffix(kNoDictionarySuffix.size());
        strip = Strip::dictionary_name;
    }

    if (name == "glossary") {
        return apply_strip(lookup(content, "glossary"), strip);
    }
    if (name == "glossary-first") {
        return apply_strip(lookup(content, "glossaryFirst"), strip);
    }
    if (name == "selected-glossary") {
        return apply_strip(selected_glossary(content, singles, false), strip);
    }
    if (name == "selected-glossary-fallback" && strip == Strip::none) {
        return selected_glossary(content, singles, true);
    }
    if (name == "monolingual-definition") {
        return apply_strip(
            definition_glossary(DictionaryCategory::monolingual, false, singles, dictionaries),
            strip);
    }
    if (name == "monolingual-definition-fallback") {
        return apply_strip(
            definition_glossary(DictionaryCategory::monolingual, true, singles, dictionaries),
            strip);
    }
    if (name == "bilingual-definition") {
        return apply_strip(
            definition_glossary(DictionaryCategory::bilingual, false, singles, dictionaries),
            strip);
    }
    if (name == "bilingual-definition-fallback") {
        return apply_strip(
            definition_glossary(DictionaryCategory::bilingual, true, singles, dictionaries), strip);
    }

    if (strip != Strip::none) {
        return {};
    }

    if (name == "expression") {
        return lookup(content, "expression");
    }
    if (name == "reading") {
        return lookup(content, "reading");
    }
    if (name == "furigana") {
        return lookup(content, "furigana");
    }
    if (name == "furigana-plain") {
        return lookup(content, "furiganaPlain");
    }
    if (name == "audio") {
        return lookup(content, "audio");
    }
    if (name == "popup-selection-text") {
        std::string selection = lookup(content, "popupSelectionText");
        if (!selection.empty()) {
            return selection;
        }
        // The guarded names give empty, even when the selected glossary exists,
        // so a fallback never recurses.
        if (std::ranges::find(kGuardedFallbacks, fallback) != kGuardedFallbacks.end()) {
            return {};
        }
        return handlebar_value(fallback, context, content, singles, dictionaries, {});
    }
    if (name == "frequencies") {
        return lookup(content, "frequenciesHtml");
    }
    if (name == "frequency-harmonic-rank") {
        return lookup(content, "freqHarmonicRank");
    }
    if (name == "pitch-accent-positions") {
        return lookup(content, "pitchPositions");
    }
    if (name == "pitch-accent-categories") {
        return lookup(content, "pitchCategories");
    }
    if (name == "phonetic-transcriptions") {
        return lookup(content, "phoneticTranscriptions");
    }
    if (name == "sentence") {
        const auto matched = content.find("matched");
        if (matched == content.end()) {
            return context.sentence;
        }
        return wrap_matches(context.sentence, matched->second);
    }
    if (name == "cloze-prefix") {
        return std::string(cloze(context.sentence, content).prefix);
    }
    if (name == "cloze-body") {
        return std::string(cloze(context.sentence, content).body);
    }
    if (name == "cloze-suffix") {
        return std::string(cloze(context.sentence, content).suffix);
    }
    if (name == "document-title") {
        return context.document_title.value_or(std::string{});
    }

    if (name == "book-cover") {
        return context.video ? video_media(*context.video, false) : context.cover_url;
    }
    if (name == "sasayaki-audio") {
        return context.video ? video_media(*context.video, true) : context.sasayaki_audio_url;
    }

    if (!context.video) {
        return {};
    }
    const VideoMiningContext& video = *context.video;
    if (name == "video-file-name") {
        return video.file_name;
    }
    if (name == "video-timestamp") {
        return video_timestamp(video.cue_start);
    }
    if (name == "video-cue-start") {
        return video_timestamp(video.cue_start);
    }
    if (name == "video-cue-end") {
        return video_timestamp(video.cue_end);
    }
    if (name == "video-subtitle") {
        return video.cue_text;
    }
    if (name == "video-previous-subtitle") {
        return video.previous_cue_text.value_or(std::string{});
    }
    if (name == "video-next-subtitle") {
        return video.next_cue_text.value_or(std::string{});
    }
    if (name == "video-screenshot") {
        return video_media(video, false);
    }
    if (name == "video-audio-clip") {
        return video_media(video, true);
    }
    return {};
}

}  // namespace

std::string video_timestamp(double seconds) {
    // Rounded to milliseconds; negative and NaN times are 0.
    const double milliseconds = seconds * 1000.0;
    long long total = 0;
    if (milliseconds > 0.0) {
        total = std::llround(milliseconds);
    }
    const long long hours = total / 3'600'000;
    const long long minutes = (total / 60'000) % 60;
    const long long remainder_seconds = (total / 1000) % 60;
    const long long remainder_milliseconds = total % 1000;

    char formatted[64];
    std::snprintf(formatted, sizeof formatted, "%lld:%02lld:%02lld.%03lld", hours, minutes,
                  remainder_seconds, remainder_milliseconds);
    return formatted;
}

std::string render_field(std::string_view field_content, const MiningContext& context,
                         const Strings& content, const Strings& single_glossaries,
                         const std::vector<TermDictionary>& dictionaries,
                         std::string_view popup_selection_text_fallback) {
    return map_handlebars(field_content, [&](std::string_view handlebar) {
        return handlebar_value(handlebar, context, content, single_glossaries, dictionaries,
                               popup_selection_text_fallback);
    });
}

std::string rename_single_glossary(std::string_view field_content, std::string_view old_title,
                                   std::string_view new_title) {
    const std::string old_marker = yomitan_kebab_case(old_title);
    const std::string new_marker = yomitan_kebab_case(new_title);
    // One pass over the handlebars, so a renamed handlebar is never matched
    // again, for instance when the old title is the new marker name.
    return map_handlebars(field_content, [&](std::string_view handlebar) {
        const auto single = single_glossary_name(handlebar);
        std::string_view title;
        if (single && single->title == old_title) {
            title = new_title;
        } else if (single && single->title == old_marker) {
            title = new_marker;
        } else {
            return std::string(handlebar);
        }
        std::string renamed(1, kOpen);
        renamed.append(kSingleGlossaryPrefix).append(title).append(single->suffix);
        renamed.push_back(kClose);
        return renamed;
    });
}

}  // namespace niratan::anki
