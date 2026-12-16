// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader's appearance: which overlays and toggles show, the lookup popup's
// size and style, the interface theme, the page palette (light, dark and the
// profile's custom colours), vertical writing, font size and page padding.
// Moved as they were from reader_view_model.cpp.

#include "reader_view_model_state.h"

#include <algorithm>
#include <string>

#include "services/reader/theme.h"

namespace niratan::viewmodels {
namespace {

QColor qcolor_from_css(const std::string& css) {
    QString color = QString::fromStdString(css);
    if (color.size() == 9) {
        color = QLatin1Char('#') + color.right(2) + color.mid(1, 6);
    }
    return QColor::fromString(color);
}

}  // namespace

bool ReaderViewModel::show_title() const {
    return state_->settings.show_title;
}
bool ReaderViewModel::show_progress() const {
    return state_->settings.show_progress.value_or(true);
}
bool ReaderViewModel::show_percentage() const {
    return state_->settings.show_percentage;
}
bool ReaderViewModel::show_progress_top() const {
    return state_->settings.show_progress_top;
}
bool ReaderViewModel::show_chapter_progress() const {
    return state_->settings.show_chapter_progress.value_or(false);
}
bool ReaderViewModel::show_reading_speed() const {
    return state_->settings.show_reading_speed;
}
bool ReaderViewModel::show_reading_time() const {
    return state_->settings.show_reading_time;
}
bool ReaderViewModel::show_sasayaki_toggle() const {
    return state_->settings.show_sasayaki_toggle;
}
bool ReaderViewModel::show_statistics_toggle() const {
    return state_->settings.show_statistics_toggle;
}
bool ReaderViewModel::popup_action_bar() const {
    return state_->settings.popup_action_bar;
}
bool ReaderViewModel::popup_disable_transparency() const {
    return state_->settings.popup_disable_transparency;
}
bool ReaderViewModel::popup_full_width() const {
    return state_->settings.popup_full_width;
}
int ReaderViewModel::popup_height() const {
    return state_->settings.popup_height;
}
double ReaderViewModel::popup_scale() const {
    return state_->settings.popup_scale;
}
int ReaderViewModel::popup_width() const {
    return state_->settings.popup_width;
}
QString ReaderViewModel::interface_theme() const {
    const auto& settings = state_->settings;
    const std::string& scheme = settings.theme == "Custom" ? settings.ui_theme : settings.theme;
    if (scheme == "Light" || scheme == "Dark") {
        return QString::fromStdString(scheme);
    }
    return QStringLiteral("System");
}

bool ReaderViewModel::dark() const {
    return state_->dark;
}

void ReaderViewModel::setDark(bool dark) {
    if (state_->system_dark == dark) {
        return;
    }
    state_->system_dark = dark;
    update_palette();
    reload_document();
}

void ReaderViewModel::setReaderColors(const QString& background, const QString& text) {
    state_->background = reader::profile_color(background.toStdString());
    state_->text = reader::profile_color(text.toStdString());
    emit paletteChanged();
    reload_document();
}

QColor ReaderViewModel::page_background() const {
    return qcolor_from_css(state_->background);
}

QColor ReaderViewModel::info_color() const {
    return qcolor_from_css(state_->info_color);
}
bool ReaderViewModel::uses_custom_info_color() const {
    return state_->settings.theme == "Custom";
}

void ReaderViewModel::update_palette() {
    const auto& settings = state_->settings;
    reader::ThemeInput input;
    input.theme = reader::theme_from_id(settings.theme);
    input.ui_theme = reader::theme_from_id(settings.ui_theme);
    input.system_dark = state_->system_dark;
    input.system_light_sepia = settings.system_light_sepia;
    input.custom_background = reader::profile_color(settings.custom_background_color);
    input.custom_text = reader::profile_color(settings.custom_text_color);
    const auto palette = reader::resolve_theme(input);
    state_->dark = palette.dark;
    state_->background = palette.background;
    state_->text = palette.text && !palette.text->empty()
        ? *palette.text
        : reader::default_reader_text(palette.dark);
    state_->info_color = input.theme == reader::Theme::custom
        ? reader::profile_color(settings.custom_info_color)
        : state_->text;
    emit paletteChanged();
}

bool ReaderViewModel::vertical_writing() const {
    return state_->settings.vertical_writing;
}

void ReaderViewModel::setVerticalWriting(bool vertical) {
    if (state_->settings.vertical_writing == vertical) {
        return;
    }
    state_->settings.vertical_writing = vertical;
    emit settingsChanged();
    reload_document(true);
}

int ReaderViewModel::font_size() const {
    return state_->settings.font_size;
}

void ReaderViewModel::setFontSize(int size) {
    const int clamped = std::clamp(size, 16, 40);
    if (state_->settings.font_size == clamped) {
        return;
    }
    state_->settings.font_size = clamped;
    emit settingsChanged();
    reload_document(true);
}

int ReaderViewModel::horizontal_padding() const {
    return state_->settings.horizontal_padding;
}

void ReaderViewModel::setHorizontalPadding(int padding) {
    const int clamped = std::clamp(padding, 0, 80);
    if (state_->settings.horizontal_padding == clamped) {
        return;
    }
    state_->settings.horizontal_padding = clamped;
    emit settingsChanged();
    reload_document(true);
}

int ReaderViewModel::vertical_padding() const {
    return state_->settings.vertical_padding;
}

void ReaderViewModel::setVerticalPadding(int padding) {
    const int clamped = std::clamp(padding, 0, 50);
    if (state_->settings.vertical_padding == clamped) {
        return;
    }
    state_->settings.vertical_padding = clamped;
    emit settingsChanged();
    reload_document(true);
}

}  // namespace niratan::viewmodels
