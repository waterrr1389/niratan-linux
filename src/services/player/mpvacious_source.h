// SPDX-License-Identifier: GPL-3.0-or-later
//
// The text a video card's {document-title} carries: the mpvacious MiscInfo
// "%n EP%d (%t)", so video cards group with cards made in mpv. Book cards and
// {video-file-name} use their own text.
//
// Follows the mpvacious fork subs2srs (b926c18):
// anki/note_exporter.lua (substitute_fmt, its tag_format,
// substitute_filename, substitute_episode_number, substitute_time_pos) and
// helpers.lua (remove_extension, remove_common_resolutions,
// get_episode_number, remove_text_in_brackets,
// remove_leading_trailing_spaces, remove_leading_trailing_dashes,
// human_readable_time), with these subs2srs.conf options fixed:
// miscinfo_format=%n EP%d (%t), tag_del_episode_num=yes,
// tag_del_after_episode_num=yes, tag_nuke_brackets=yes,
// tag_nuke_parentheses=no, tag_filename_lowercase=no. mpv runs it under
// LuaJIT (Lua 5.1 semantics).
//
// Everything works on UTF-8 bytes the way Lua patterns do: %s is ASCII
// whitespace (space, \t, \n, \v, \f, \r), %d ASCII digits, %w ASCII letters
// and digits; non-ASCII bytes match none of them, so U+3000 is never trimmed.
//
// tag_format(file_name) takes mpv's `filename` property (the name with its
// extension) and applies, in order:
//   1. remove_extension: drop a final "." followed by one or more %w.
//   2. remove_common_resolutions: drop every "2160p", "1080p", "720p", "576p"
//      and "480p" (lowercase only, in that order), then every "()", then
//      every "[]".
//   3. episode_number: search the reversed name with the patterns below, in
//      order; the first pattern that matches anywhere wins, at its leftmost
//      match in the reversed name (that is, nearest the end of the name).
//        [%s_](%d?%d?%d)[pP]?[eE]   "S01E01 [94Z295D1]"
//        ^(%d?%d?%d)[pP]?[eE]       "S01E01" at the end
//        %)(%d?%d?%d)%(             "(12)"
//        %](%d?%d?%d)%[             "[01]"
//        %s(%d?%d?%d)%s             " 124 "
//        _(%d?%d?%d)_               "_04_"
//        ^(%d?%d?%d)[%s_]           " 124" at the end
//        (%d?%d?%d)%-edosipE        "Episode-165"
//      The number keeps its leading zeros. `keep` is Lua's s, the byte count
//      before the match, so the name is cut to its first `keep` bytes
//      (tag_del_after_episode_num drops the number and everything after).
//   4. remove_text_in_brackets: drop every balanced %b[] group, then every
//      shortest "【...】".
//   5. tidy: trim %s at both ends, " " to "_", each non-overlapping "_-_" to
//      "_", then trim "-" and "_" at both ends.
// The episode is "" when no pattern matched.
//
// title (a bracket fallback not in mpvacious): when the tag_format title has no
// ASCII letter or digit and no non-ASCII byte (it is empty or only
// punctuation), and the file name without its extension starts with "[",
// the title is the content of the first "[...]" group (from a "[" to the next
// "]") whose content is not only ASCII digits, run through tidy. An empty
// group "[]" is skipped like an all-digit one. When there is no such group, or
// the first such group tidies to "", the tag_format title stands, even when
// empty.
//
// time_text is human_readable_time: "%02dm%02ds%03dms" of floor(s / 60) %
// 60, floor(s % 60) and floor((s * 1000) % 1000), prefixed "<h>h" when
// floor(s / 3600) > 0; "empty" for a missing or negative time. The caller
// passes the mined cue's start, the closest deterministic value to mpv's
// time-pos.
//
// mpvacious_source replaces %n with the title, %d with the episode and %t with the time
// text in "%n EP%d (%t)" and trims %s at both ends, so a name without an
// episode reads "Title EP (06m35s478ms)" and an empty title "EP01 (...)".
//
// Recorded differences:
//   - Lua's gsub reads "%" in a replacement string as an escape: a "%" in
//     the title is dropped and the next byte kept ("100%_Pure" becomes
//     "100_Pure"), "%0"/"%1" insert the matched "%n", other digits raise an
//     error. Here the title is inserted literally; such names are rare.
//   - A non-finite time, which mpv never reports for time-pos, gives "empty".

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace niratan::player::mpvacious {

std::string remove_extension(std::string_view name);
std::string remove_common_resolutions(std::string_view name);

struct Episode {
    // Lua's s: the number of leading bytes kept when cutting at the episode.
    std::size_t keep = 0;
    std::string number;

    bool operator==(const Episode&) const = default;
};

std::optional<Episode> episode_number(std::string_view name);

std::string remove_text_in_brackets(std::string_view name);

// tag_format's tail: trim, spaces to "_", "_-_" to "_", dash trim.
std::string tidy(std::string_view name);

struct Tag {
    std::string title;
    std::string episode;

    bool operator==(const Tag&) const = default;
};

// tag_format exactly as Lua computes it, without the bracket fallback.
Tag tag_format(std::string_view file_name);

// tag_format's title with the bracket fallback.
std::string title(std::string_view file_name);

std::string time_text(std::optional<double> seconds);

}  // namespace niratan::player::mpvacious

namespace niratan::player {

// "%n EP%d (%t)" for mpv's filename and the playback time in seconds.
std::string mpvacious_source(std::string_view file_name, std::optional<double> seconds);

// The same for a card about no moment of the video: "%n EP%d", or "%n" without
// an episode.
std::string mpvacious_source(std::string_view file_name);

}  // namespace niratan::player
