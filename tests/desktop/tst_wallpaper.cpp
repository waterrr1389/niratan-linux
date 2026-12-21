// SPDX-License-Identifier: GPL-3.0-or-later
//
// Which file a Plasma wallpaper setting names.

#include "services/desktop/wallpaper.h"

#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <filesystem>
#include <fstream>
#include <string>

using niratan::desktop::read_wallpaper;
using niratan::desktop::wallpaper_image;

namespace {

void write_bytes(const std::filesystem::path& path, std::size_t size) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << std::string(size, 'x');
}

}  // namespace

class WallpaperTest : public QObject {
    Q_OBJECT

   private slots:
    void package_gives_its_smallest_picture_for_the_appearance() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path package = dir.filePath(QStringLiteral("夜 Air")).toStdString();
        write_bytes(package / "contents/images/5120x2880.jpg", 30);
        write_bytes(package / "contents/images/1920x1080.jpg", 10);
        const QString url =
            QUrl::fromLocalFile(QString::fromStdString(package.string())).toString() + u'/';

        const auto light = package / "contents/images/1920x1080.jpg";
        QCOMPARE(wallpaper_image(url, false), light);
        // Without dark pictures the light ones serve both.
        QCOMPARE(wallpaper_image(url, true), light);

        write_bytes(package / "contents/images_dark/1920x1080.jpg", 20);
        QCOMPARE(wallpaper_image(url, false), light);
        QCOMPARE(wallpaper_image(url, true), package / "contents/images_dark/1920x1080.jpg");
    }

    void image_file_is_used_as_is_by_path_or_url() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = dir.filePath(QStringLiteral("50% a#b.png"));
        write_bytes(file.toStdString(), 5);
        QCOMPARE(wallpaper_image(file, true), std::filesystem::path(file.toStdString()));
        QCOMPARE(wallpaper_image(QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded), false),
                 std::filesystem::path(file.toStdString()));
        QCOMPARE(read_wallpaper(file.toStdString()).size(), 5);
    }

    void missing_or_relative_settings_give_nothing() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (const QString& setting :
             {QString(), QStringLiteral("null"), QStringLiteral("https://example.com/a.png"),
              dir.filePath(QStringLiteral("gone.png")), dir.path()}) {
            QVERIFY(wallpaper_image(setting, false).empty());
        }
        QVERIFY(read_wallpaper({}).isEmpty());
    }
};

QTEST_APPLESS_MAIN(WallpaperTest)
#include "tst_wallpaper.moc"
