// SPDX-License-Identifier: GPL-3.0-or-later

#include "main_window_memory.h"

#include <QScreen>

#include "services/settings/global_settings.h"

namespace niratan::ui {

QSize MainWindowMemory::size(QWindow* window, const QSize& standard, const QSize& minimum) const {
    const auto state = settings::GlobalSettings::at_data_root().main_window();
    const QSize stored(state.width, state.height);
    const QSize room = window != nullptr && window->screen() != nullptr
        ? window->screen()->availableSize()
        : QSize();
    const bool fits = stored.expandedTo(minimum) == stored && stored.boundedTo(room) == stored;
    return fits ? stored : standard;
}

bool MainWindowMemory::maximized() const {
    return settings::GlobalSettings::at_data_root().main_window().maximized;
}

void MainWindowMemory::store(const QSize& normal, bool maximized) const {
    auto settings = settings::GlobalSettings::at_data_root();
    const settings::MainWindowState state{normal.width(), normal.height(), maximized};
    if (settings.main_window() != state) {
        settings.save_main_window(state);
    }
}

}  // namespace niratan::ui
