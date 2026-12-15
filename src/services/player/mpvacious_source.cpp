// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/player/mpvacious_source.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace niratan::player::mpvacious {
namespace {

// Lua's character classes in the C locale: ASCII only.
bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_alnum(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// gsub(literal, "") for a pattern with no magic characters: a left-to-right
// scan that never looks at its own output.
std::string remove_all(std::string_view text, std::string_view needle) {
    std::string out;
    out.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
        if (text.substr(pos, needle.size()) == needle) {
            pos += needle.size();
        } else {
            out.push_back(text[pos]);
            ++pos;
        }
    }
    return out;
}

std::string replace_all(std::string_view text, std::string_view needle,
                        std::string_view replacement) {
    std::string out;
    out.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
        if (text.substr(pos, needle.size()) == needle) {
            out.append(replacement);
            pos += needle.size();
        } else {
            out.push_back(text[pos]);
            ++pos;
        }
    }
    return out;
}

std::string_view trim_if(std::string_view text, const std::function<bool(char)>& drop) {
    while (!text.empty() && drop(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && drop(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

// One get_episode_number pattern on the reversed name: an optional anchor or
// single-class prefix, the (%d?%d?%d) capture, then single-class items, each
// optional (greedy, as Lua's "?") or required.
using CharClass = bool (*)(char);

// A class, or the exact byte when the class is null.
struct Item {
    CharClass matches = nullptr;
    char exact = 0;
    bool optional = false;

    bool accepts(char c) const { return matches ? matches(c) : c == exact; }
};

struct EpisodePattern {
    bool anchored = false;
    CharClass prefix = nullptr;
    std::vector<Item> suffix;
};

bool is_space_or_underscore(char c) {
    return is_space(c) || c == '_';
}
bool is_p(char c) {
    return c == 'p' || c == 'P';
}
bool is_e(char c) {
    return c == 'e' || c == 'E';
}
bool is_close_paren(char c) {
    return c == ')';
}
bool is_open_paren(char c) {
    return c == '(';
}
bool is_close_bracket(char c) {
    return c == ']';
}
bool is_open_bracket(char c) {
    return c == '[';
}
bool is_underscore(char c) {
    return c == '_';
}

std::vector<Item> literal(std::string_view text) {
    std::vector<Item> items;
    for (const char c : text) {
        items.push_back({nullptr, c, false});
    }
    return items;
}

const std::vector<EpisodePattern>& episode_patterns() {
    static const std::vector<EpisodePattern> patterns = {
        // "[%s_](%d?%d?%d)[pP]?[eE]"
        {false, is_space_or_underscore, {{is_p, 0, true}, {is_e, 0, false}}},
        // "^(%d?%d?%d)[pP]?[eE]"
        {true, nullptr, {{is_p, 0, true}, {is_e, 0, false}}},
        // "%)(%d?%d?%d)%("
        {false, is_close_paren, {{is_open_paren, 0, false}}},
        // "%](%d?%d?%d)%["
        {false, is_close_bracket, {{is_open_bracket, 0, false}}},
        // "%s(%d?%d?%d)%s"
        {false, is_space, {{is_space, 0, false}}},
        // "_(%d?%d?%d)_"
        {false, is_underscore, {{is_underscore, 0, false}}},
        // "^(%d?%d?%d)[%s_]"
        {true, nullptr, {{is_space_or_underscore, 0, false}}},
        // "(%d?%d?%d)%-edosipE"
        {false, nullptr, literal("-edosipE")},
    };
    return patterns;
}

// The end of a match of items[index...] starting at pos, trying an optional
// item taken before skipped.
std::optional<std::size_t> match_items(std::string_view text, std::size_t pos,
                                       const std::vector<Item>& items, std::size_t index) {
    if (index == items.size()) {
        return pos;
    }
    const Item& item = items[index];
    if (pos < text.size() && item.accepts(text[pos])) {
        if (const auto end = match_items(text, pos + 1, items, index + 1)) {
            return end;
        }
    }
    if (item.optional) {
        return match_items(text, pos, items, index + 1);
    }
    return std::nullopt;
}

struct Match {
    std::size_t end = 0;
    std::size_t digits_start = 0;
    std::size_t digits_length = 0;
};

// %d?%d?%d is greedy: from the longest available run of at most three
// digits down to one.
std::optional<Match> match_at(std::string_view text, std::size_t start,
                              const EpisodePattern& pattern) {
    std::size_t pos = start;
    if (pattern.prefix) {
        if (pos >= text.size() || !pattern.prefix(text[pos])) {
            return std::nullopt;
        }
        ++pos;
    }
    std::size_t available = 0;
    while (available < 3 && pos + available < text.size() && is_digit(text[pos + available])) {
        ++available;
    }
    for (std::size_t length = available; length >= 1; --length) {
        if (const auto end = match_items(text, pos + length, pattern.suffix, 0)) {
            return Match{*end, pos, length};
        }
    }
    return std::nullopt;
}

}  // namespace

std::string remove_extension(std::string_view name) {
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot + 1 == name.size()) {
        return std::string(name);
    }
    const auto suffix = name.substr(dot + 1);
    if (!std::ranges::all_of(suffix, is_alnum)) {
        return std::string(name);
    }
    return std::string(name.substr(0, dot));
}

std::string remove_common_resolutions(std::string_view name) {
    std::string text(name);
    for (const std::string_view needle : {"2160p", "1080p", "720p", "576p", "480p", "()", "[]"}) {
        text = remove_all(text, needle);
    }
    return text;
}

std::optional<Episode> episode_number(std::string_view name) {
    const std::string reversed(name.rbegin(), name.rend());
    for (const auto& pattern : episode_patterns()) {
        const std::size_t last_start = pattern.anchored ? 0 : reversed.size();
        for (std::size_t start = 0; start <= last_start; ++start) {
            const auto match = match_at(reversed, start, pattern);
            if (!match) {
                continue;
            }
            const auto digits =
                std::string_view(reversed).substr(match->digits_start, match->digits_length);
            return Episode{name.size() - match->end, std::string(digits.rbegin(), digits.rend())};
        }
    }
    return std::nullopt;
}

std::string remove_text_in_brackets(std::string_view name) {
    // %b[]: a "[" with no balancing "]" is kept and the scan moves on by one.
    std::string balanced;
    balanced.reserve(name.size());
    std::size_t pos = 0;
    while (pos < name.size()) {
        if (name[pos] == '[') {
            int depth = 0;
            std::size_t end = pos;
            for (; end < name.size(); ++end) {
                if (name[end] == '[') {
                    ++depth;
                } else if (name[end] == ']' && --depth == 0) {
                    break;
                }
            }
            if (end < name.size()) {
                pos = end + 1;
                continue;
            }
        }
        balanced.push_back(name[pos]);
        ++pos;
    }

    // "【.-】": the shortest full-width pair, compared byte by byte.
    static constexpr std::string_view open = "\xE3\x80\x90";
    static constexpr std::string_view close = "\xE3\x80\x91";
    const std::string_view text(balanced);
    std::string out;
    out.reserve(text.size());
    pos = 0;
    while (pos < text.size()) {
        if (text.substr(pos, open.size()) == open) {
            const auto end = text.find(close, pos + open.size());
            if (end != std::string_view::npos) {
                pos = end + close.size();
                continue;
            }
        }
        out.push_back(text[pos]);
        ++pos;
    }
    return out;
}

std::string tidy(std::string_view name) {
    std::string text(trim_if(name, is_space));
    text = replace_all(text, " ", "_");
    text = replace_all(text, "_-_", "_");
    return std::string(trim_if(text, [](char c) { return c == '-' || c == '_'; }));
}

Tag tag_format(std::string_view file_name) {
    std::string name = remove_common_resolutions(remove_extension(file_name));
    const auto episode = episode_number(name);
    if (episode) {
        name.resize(episode->keep);
    }
    name = remove_text_in_brackets(name);
    return Tag{tidy(name), episode ? episode->number : std::string()};
}

std::string title(std::string_view file_name) {
    std::string lua_title = tag_format(file_name).title;
    const bool has_word = std::ranges::any_of(
        lua_title, [](char c) { return is_alnum(c) || static_cast<unsigned char>(c) >= 0x80; });
    const std::string base = remove_extension(file_name);
    if (has_word || !base.starts_with('[')) {
        return lua_title;
    }
    // Owner decision D3: the first "[...]" group, from a "[" to the next "]",
    // whose content is not only digits (an empty group counts as digits).
    std::size_t pos = 0;
    while ((pos = base.find('[', pos)) != std::string::npos) {
        const auto end = base.find(']', pos + 1);
        if (end == std::string::npos) {
            break;
        }
        const std::string_view content = std::string_view(base).substr(pos + 1, end - pos - 1);
        if (!std::ranges::all_of(content, is_digit)) {
            std::string group = tidy(content);
            return group.empty() ? lua_title : group;
        }
        pos = end + 1;
    }
    return lua_title;
}

std::string time_text(std::optional<double> seconds) {
    if (!seconds || !std::isfinite(*seconds) || *seconds < 0) {
        return "empty";
    }
    // LuaJIT's number modulo: a - floor(a / b) * b.
    const auto mod = [](double a, double b) { return a - std::floor(a / b) * b; };
    const double s = *seconds;
    const auto hours = static_cast<long long>(std::floor(s / 3600));
    const auto minutes = static_cast<long long>(mod(std::floor(s / 60), 60));
    const auto whole_seconds = static_cast<long long>(std::floor(mod(s, 60)));
    const auto milliseconds = static_cast<long long>(std::floor(mod(s * 1000, 1000)));
    std::array<char, 64> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%02lldm%02llds%03lldms", minutes, whole_seconds,
                  milliseconds);
    std::string text(buffer.data());
    if (hours > 0) {
        text = std::to_string(hours) + "h" + text;
    }
    return text;
}

}  // namespace niratan::player::mpvacious

namespace niratan::player {

std::string mpvacious_source(std::string_view file_name, std::optional<double> seconds) {
    // "%n EP%d (%t)" with each value inserted literally, then trimmed.
    const std::string text = mpvacious::title(file_name) + " EP" +
        mpvacious::tag_format(file_name).episode + " (" + mpvacious::time_text(seconds) + ")";
    return std::string(mpvacious::trim_if(text, mpvacious::is_space));
}

}  // namespace niratan::player
