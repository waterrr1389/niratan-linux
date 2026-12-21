// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Interface Color accessors of SettingsViewModel.

#include "settings_view_model.h"

#include <string>
#include <string_view>

#include "interface_colors.h"

namespace niratan::viewmodels {
namespace {

QString text(std::string_view id) {
    return QString::fromUtf8(id.data(), qsizetype(id.size()));
}

}  // namespace

QString SettingsViewModel::interfaceColorSource() const {
    return text(
        settings::interface_color_source_id(InterfaceColors::shared().preferences().source));
}

void SettingsViewModel::setInterfaceColorSource(const QString& value) {
    auto preferences = InterfaceColors::shared().preferences();
    preferences.source = settings::interface_color_source_from_id(value.toStdString());
    if (text(settings::interface_color_source_id(preferences.source)) == value) {
        report_statistics_save(InterfaceColors::shared().save(preferences));
    }
}

QString SettingsViewModel::interfaceColorStyle() const {
    return text(settings::palette_style_id(InterfaceColors::shared().preferences().style));
}

void SettingsViewModel::setInterfaceColorStyle(const QString& value) {
    auto preferences = InterfaceColors::shared().preferences();
    preferences.style = settings::palette_style_from_id(value.toStdString());
    if (text(settings::palette_style_id(preferences.style)) == value) {
        report_statistics_save(InterfaceColors::shared().save(preferences));
    }
}

QColor SettingsViewModel::interfaceColorSeed() const {
    const color::Rgba seed = InterfaceColors::shared().preferences().custom_seed;
    return QColor(seed.red, seed.green, seed.blue);
}

void SettingsViewModel::setInterfaceColorSeed(const QColor& value) {
    if (!value.isValid()) {
        return;
    }
    auto preferences = InterfaceColors::shared().preferences();
    preferences.custom_seed = {value.red(), value.green(), value.blue()};
    report_statistics_save(InterfaceColors::shared().save(preferences));
}

}  // namespace niratan::viewmodels
