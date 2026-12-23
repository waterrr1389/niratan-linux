// SPDX-License-Identifier: GPL-3.0-or-later
//
// Serialized data goes through escaped_json because a literal "</"
// inside a script element ends that element early; "<\/" is the same JSON
// string value. The stylesheet and the two scripts are trusted assets and are
// inserted unchanged.
//
// Script order: the globals script (scanNonJapaneseText, scanLength,
// kanjiLookupEnabled and twoColumnLayout among them), selection.js, the
// language assignment, then the popup bundle. Every inline script carries the same
// nonce.

#include "popup_html.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QString>
#include <QUuid>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace niratan::dictionary {
namespace {

// Every occurrence of "</" would close the enclosing script element, so it is
// written as "<\/", which JSON decodes back to the same string.
std::string escaped_json(const QJsonDocument& document) {
    std::string json = document.toJson(QJsonDocument::Compact).toStdString();
    for (std::size_t position = json.find("</"); position != std::string::npos;
         position = json.find("</", position + 3)) {
        json.replace(position, 2, "<\\/");
    }
    return json;
}

// A JSON string literal for a value embedded next to other globals; the
// one-element array serialization is stripped of its brackets.
std::string json_string(const std::string& value) {
    const std::string quoted =
        escaped_json(QJsonDocument(QJsonArray{QString::fromStdString(value)}));
    return quoted.substr(1, quoted.size() - 2);
}

QJsonArray json_string_array(const std::vector<std::string>& values) {
    QJsonArray array;
    for (const std::string& value : values) {
        array.append(QString::fromStdString(value));
    }
    return array;
}

const char* js_bool(bool value) {
    return value ? "true" : "false";
}

const char* color_scheme(const PopupTheme& theme) {
    return theme.dark ? "dark" : "light";
}

// The view paints the background, so that a page reaching into the card's
// rounded corners leaves them clear.
std::string theme_css(const PopupTheme& theme) {
    std::string css =
        "html, body { --background-color: " + theme.background + "; --text-color: " + theme.text;
    if (!theme.accent.empty()) {
        css += "; --accent-color: " + theme.accent + "; --interface-accent: " + theme.accent;
    }
    css += "; color: var(--text-color); }";
    return css;
}

}  // namespace

std::string popup_theme_script(const PopupTheme& theme) {
    return std::string("{ const style = document.getElementById('popup-theme');\n") +
        "if (style) { style.textContent = '" + theme_css(theme) +
        "';\ndocument.documentElement.dataset.niratanColorScheme = '" + color_scheme(theme) +
        "';\nwindow.hoshiPopupThemeChanged?.(); } }\n";
}

std::string popup_shell_html(const QJsonArray& entries, const QJsonObject& dictionary_styles,
                             const PopupConfig& config, std::string_view css,
                             std::string_view selection_js, std::string_view js) {
    std::string html;
    html.reserve(css.size() + selection_js.size() + js.size() + 2048);

    html += "<!doctype html>\n<html lang=\"ja\" data-niratan-color-scheme=\"";
    html += color_scheme(config.theme);
    html += "\">\n<head>\n";
    html += "<meta charset=\"utf-8\" />\n";
    // Imported structured content can create DOM nodes, but only the shell's
    // scripts may run in the document that owns the native web channel.
    const auto nonce = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    html += "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
            "script-src 'nonce-" +
        nonce +
        "'; style-src 'unsafe-inline'; img-src dict: data:; "
        "media-src dict:; connect-src audio:; base-uri 'none'; form-action 'none'\">\n";
    html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0, "
            "maximum-scale=1.0, user-scalable=no\" />\n";
    html += "<title>Dictionary Lookup</title>\n";
    html += "<style>";
    html += css;
    html += "</style>\n";
    html += "<style id=\"popup-theme\">" + theme_css(config.theme) + "</style>\n";
    html += "</head>\n<body>\n";
    html += "<div id=\"popup-viewport\">\n";
    html += "<div id=\"popup-error\" style=\"display:none;\"></div>\n";
    html += "<div id=\"entries-container\">";
    // The query heading and its divider are the first children of the entries
    // container. The popup fills the heading text from
    // window.dictionaryQuerySource.
    if (config.display.query_source) {
        const std::string size = std::to_string(config.display.search_text_size);
        html += "<div id=\"dictionary-query-source\" class=\"dictionary-query-source\" "
                "style=\"font-size: " +
            size + "px; min-height: calc(" + size + "px * 1.4);\"></div>";
        html += "<hr class=\"dictionary-query-source-divider\">";
    }
    html += "</div>\n";
    html += "<div class=\"overlay\">";
    html += "<div class=\"overlay-close\">x</div>";
    html += "<div class=\"overlay-content\"></div></div>\n";
    html += "</div>\n";
    html += "<script nonce=\"" + nonce + "\">\n";

    html += "window.lookupEntries = ";
    html += escaped_json(QJsonDocument(entries));
    html += ";\nwindow.entryCount = ";
    html += std::to_string(entries.size());
    html += ";\nwindow.dictionaryStyles = ";
    html += escaped_json(QJsonDocument(dictionary_styles));
    html += ";\n";

    const PopupDisplaySettings& display = config.display;
    // Collapsed titles only reach Custom mode; excluded titles reach every
    // mode.
    html += "window.collapsedDictionaries = ";
    html += escaped_json(QJsonDocument(json_string_array(display.collapsed_dictionaries)));
    html += ";\nwindow.excludedDictionaries = ";
    html += escaped_json(QJsonDocument(json_string_array(display.excluded_dictionaries)));
    html += ";\n";

    html += "window.compactGlossaries = ";
    html += js_bool(display.compact_glossaries);
    html += ";\nwindow.compactPitchAccents = ";
    html += js_bool(display.compact_pitch_accents);
    html += ";\nwindow.harmonicFrequency = ";
    html += js_bool(display.harmonic_frequency);
    html += ";\nwindow.deduplicatePitchAccents = ";
    html += js_bool(display.deduplicate_pitch_accents);
    html += ";\nwindow.twoColumnLayout = ";
    html += js_bool(display.two_column_layout);
    html += ";\nwindow.expandFirstDictionary = ";
    html += js_bool(display.expand_first_dictionary);
    html += ";\nwindow.collapseMode = ";
    html += json_string(display.collapse_mode);
    html += ";\nwindow.showExpressionTags = ";
    html += js_bool(display.show_expression_tags);
    html += ";\nwindow.contentLanguageId = ";
    html += json_string(display.content_language_id);
    html += ";\nwindow.maxResults = ";
    html += std::to_string(display.max_results);
    html += ";\nwindow.scanLength = ";
    html += std::to_string(display.scan_length);
    html += ";\nwindow.scanNonJapaneseText = ";
    html += js_bool(display.scan_non_japanese_text);
    html += ";\nwindow.kanjiLookupEnabled = ";
    html += js_bool(display.kanji_lookup_enabled);
    html += ";\n";
    // Only the dictionary page passes a query source, so the reader and video
    // documents keep no assignment.
    if (display.query_source) {
        html += "window.dictionaryQuerySource = ";
        html += json_string(*display.query_source);
        html += ";\n";
    }

    html += "window.audioSources = ";
    html += escaped_json(QJsonDocument(json_string_array(config.audio.sources)));
    html += ";\nwindow.audioSourceNames = ";
    html += escaped_json(QJsonDocument(json_string_array(config.audio.source_names)));
    html += ";\nwindow.preferredRecording = ";
    if (const auto& preferred = config.audio.preferred_recording) {
        html += escaped_json(QJsonDocument(
            QJsonObject{{QStringLiteral("source"), QString::fromStdString(preferred->source)},
                        {QStringLiteral("kind"), QString::fromStdString(preferred->kind)}}));
    } else {
        html += "null";
    }
    html += ";\nwindow.audioEnableAutoplay = ";
    html += js_bool(config.audio.autoplay);
    html += ";\nwindow.audioPlaybackMode = ";
    html += json_string(config.audio.playback_mode);
    html += ";\nwindow.customCSS = ";
    html += json_string(display.custom_css);
    html += ";\nwindow.swipeThreshold = ";
    html += std::to_string(display.swipe_threshold);
    html += ";\n";

    const PopupMiningSettings& mining = config.mining;
    html += "window.needsAudio = ";
    html += js_bool(mining.needs_audio);
    html += ";\nwindow.allowDupes = ";
    html += js_bool(mining.allow_dupes);
    html += ";\nwindow.useAnkiConnect = ";
    html += js_bool(mining.use_anki_connect);
    html += ";\nwindow.embedMedia = ";
    html += js_bool(mining.embed_media);
    html += ";\nwindow.compactGlossariesAnki = ";
    html += js_bool(mining.compact_glossaries);
    html += ";\n";

    // selection.js defines window.hoshiSelection; the assignment that follows
    // gives the document the active profile's language before the popup runs.
    html += "</script>\n<script nonce=\"" + nonce + "\">";
    html += selection_js;
    html += "</script>\n<script nonce=\"" + nonce + "\">window.hoshiSelection.language = '";
    html += display.content_language_id;
    html += "';</script>\n<script nonce=\"" + nonce + "\">";
    html += js;
    html += "</script>\n</body>\n</html>";

    return html;
}

}  // namespace niratan::dictionary
