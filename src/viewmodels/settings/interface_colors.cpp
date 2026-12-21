// SPDX-License-Identifier: GPL-3.0-or-later

#include "interface_colors.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QPromise>
#include <QThreadPool>

#include <cstdint>
#include <utility>
#include <vector>

#include "models/color/interface_palette.h"
#include "services/desktop/wallpaper.h"

namespace niratan::viewmodels {
namespace {

using settings::GlobalSettings;
using settings::InterfaceColorSource;
using settings::StoreError;

constexpr int kThumbnailSide = 128;

std::optional<color::Rgba> image_color(QByteArray bytes) {
    QBuffer buffer(&bytes);
    QImageReader reader(&buffer);
    if (const QSize size = reader.size(); size.isValid()) {
        reader.setScaledSize(
            size.scaled(kThumbnailSide, kThumbnailSide, Qt::KeepAspectRatio).expandedTo({1, 1}));
    }
    QImage image = reader.read();
    if (image.isNull()) {
        return std::nullopt;
    }
    // A format that does not know its size was read in full.
    if (image.width() > kThumbnailSide || image.height() > kThumbnailSide) {
        image = image.scaled(kThumbnailSide, kThumbnailSide, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    std::vector<std::uint32_t> pixels;
    pixels.reserve(static_cast<std::size_t>(image.width()) * image.height());
    for (int y = 0; y < image.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        pixels.insert(pixels.end(), line, line + image.width());
    }
    return color::representative_color(pixels);
}

}  // namespace

InterfaceColors::InterfaceColors() = default;
InterfaceColors::~InterfaceColors() = default;

InterfaceColors& InterfaceColors::shared() {
    static InterfaceColors instance;
    return instance;
}

settings::InterfaceColorPreferences InterfaceColors::preferences() const {
    return GlobalSettings::at_data_root().interface_colors();
}

StoreError InterfaceColors::save(const settings::InterfaceColorPreferences& preferences) {
    GlobalSettings global = GlobalSettings::at_data_root();
    const auto before = global.interface_colors();
    const StoreError error = global.save_interface_colors(preferences);
    if (error == StoreError::none && before != preferences) {
        emit changed();
        if (before.source != preferences.source) {
            refresh_wallpaper();
        }
    }
    return error;
}

std::optional<color::Rgba> InterfaceColors::seed() const {
    const auto stored = preferences();
    switch (stored.source) {
        case InterfaceColorSource::custom:
            return stored.custom_seed;
        case InterfaceColorSource::wallpaper:
            return GlobalSettings::at_data_root().interface_wallpaper_color();
        case InterfaceColorSource::off:
            break;
    }
    return std::nullopt;
}

void InterfaceColors::follow(bool desktop_dark) {
    if (desktop_dark_ != desktop_dark) {
        desktop_dark_ = desktop_dark;
        refresh_wallpaper();
    }
}

void InterfaceColors::refresh_wallpaper() {
    // Drops an image still being read for the previous state.
    ++read_generation_;
    read_setting_.reset();
    if (!desktop_dark_ || preferences().source != InterfaceColorSource::wallpaper) {
        wallpaper_.reset();
        return;
    }
    if (!wallpaper_) {
        wallpaper_ = std::make_unique<desktop::Wallpaper>();
        connect(wallpaper_.get(), &desktop::Wallpaper::answered, this,
                &InterfaceColors::read_wallpaper);
        // This object outlives the application and its bus connection.
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, wallpaper_.get(),
                [this] { wallpaper_.reset(); });
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, wallpaper_.get(),
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive) {
                        wallpaper_->request();
                    }
                });
    }
    wallpaper_->request();
}

void InterfaceColors::read_wallpaper(const QString& setting) {
    if (read_setting_ == setting) {
        return;
    }
    read_setting_ = setting;
    using Result = std::optional<color::Rgba>;
    const quint64 generation = ++read_generation_;
    auto* watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != read_generation_) {
            return;
        }
        GlobalSettings global = GlobalSettings::at_data_root();
        const Result found = watcher->result();
        if (found != global.interface_wallpaper_color() &&
            global.save_interface_wallpaper_color(found) == StoreError::none) {
            emit changed();
        }
    });
    QPromise<Result> promise;
    watcher->setFuture(promise.future());
    QThreadPool::globalInstance()->start(
        [work = std::move(promise), setting, dark = *desktop_dark_]() mutable {
            work.start();
            work.addResult(
                image_color(desktop::read_wallpaper(desktop::wallpaper_image(setting, dark))));
            work.finish();
        });
}

}  // namespace niratan::viewmodels
