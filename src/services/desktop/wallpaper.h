// SPDX-License-Identifier: GPL-3.0-or-later
//
// The desktop wallpaper, as KDE Plasma's shell reports it over D-Bus.
//
// The shell announces a wallpaper the user sets, but not the next picture of a
// slideshow, which only shows in the answer to a later request.

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <filesystem>

namespace niratan::desktop {

// The image file a wallpaper setting names: a path or file URL of an image, or
// of a wallpaper package, whose smallest picture is used because every size
// shows the same one. dark prefers the package's dark pictures. Empty when
// there is no such file.
std::filesystem::path wallpaper_image(const QString& setting, bool dark);

// The file's bytes; empty when it cannot be read.
QByteArray read_wallpaper(const std::filesystem::path& image);

class Wallpaper : public QObject {
    Q_OBJECT

   public:
    explicit Wallpaper(QObject* parent = nullptr);

    // Asks for the first screen's wallpaper; answered follows, unless the
    // shell cannot be reached.
    void request();

   signals:
    // The image setting, empty for a wallpaper without a picture.
    void answered(const QString& setting);

   private slots:
    void on_wallpaper_changed(uint screen);
};

}  // namespace niratan::desktop
