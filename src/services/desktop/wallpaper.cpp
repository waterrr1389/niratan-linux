// SPDX-License-Identifier: GPL-3.0-or-later

#include "wallpaper.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QUrl>
#include <QVariantMap>

#include <cstdint>
#include <optional>
#include <system_error>

namespace niratan::desktop {
namespace {

const auto kService = QStringLiteral("org.kde.plasmashell");
const auto kPath = QStringLiteral("/PlasmaShell");
const auto kInterface = QStringLiteral("org.kde.PlasmaShell");
constexpr uint kFirstScreen = 0;

std::filesystem::path smallest_file(const std::filesystem::path& directory) {
    std::filesystem::path smallest;
    std::optional<std::uintmax_t> smallest_size;
    std::error_code error;
    for (std::filesystem::directory_iterator entry(directory, error), end; !error && entry != end;
         entry.increment(error)) {
        std::error_code file_error;
        const auto size = entry->file_size(file_error);
        if (!file_error && entry->is_regular_file(file_error) &&
            (!smallest_size || size < *smallest_size)) {
            smallest = entry->path();
            smallest_size = size;
        }
    }
    return smallest;
}

}  // namespace

std::filesystem::path wallpaper_image(const QString& setting, bool dark) {
    const QUrl url(setting);
    const QString local = url.isLocalFile() ? url.toLocalFile() : setting;
    const std::filesystem::path path(local.toStdString());
    if (!path.is_absolute()) {
        return {};
    }
    std::error_code error;
    if (std::filesystem::is_regular_file(path, error)) {
        return path;
    }
    if (dark) {
        if (auto image = smallest_file(path / "contents" / "images_dark"); !image.empty()) {
            return image;
        }
    }
    return smallest_file(path / "contents" / "images");
}

QByteArray read_wallpaper(const std::filesystem::path& image) {
    QFile file(QString::fromStdString(image.string()));
    return !image.empty() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

Wallpaper::Wallpaper(QObject* parent) : QObject(parent) {
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface,
                                          QStringLiteral("wallpaperChanged"), this,
                                          SLOT(on_wallpaper_changed(uint)));
}

void Wallpaper::request() {
    auto call =
        QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("wallpaper"));
    call << kFirstScreen;
    // Reading a preference must not start a shell on another desktop.
    call.setAutoStartService(false);
    auto* watcher =
        new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (!reply.isError()) {
            emit answered(reply.value().value(QStringLiteral("Image")).toString());
        }
    });
}

void Wallpaper::on_wallpaper_changed(uint screen) {
    if (screen == kFirstScreen) {
        request();
    }
}

}  // namespace niratan::desktop
