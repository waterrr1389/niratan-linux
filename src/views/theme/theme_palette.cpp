// SPDX-License-Identifier: GPL-3.0-or-later

#include "theme_palette.h"

namespace niratan::ui {
namespace {

QColor qcolor(const color::Rgba& value) {
    return QColor(value.red, value.green, value.blue, value.alpha);
}

}  // namespace

ThemePalette::ThemePalette(const color::InterfacePalette& colors)
    : window(qcolor(colors.window)), sidebar(qcolor(colors.sidebar)), column(qcolor(colors.column)),
      card(qcolor(colors.card)), inspector(qcolor(colors.inspector)), popup(qcolor(colors.popup)),
      control(qcolor(colors.control)), toolbar(qcolor(colors.toolbar)),
      segment(qcolor(colors.segment)), track(qcolor(colors.track)), text(qcolor(colors.text)),
      text_secondary(qcolor(colors.text_secondary)), line(qcolor(colors.line)),
      accent(qcolor(colors.accent)), on_accent(qcolor(colors.on_accent)),
      selection(qcolor(colors.selection)), on_selection(qcolor(colors.on_selection)),
      tinted_selection(qcolor(colors.tinted_selection)) {}

}  // namespace niratan::ui
