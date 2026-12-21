// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader appearance settings stored per profile in reader_settings.json.
//
// Optional properties stay optional: a document written by an older build may
// omit them. The codec requires the non-optional keys and accepts a missing
// optional key as empty.
//
// Colours are "#RRGGBBAA" strings and pass through unvalidated. The defaults
// fill some optional properties explicitly, so an empty optional means the key
// was absent from a stored document, not that the default is empty.
//
// Linux also stores the popup preferences here. Missing or invalid values use
// their defaults; numeric values are bounded by the popup appearance controls
// without rounding to slider increments.

#pragma once

#include <QJsonDocument>

#include <optional>
#include <string>

namespace niratan::profiles {

struct ReaderProfileSettings {
    std::string theme = "System";
    std::string ui_theme = "System";
    // Kept so stored documents stay readable by older builds; nothing uses
    // these two.
    bool system_light_sepia = false;
    bool sepia_invert_in_dark = false;
    std::string custom_background_color = "#FFFFFFFF";
    std::string custom_text_color = "#000000FF";
    std::string custom_info_color = "#999999FF";
    bool vertical_writing = true;
    std::string selected_font = "Hiragino Mincho ProN";
    int font_size = 22;
    bool hide_furigana = false;
    std::optional<std::string> furigana_mode;
    bool continuous_mode = false;
    // Linux stores the wheel page turn preference with reader appearance.
    bool wheel_page_turn = true;
    // In milliseconds (0–250).
    int desktop_lookup_hover_delay_ms = 45;
    bool popup_action_bar = false;
    bool popup_disable_transparency = false;
    bool popup_full_width = false;
    int popup_height = 250;
    double popup_scale = 1.0;
    bool popup_swipe_to_dismiss = false;
    int popup_swipe_threshold = 40;
    int popup_width = 320;
    std::optional<bool> two_column_horizontal_pages;
    std::optional<bool> paragraph_mode;
    std::optional<bool> text_animation;
    std::optional<int> text_speed;
    int horizontal_padding = 5;
    int vertical_padding = 0;
    bool avoid_page_break = false;
    bool justify_text = false;
    bool blur_images = false;
    bool layout_advanced = false;
    double line_height = 1.65;
    double character_spacing = 0.0;
    double paragraph_spacing = 0.0;
    bool show_title = true;
    bool show_characters = true;
    std::optional<bool> show_progress;
    std::optional<bool> show_chapter_progress;
    std::optional<std::string> progress_count;
    bool show_percentage = true;
    bool show_progress_top = true;
    bool show_statistics_toggle = false;
    bool show_reading_speed = false;
    bool show_reading_time = false;
    bool show_sasayaki_toggle = false;

    bool operator==(const ReaderProfileSettings&) const = default;
};

// What the store writes when a profile has no reader_settings.json yet.
ReaderProfileSettings default_reader_settings();

// nullopt when a required key is missing or wrongly typed, or when the
// document is not an object. Missing optional keys stay empty.
std::optional<ReaderProfileSettings> reader_settings_from_json(const QJsonDocument& document);

QJsonDocument reader_settings_to_json(const ReaderProfileSettings& settings);

}  // namespace niratan::profiles
