// SPDX-License-Identifier: GPL-3.0-or-later
//
// The colour the interface is tinted with (the Interface Color rows of the
// Appearance settings): one process-wide source, like InterfaceAnimationSpeed.
// The preferences live in the global settings document, so they are not synced
// and not per profile.
//
// The wallpaper is only asked for while it is the source and after follow().
// Its last colour is stored, so the next start shows it from the first frame;
// a new one is found off the main thread and replaces it. The wallpaper is asked
// for again whenever the application becomes active, which catches up with a
// slideshow.

#pragma once

#include <QObject>

#include <memory>
#include <optional>

#include "models/color/color_hex.h"
#include "services/settings/global_settings.h"

namespace niratan::desktop {
class Wallpaper;
}

namespace niratan::viewmodels {

class InterfaceColors : public QObject {
    Q_OBJECT

   public:
    static InterfaceColors& shared();

    settings::InterfaceColorPreferences preferences() const;
    settings::StoreError save(const settings::InterfaceColorPreferences& preferences);

    // The colour to tint with; nullopt while the source is off, or is a
    // wallpaper without a colour.
    std::optional<color::Rgba> seed() const;

    // Starts following the wallpaper. desktop_dark selects among the pictures
    // of a wallpaper that has light and dark ones.
    void follow(bool desktop_dark);

   signals:
    // The seed or the style may have changed.
    void changed();

   private:
    InterfaceColors();
    ~InterfaceColors() override;

    void refresh_wallpaper();
    void read_wallpaper(const QString& setting);

    std::unique_ptr<desktop::Wallpaper> wallpaper_;
    // Unset until follow().
    std::optional<bool> desktop_dark_;
    // The setting last read, for desktop_dark_; unset when nothing was.
    std::optional<QString> read_setting_;
    quint64 read_generation_ = 0;
};

}  // namespace niratan::viewmodels
