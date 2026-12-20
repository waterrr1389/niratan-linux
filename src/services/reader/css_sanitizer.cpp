// SPDX-License-Identifier: GPL-3.0-or-later

#include "css_sanitizer.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace niratan::reader {

namespace {

constexpr std::string_view kBodyLineHeight = "\nbody { line-height: 1.65; }\n";
constexpr std::array<std::string_view, 3> kWritingModeProperties{
    "writing-mode", "-webkit-writing-mode", "-epub-writing-mode"};

bool is_unicode_space(char32_t code_point) {
    return (code_point >= 0x09 && code_point <= 0x0D) || code_point == 0x20 || code_point == 0x85 ||
        code_point == 0xA0 || code_point == 0x1680 ||
        (code_point >= 0x2000 && code_point <= 0x200A) || code_point == 0x2028 ||
        code_point == 0x2029 || code_point == 0x202F || code_point == 0x205F ||
        code_point == 0x3000;
}

// The byte length of the whitespace scalar starting at position, or zero.
std::size_t space_at(std::string_view text, std::size_t position) {
    if (position >= text.size()) {
        return 0;
    }
    const auto byte = [&](std::size_t index) {
        return static_cast<unsigned char>(text[position + index]);
    };
    const unsigned char lead = byte(0);
    char32_t code_point = 0;
    std::size_t length = 0;
    if (lead < 0x80) {
        code_point = lead;
        length = 1;
    } else if ((lead & 0xE0) == 0xC0) {
        code_point = lead & 0x1F;
        length = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        code_point = lead & 0x0F;
        length = 3;
    } else {
        return 0;
    }
    if (position + length > text.size()) {
        return 0;
    }
    for (std::size_t index = 1; index < length; ++index) {
        if ((byte(index) & 0xC0) != 0x80) {
            return 0;
        }
        code_point = (code_point << 6) | (byte(index) & 0x3F);
    }
    return is_unicode_space(code_point) ? length : 0;
}

std::size_t skip_spaces(std::string_view text, std::size_t position) {
    while (const std::size_t length = space_at(text, position)) {
        position += length;
    }
    return position;
}

// trimmingCharacters(in: .whitespacesAndNewlines).
std::string_view trim(std::string_view text) {
    text.remove_prefix(skip_spaces(text, 0));
    std::size_t end = text.size();
    while (end > 0) {
        std::size_t start = end - 1;
        while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) {
            --start;
        }
        if (space_at(text, start) != end - start) {
            break;
        }
        end = start;
    }
    return text.substr(0, end);
}

// propertyName: the text before the first ":", trimmed and lowercased. Only
// ASCII is lowercased; every name it is compared with is ASCII.
std::string property_name(std::string_view declaration) {
    std::string name(trim(declaration.substr(0, declaration.find(':'))));
    for (char& character : name) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return name;
}

bool is_writing_mode(std::string_view name) {
    for (const std::string_view property : kWritingModeProperties) {
        if (name == property) {
            return true;
        }
    }
    return false;
}

std::size_t skip_digits(std::string_view text, std::size_t position) {
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        ++position;
    }
    return position;
}

// After optional whitespace, "{" must follow; the position of "{" or nullopt.
std::optional<std::size_t> open_brace_after(std::string_view text, std::size_t position) {
    position = skip_spaces(text, position);
    if (position < text.size() && text[position] == '{') {
        return position;
    }
    return std::nullopt;
}

// calibreRule's group 1 starting at a line start: the position of its "{",
// or nullopt when the selector does not match.
std::optional<std::size_t> match_selector(std::string_view text, std::size_t start) {
    const std::size_t dot = skip_spaces(text, start);
    if (dot >= text.size() || text[dot] != '.') {
        return std::nullopt;
    }
    const std::size_t name = dot + 1;
    const std::string_view rest = text.substr(name);
    if (rest.starts_with("calibre")) {
        if (const auto brace = open_brace_after(text, skip_digits(text, name + 7))) {
            return brace;
        }
    }
    if (rest.starts_with("body")) {
        if (const auto brace = open_brace_after(text, name + 4)) {
            return brace;
        }
    }
    if (rest.starts_with("c")) {
        if (const auto brace = open_brace_after(text, skip_digits(text, name + 1))) {
            return brace;
        }
    }
    if (rest.starts_with("p")) {
        const std::size_t digits_end = skip_digits(text, name + 1);
        if (digits_end > name + 1) {
            return open_brace_after(text, digits_end);
        }
    }
    return std::nullopt;
}

// sanitizeDeclaration; nullopt drops the declaration.
std::optional<std::string> sanitize_declaration(std::string_view declaration, bool strip_height) {
    const std::string name = property_name(declaration);
    if (is_writing_mode(name) || name == "line-height" || (name == "height" && strip_height)) {
        return std::nullopt;
    }
    if (name == "text-indent") {
        const std::size_t colon = declaration.find(':');
        const std::string_view value = colon == std::string_view::npos
            ? std::string_view()
            : trim(declaration.substr(colon + 1));
        return value.starts_with('-') ? std::string(declaration) : std::string(" text-indent: 0");
    }
    return std::string(declaration);
}

// The rule body split on ";" keeping empty pieces, cleaned and rejoined.
std::string sanitize_body(std::string_view body, bool* stripped_line_height) {
    std::vector<std::string_view> declarations;
    std::size_t start = 0;
    while (true) {
        const std::size_t semicolon = body.find(';', start);
        declarations.push_back(body.substr(start, semicolon - start));
        if (semicolon == std::string_view::npos) {
            break;
        }
        start = semicolon + 1;
    }
    bool strip_height = false;
    for (const std::string_view declaration : declarations) {
        const std::string name = property_name(declaration);
        if (name == "line-height") {
            *stripped_line_height = true;
        }
        if (is_writing_mode(name)) {
            strip_height = true;
        }
    }
    std::string cleaned;
    bool first = true;
    for (const std::string_view declaration : declarations) {
        if (auto kept = sanitize_declaration(declaration, strip_height)) {
            if (!first) {
                cleaned += ';';
            }
            cleaned += *kept;
            first = false;
        }
    }
    return cleaned;
}

// Double(String): a decimal number taking the whole text. A leading "+" is
// accepted as Swift does; hexadecimal floats are not, which stylesheets do
// not use.
std::optional<double> parse_double(std::string_view text) {
    if (text.starts_with('+') && text.size() > 1 && text[1] != '-' && text[1] != '+') {
        text.remove_prefix(1);
    }
    double value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

// Swift's Double description: the shortest round-trip digits, with ".0" on
// integral values and exponent form below 1e-4 or from 1e16.
std::string double_description(double value) {
    if (std::isnan(value)) {
        return "nan";
    }
    if (std::isinf(value)) {
        return value < 0 ? "-inf" : "inf";
    }
    std::array<char, 64> buffer{};
    const double magnitude = std::fabs(value);
    const bool exponent = magnitude >= 1e16 || (magnitude != 0 && magnitude < 1e-4);
    const auto result =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                      exponent ? std::chars_format::scientific : std::chars_format::fixed);
    std::string text(buffer.data(), result.ptr);
    if (!exponent && text.find('.') == std::string::npos) {
        text += ".0";
    }
    return text;
}

// contentLimit: the max size declaration a percentage box needs, or nullopt.
std::optional<std::string> content_limit(std::string_view body) {
    if (body.find("--hoshi-content-") != std::string_view::npos) {
        return std::nullopt;
    }
    std::vector<std::string_view> declarations;
    std::size_t start = 0;
    while (start <= body.size()) {
        const std::size_t semicolon = std::min(body.find(';', start), body.size());
        if (semicolon > start) {
            declarations.push_back(body.substr(start, semicolon - start));
        }
        start = semicolon + 1;
    }
    const auto value = [&](const auto& matches) -> std::optional<std::string> {
        for (const std::string_view declaration : declarations) {
            if (!matches(property_name(declaration))) {
                continue;
            }
            const std::size_t colon = declaration.find(':');
            std::string text(colon == std::string_view::npos ? std::string_view()
                                                             : trim(declaration.substr(colon + 1)));
            for (char& character : text) {
                if (character >= 'A' && character <= 'Z') {
                    character = static_cast<char>(character - 'A' + 'a');
                }
            }
            return text;
        }
        return std::nullopt;
    };
    const std::optional<std::string> writing_mode =
        value([](std::string_view name) { return is_writing_mode(name); });
    if (!writing_mode ||
        !(writing_mode->starts_with("horizontal") || writing_mode->starts_with("vertical"))) {
        return std::nullopt;
    }
    const std::string size = writing_mode->starts_with("horizontal") ? "width" : "height";
    const std::optional<std::string> length =
        value([&](std::string_view name) { return name == size; });
    if (!length || !length->ends_with('%')) {
        return std::nullopt;
    }
    const std::optional<double> percent =
        parse_double(trim(std::string_view(*length).substr(0, length->size() - 1)));
    if (!percent) {
        return std::nullopt;
    }
    return "max-" + size + ":calc(var(--hoshi-content-" + size + ") * " +
        double_description(*percent / 100) + ")";
}

// The limited pass over ruleBody, /\{([^{}]*)\}/.
std::string limit_rule_bodies(std::string_view css) {
    std::string result;
    std::size_t copied = 0;
    std::size_t open = css.find('{');
    while (open != std::string_view::npos) {
        const std::size_t next = css.find_first_of("{}", open + 1);
        if (next == std::string_view::npos) {
            break;
        }
        if (css[next] == '{') {
            open = next;
            continue;
        }
        const std::string_view body = css.substr(open + 1, next - open - 1);
        if (const auto limit = content_limit(body)) {
            result.append(css.substr(copied, open - copied));
            result += '{';
            result.append(body);
            result += ';';
            result += *limit;
            result += '}';
            copied = next + 1;
        }
        open = css.find('{', next + 1);
    }
    result.append(css.substr(copied));
    return result;
}

}  // namespace

std::string sanitize_css(std::string_view css) {
    std::string result;
    bool stripped_line_height = false;
    std::size_t copied = 0;
    std::size_t line_start = 0;
    while (line_start <= css.size()) {
        std::optional<std::size_t> close;
        const std::optional<std::size_t> brace = match_selector(css, line_start);
        if (brace) {
            close = css.find('}', *brace + 1);
        }
        std::size_t next = line_start;
        if (close && *close != std::string_view::npos) {
            result.append(css.substr(copied, *brace - copied));
            result += '{';
            result +=
                sanitize_body(css.substr(*brace + 1, *close - *brace - 1), &stripped_line_height);
            result += '}';
            copied = *close + 1;
            next = copied;
        }
        const std::size_t newline = css.find('\n', next);
        if (newline == std::string_view::npos) {
            break;
        }
        line_start = newline + 1;
    }
    result.append(css.substr(copied));
    result = limit_rule_bodies(result);
    if (stripped_line_height) {
        result += kBodyLineHeight;
    }
    return result;
}

}  // namespace niratan::reader
