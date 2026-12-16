// SPDX-License-Identifier: GPL-3.0-or-later
//
// Core/UserConfig.swift (video defaults and reset), VideoSubtitlePositionPolicy,
// VideoSubtitleEdgePreferenceResolver, VideoSubtitleEdgeRecipe and ColorHexCodec.
// VideoPlayerScreen.studySidebarWidth and VideoMiningHistorySidebar's bounds.
// The secondary subtitle's size and position (Linux,
// notes/specs/player-secondary-appearance.md) follow the primary keys and the
// mpv 0.42 and libass 0.17.5 sources named in secondary_subtitle_layout.h.

#include "services/player/secondary_subtitle_layout.h"
#include "services/player/video_settings.h"
#include "services/storage/json_file.h"

#include <QTemporaryDir>
#include <QTest>

#include <limits>

using namespace niratan::player;

class VideoSettingsTest : public QObject {
    Q_OBJECT
   private slots:
    void defaultsAndBounds() {
        const auto defaults = video_settings();
        QCOMPARE(defaults.value("videoSeekInterval").toDouble(), 5);
        QCOMPARE(defaults.value("videoSubtitleGapFastForwardSpeed").toDouble(), 2.7);
        QCOMPARE(defaults.value("videoSubtitleFontWeight").toInt(), 700);
        QCOMPARE(defaults.value("videoSubtitleLookupHighlightColor").toString(),
                 QStringLiteral("#B5C1CB3E"));
        QVERIFY(defaults.value("videoRememberPlaybackPosition").toBool());
        const auto limits = video_settings({{"videoSeekInterval", 100},
                                            {"videoSubtitleFontSize", 5},
                                            {"videoMiningHistoryLimit", -2},
                                            {"videoHue", -110},
                                            {"videoSubtitleMaskMode", "invalid"}});
        QCOMPARE(limits.value("videoSeekInterval").toDouble(), 60);
        QCOMPARE(limits.value("videoSubtitleFontSize").toDouble(), 12);
        QCOMPARE(limits.value("videoMiningHistoryLimit").toInt(), 0);
        QCOMPARE(limits.value("videoHue").toDouble(), -100);
        QCOMPARE(limits.value("videoSubtitleMaskMode").toString(), QStringLiteral("Blur"));
    }

    // B1: VideoShaderPreset raw values; absent, null or unknown reads off.
    void shaderPresetKey() {
        QCOMPARE(video_settings().value("videoShaderPreset").toString(), QStringLiteral("off"));
        QCOMPARE(video_settings({{"videoShaderPreset", QJsonValue(QJsonValue::Null)}})
                     .value("videoShaderPreset")
                     .toString(),
                 QStringLiteral("off"));
        QCOMPARE(video_settings({{"videoShaderPreset", "unknown"}})
                     .value("videoShaderPreset")
                     .toString(),
                 QStringLiteral("off"));
        QCOMPARE(video_settings({{"videoShaderPreset", 1}}).value("videoShaderPreset").toString(),
                 QStringLiteral("off"));
        QCOMPARE(video_settings({{"videoShaderPreset", "anime4KFast"}})
                     .value("videoShaderPreset")
                     .toString(),
                 QStringLiteral("anime4KFast"));
        QCOMPARE(video_settings({{"videoShaderPreset", "anime4KHighQuality"}})
                     .value("videoShaderPreset")
                     .toString(),
                 QStringLiteral("anime4KHighQuality"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(store_video_settings(path, {{"videoShaderPreset", "anime4KHighQuality"}}));
        QCOMPARE(load_video_settings(path).value("videoShaderPreset").toString(),
                 QStringLiteral("anime4KHighQuality"));
        QCOMPARE(niratan::storage::read_json_file(path / "settings.json")
                     .document.object()
                     .value("videoShaderPreset")
                     .toString(),
                 QStringLiteral("anime4KHighQuality"));
    }

    void legacyAndColor() {
        const auto old = video_settings({{"videoSubtitleVerticalPosition", 100},
                                         {"videoSubtitleShadowRadius", 7},
                                         {"videoSubtitleColor", "#aBcd"}});
        QCOMPARE(old.value("videoSubtitleVerticalPositionFraction").toDouble(), 0.45);
        QCOMPARE(old.value("videoSubtitleEdgeStyle").toString(), QStringLiteral("softShadow"));
        QCOMPARE(old.value("videoSubtitleEdgeStrength").toDouble(), 0.7);
        QCOMPARE(old.value("videoSubtitleLookupHighlightTextColor").toString(),
                 QStringLiteral("#AABBCCDD"));
        QCOMPARE(mpv_color(old.value("videoSubtitleColor").toString()),
                 QStringLiteral("#DDAABBCC"));
        QCOMPARE(video_settings({{"videoSubtitleVerticalPosition", -200}})
                     .value("videoSubtitleVerticalPositionFraction")
                     .toDouble(),
                 1);
        const auto modern = video_settings({{"videoSubtitleVerticalPosition", -200},
                                            {"videoSubtitleVerticalPositionFraction", 0.2},
                                            {"videoSubtitleEdgeStyle", "unknown"},
                                            {"videoSubtitleShadowRadius", 9}});
        QCOMPARE(modern.value("videoSubtitleVerticalPositionFraction").toDouble(), 0.2);
        QCOMPARE(modern.value("videoSubtitleEdgeStyle").toString(), QStringLiteral("highContrast"));
        QCOMPARE(modern.value("videoSubtitleEdgeStrength").toDouble(), 0.5);
        QCOMPARE(subtitle_edges(QStringLiteral("highContrast"), 0.5, 36).outline, 1.875);
        QCOMPARE(subtitle_edges(QStringLiteral("softShadow"), 1, 72).shadow, 8);
        QCOMPARE(subtitle_edges(QStringLiteral("off"), 1, 72).outline, 0);
    }

    // B6: videoAutoPlayNext is the durable boolean key. A missing or non-bool
    // stored value falls back to true, an explicit false survives a reload.
    void autoPlayNextKey() {
        QVERIFY(video_settings().value("videoAutoPlayNext").toBool());
        QVERIFY(
            !video_settings({{"videoAutoPlayNext", false}}).value("videoAutoPlayNext").toBool());
        QVERIFY(video_settings({{"videoAutoPlayNext", "no"}}).value("videoAutoPlayNext").toBool());
        QVERIFY(video_settings({{"videoAutoPlayNext", 0}}).value("videoAutoPlayNext").toBool());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(store_video_settings(path, {{"videoAutoPlayNext", false}}));
        QVERIFY(!load_video_settings(path).value("videoAutoPlayNext").toBool());
        QVERIFY(store_video_settings(path, {{"videoAutoPlayNext", true}}));
        QVERIFY(load_video_settings(path).value("videoAutoPlayNext").toBool());
    }

    // V4 B5: the subtitle gap fast-forward keys keep Swift's defaults and
    // bounds; storage does not round the configured speed.
    void subtitleGapFastForwardKeys() {
        const auto defaults = video_settings();
        QVERIFY(!defaults.value("videoSubtitleGapFastForwardEnabled").toBool());
        QCOMPARE(defaults.value("videoSubtitleGapFastForwardSpeed").toDouble(), 2.7);
        QVERIFY(video_settings({{"videoSubtitleGapFastForwardEnabled", true}})
                    .value("videoSubtitleGapFastForwardEnabled")
                    .toBool());
        QVERIFY(!video_settings({{"videoSubtitleGapFastForwardEnabled", "on"}})
                     .value("videoSubtitleGapFastForwardEnabled")
                     .toBool());
        QCOMPARE(video_settings({{"videoSubtitleGapFastForwardSpeed", 0.5}})
                     .value("videoSubtitleGapFastForwardSpeed")
                     .toDouble(),
                 1.1);
        QCOMPARE(video_settings({{"videoSubtitleGapFastForwardSpeed", 9.0}})
                     .value("videoSubtitleGapFastForwardSpeed")
                     .toDouble(),
                 5.0);
        QCOMPARE(video_settings({{"videoSubtitleGapFastForwardSpeed", 2.73}})
                     .value("videoSubtitleGapFastForwardSpeed")
                     .toDouble(),
                 2.73);
        QCOMPARE(video_settings({{"videoSubtitleGapFastForwardSpeed",
                                  std::numeric_limits<double>::infinity()}})
                     .value("videoSubtitleGapFastForwardSpeed")
                     .toDouble(),
                 2.7);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(store_video_settings(path,
                                     {{"videoSubtitleGapFastForwardEnabled", true},
                                      {"videoSubtitleGapFastForwardSpeed", 2.73}}));
        const auto stored = load_video_settings(path);
        QVERIFY(stored.value("videoSubtitleGapFastForwardEnabled").toBool());
        QCOMPARE(stored.value("videoSubtitleGapFastForwardSpeed").toDouble(), 2.73);
    }

    // B6 of notes/specs/player-secondary-subtitles.md (Decision D4): the
    // translation visibility is a Linux-only boolean, true by default, that
    // survives a reload; a missing or non-bool value reads true.
    void secondarySubtitleVisibleKey() {
        const auto key = QStringLiteral("videoSecondarySubtitleVisible");
        QVERIFY(video_settings().contains(key));
        QVERIFY(video_settings().value(key).toBool());
        QVERIFY(!video_settings({{key, false}}).value(key).toBool());
        QVERIFY(video_settings({{key, "off"}}).value(key).toBool());
        QVERIFY(video_settings({{key, 0}}).value(key).toBool());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(load_video_settings(path).value(key).toBool());
        QVERIFY(store_video_settings(path, {{key, false}}));
        QVERIFY(!load_video_settings(path).value(key).toBool());
        QCOMPARE(
            niratan::storage::read_json_file(path / "settings.json").document.object().value(key),
            QJsonValue(false));
        QVERIFY(store_video_settings(path, {{key, true}}));
        QVERIFY(load_video_settings(path).value(key).toBool());
        QVERIFY(!store_video_settings(path, {{key, "hidden"}}));
    }

    // Owner decision D4: whether the Video window was maximized when it last
    // closed is a Linux-only boolean, false by default, that survives a
    // reload next to the keys it does not own; a non-bool value reads false.
    void videoWindowMaximizedKey() {
        const auto key = QStringLiteral("videoWindowMaximized");
        QVERIFY(video_settings().contains(key));
        QVERIFY(!video_settings().value(key).toBool());
        QVERIFY(video_settings({{key, true}}).value(key).toBool());
        QVERIFY(!video_settings({{key, "yes"}}).value(key).toBool());
        QVERIFY(!video_settings({{key, 1}}).value(key).toBool());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(niratan::storage::write_json_file(
            path / "settings.json", QJsonDocument(QJsonObject{{"unknownKey", "kept"}})));
        QVERIFY(!load_video_settings(path).value(key).toBool());
        QVERIFY(store_video_settings(path, {{key, true}}));
        QVERIFY(load_video_settings(path).value(key).toBool());
        const auto stored =
            niratan::storage::read_json_file(path / "settings.json").document.object();
        QCOMPARE(stored.value(key), QJsonValue(true));
        QCOMPARE(stored.value("unknownKey"), QJsonValue("kept"));
        QVERIFY(store_video_settings(path, {{key, false}}));
        QVERIFY(!load_video_settings(path).value(key).toBool());
        QVERIFY(!store_video_settings(path, {{key, "maximized"}}));
    }

    // notes/specs/player-secondary-appearance.md B1 (D1): the secondary
    // subtitle's size and position keys are clamped like
    // videoSubtitleFontSize and videoSubtitleVerticalPositionFraction
    // (UserConfig), with their own defaults; unknown keys survive a store.
    void secondaryAppearanceKeys() {
        const auto size = QStringLiteral("videoSecondarySubtitleFontSize");
        const auto position = QStringLiteral("videoSecondarySubtitleVerticalPositionFraction");
        const auto defaults = video_settings();
        QVERIFY(defaults.contains(size));
        QVERIFY(defaults.contains(position));
        QCOMPARE(defaults.value(size).toDouble(), 36);
        QCOMPARE(defaults.value(position).toDouble(), 0.08);
        QCOMPARE(video_settings({{size, 5}}).value(size).toDouble(), 12);
        QCOMPARE(video_settings({{size, 100}}).value(size).toDouble(), 72);
        QCOMPARE(video_settings({{size, 41.5}}).value(size).toDouble(), 41.5);
        QCOMPARE(video_settings({{size, "large"}}).value(size).toDouble(), 36);
        QCOMPARE(video_settings({{size, std::numeric_limits<double>::infinity()}})
                     .value(size)
                     .toDouble(),
                 36);
        QCOMPARE(video_settings({{position, -0.5}}).value(position).toDouble(), 0);
        QCOMPARE(video_settings({{position, 1.5}}).value(position).toDouble(), 1);
        QCOMPARE(video_settings({{position, 0.3}}).value(position).toDouble(), 0.3);
        QCOMPARE(video_settings({{position, std::numeric_limits<double>::quiet_NaN()}})
                     .value(position)
                     .toDouble(),
                 0.08);
        // The primary keys and their legacy migration stay independent.
        const auto primary =
            video_settings({{"videoSubtitleFontSize", 50}, {"videoSubtitleVerticalPosition", 100}});
        QCOMPARE(primary.value(size).toDouble(), 36);
        QCOMPARE(primary.value(position).toDouble(), 0.08);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(niratan::storage::write_json_file(
            path / "settings.json", QJsonDocument(QJsonObject{{"unknownKey", "kept"}})));
        QVERIFY(store_video_settings(path, {{size, 90}, {position, 0.25}}));
        const auto loaded = load_video_settings(path);
        QCOMPARE(loaded.value(size).toDouble(), 72);
        QCOMPARE(loaded.value(position).toDouble(), 0.25);
        const auto stored =
            niratan::storage::read_json_file(path / "settings.json").document.object();
        QCOMPARE(stored.value(size).toDouble(), 72);
        QCOMPARE(stored.value(position).toDouble(), 0.25);
        QCOMPARE(stored.value("unknownKey"), QJsonValue("kept"));
        QVERIFY(!store_video_settings(path, {{size, "large"}}));
        QCOMPARE(load_video_settings(path).value(size).toDouble(), 72);
    }

    // B2 (D4): Restore Defaults (UserConfig.resetVideoSubtitleAppearance plus
    // the Linux keys) also resets the secondary size and position.
    void restoreDefaultsResetsSecondary() {
        const auto size = QStringLiteral("videoSecondarySubtitleFontSize");
        const auto position = QStringLiteral("videoSecondarySubtitleVerticalPositionFraction");
        const auto reset = subtitle_appearance_defaults();
        QCOMPARE(reset.value(size), QJsonValue(36.0));
        QCOMPARE(reset.value(position), QJsonValue(0.08));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(store_video_settings(path,
                                     {{size, 60}, {position, 0.5}, {"videoSubtitleFontSize", 50}}));
        QCOMPARE(load_video_settings(path).value(size).toDouble(), 60);
        QVERIFY(store_video_settings(path, reset));
        const auto loaded = load_video_settings(path);
        QCOMPARE(loaded.value(size).toDouble(), 36);
        QCOMPARE(loaded.value(position).toDouble(), 0.08);
        QCOMPARE(loaded.value("videoSubtitleFontSize").toDouble(), 36);
    }

    // B3 (D2): secondary-sub-scale makes the secondary line's em equal to the
    // Japanese line's (font.pixelSize logical pixels, drawn at the device
    // pixel ratio) at the same number, for several render target heights,
    // letterboxes, device pixel ratios and fonts. The em libass draws is
    // modelled from mpv 0.42 sub/sd_ass.c configure_ass with
    // sub-scale-with-window=yes, sub-scale-by-window=no and
    // sub-use-margins=no, sub/ass_mp.c mp_ass_set_style (PlayResY 288) and
    // libass 0.17.5 init_font_scale and ass_face_set_size (real-height size
    // request over the OS/2 Win ascent and descent).
    void secondaryScaleMatchesJapaneseLine() {
        const auto libass_em = [](double scale, double sub_font_size, double target_height,
                                  double letterbox, double height_per_em) {
            const double picture = target_height - 2 * letterbox;
            double font_scale = scale * (target_height / picture);
            font_scale /= target_height / 720.0;
            const double style_size = sub_font_size * 288.0 / 720.0;
            return style_size * (picture / 288.0) * font_scale / height_per_em;
        };
        struct Sizes {
            double secondary;
            double primary;
        };
        // 1.448: Noto Sans CJK ((1160 + 288) / 1000); 1.1640625: DejaVu Sans
        // ((1901 + 483) / 2048).
        for (const double height_per_em : {1.448, 1.1640625, 1.0}) {
            for (const double ratio : {2.0, 1.25, 1.0}) {
                for (const double window_height : {1080.0, 480.0, 720.0, 1600.0}) {
                    for (const double letterbox_share : {0.12, 0.0}) {
                        for (const auto& sizes :
                             {Sizes{24, 48}, Sizes{72, 12}, Sizes{36, 36}, Sizes{40, 30}}) {
                            const double target = window_height * ratio;
                            const double scale = secondary_subtitle_scale(
                                sizes.secondary, sizes.primary, ratio, height_per_em);
                            QCOMPARE(libass_em(scale, sizes.primary, target,
                                               letterbox_share * target, height_per_em),
                                     sizes.secondary * ratio);
                        }
                    }
                }
            }
        }
        QCOMPARE(secondary_subtitle_scale(36, 36, 1, 1), 1.0);
        QCOMPARE(secondary_subtitle_scale(72, 36, 1, 1), 2.0);
        QCOMPARE(secondary_subtitle_scale(36, 72, 2, 1), 1.0);
        QCOMPARE(secondary_subtitle_scale(36, 36, 1.5, 1.448), 1.5 * 1.448);
        // A ratio or font height that is not a positive finite number counts
        // as 1; sub-font-size counts as at least mpv's lower bound 1.
        const double nan = std::numeric_limits<double>::quiet_NaN();
        QCOMPARE(secondary_subtitle_scale(48, 24, 0, 1), 2.0);
        QCOMPARE(secondary_subtitle_scale(48, 24, nan, 1), 2.0);
        QCOMPARE(secondary_subtitle_scale(48, 24, 2, -1), 4.0);
        QCOMPARE(secondary_subtitle_scale(48, 24, 2, nan), 4.0);
        QCOMPARE(secondary_subtitle_scale(36, 0, 1, 1), 36.0);
    }

    // B4 (D3): secondary-sub-pos is 100 times the fraction, clamped to the
    // picture; a fraction that is not finite reads as the default 0.08.
    void secondaryPosition() {
        QCOMPARE(secondary_subtitle_position(0.08), 8.0);
        QCOMPARE(secondary_subtitle_position(0.5), 50.0);
        QCOMPARE(secondary_subtitle_position(1), 100.0);
        QCOMPARE(secondary_subtitle_position(1.4), 100.0);
        QCOMPARE(secondary_subtitle_position(std::numeric_limits<double>::quiet_NaN()), 8.0);
        QCOMPARE(secondary_subtitle_position(0), 0.0);
        QCOMPARE(secondary_subtitle_position(-0.3), 0.0);
    }

    void studySidebarWidth() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QCOMPARE(load_video_settings(path).value("studySidebarWidth").toInt(), 340);
        QCOMPARE(video_settings({{"studySidebarWidth", 200}}).value("studySidebarWidth").toInt(),
                 320);
        QCOMPARE(video_settings({{"studySidebarWidth", 700}}).value("studySidebarWidth").toInt(),
                 560);
        QVERIFY(store_video_settings(path, {{"studySidebarWidth", 480}}));
        QVERIFY(store_video_settings(path, subtitle_appearance_defaults()));
        QCOMPARE(load_video_settings(path).value("studySidebarWidth").toInt(), 480);
    }

    void videoLibraryKeys() {
        const auto defaults = video_settings();
        QCOMPARE(defaults.value("videoLibraryLayoutMode").toString(), QStringLiteral("posters"));
        QCOMPARE(defaults.value("videoLibraryPosterWidth").toDouble(), 160);
        QCOMPARE(
            video_settings({{"videoLibraryLayoutMode", "list"}, {"videoLibraryPosterWidth", 300}})
                .value("videoLibraryPosterWidth")
                .toDouble(),
            240);
        QCOMPARE(video_settings({{"videoLibraryLayoutMode", "grid"}})
                     .value("videoLibraryLayoutMode")
                     .toString(),
                 QStringLiteral("posters"));
        QCOMPARE(video_settings({{"videoLibraryPosterWidth", 20}})
                     .value("videoLibraryPosterWidth")
                     .toDouble(),
                 110);
        QCOMPARE(video_settings({{"videoLibraryPosterWidth", 999}})
                     .value("videoLibraryPosterWidth")
                     .toDouble(),
                 240);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(niratan::storage::write_json_file(path / "settings.json",
                                                  QJsonDocument(QJsonObject{{"other", 42}})));
        QVERIFY(store_video_settings(
            path, {{"videoLibraryLayoutMode", "list"}, {"videoLibraryPosterWidth", 300}}));
        const auto stored =
            niratan::storage::read_json_file(path / "settings.json").document.object();
        QCOMPARE(stored.value("videoLibraryLayoutMode").toString(), QStringLiteral("list"));
        QCOMPARE(stored.value("videoLibraryPosterWidth").toDouble(), 240);
        QCOMPARE(stored.value("other").toInt(), 42);
        QCOMPARE(load_video_settings(path).value("videoLibraryLayoutMode").toString(),
                 QStringLiteral("list"));
    }

    void saveAndReset() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(niratan::storage::write_json_file(path / "settings.json",
                                                  QJsonDocument(QJsonObject{{"other", 42}})));
        QVERIFY(
            store_video_settings(path, {{"videoSeekInterval", 90}, {"videoSubtitleFontSize", 50}}));
        QVERIFY(store_video_settings(path, subtitle_appearance_defaults()));
        const auto loaded = load_video_settings(path);
        QCOMPARE(loaded.value("videoSeekInterval").toDouble(), 60);
        QCOMPARE(loaded.value("videoSubtitleFontSize").toDouble(), 36);
        QCOMPARE(niratan::storage::read_json_file(path / "settings.json")
                     .document.object()
                     .value("other")
                     .toInt(),
                 42);
        QVERIFY(!store_video_settings(path, {{"unrecognized", 12}}));
        QVERIFY(!store_video_settings(path, {{"videoSeekInterval", "wrong type"}}));
        QCOMPARE(load_video_settings(path).value("videoSeekInterval").toDouble(), 60);
    }

    void refusesNonObjectStore() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdString());
        QVERIFY(niratan::storage::write_json_file(path / "settings.json",
                                                  QJsonDocument::fromJson("[]")));
        QVERIFY(!store_video_settings(path, {{"videoSeekInterval", 10}}));
        QVERIFY(niratan::storage::read_json_file(path / "settings.json").document.isArray());
    }
};

QTEST_APPLESS_MAIN(VideoSettingsTest)
#include "tst_video_settings.moc"
