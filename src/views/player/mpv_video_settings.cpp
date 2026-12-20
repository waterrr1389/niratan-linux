// SPDX-License-Identifier: GPL-3.0-or-later
// MpvItem's stored video settings: reading, changing and resetting them in
// settings.json through services/player/video_settings, and applying them
// to the mpv handle.

#include "mpv_item.h"

#include "services/player/video_settings.h"
#include "services/storage/app_roots.h"

#include <QChar>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QString>
#include <QVariant>
#include <QVariantMap>

#include <cmath>
#include <utility>

QVariantMap MpvItem::videoSettings() const {
    return video_settings_.toVariantMap();
}

bool MpvItem::changeVideoSetting(const QString& key, const QVariant& value) {
    return save_video_settings({{key, QJsonValue::fromVariant(value)}});
}

bool MpvItem::resetSubtitleAppearance() {
    return save_video_settings(niratan::player::subtitle_appearance_defaults());
}

void MpvItem::reloadVideoSettings() {
    video_settings_ = niratan::player::load_video_settings(niratan::storage::data_root());
    apply_video_settings();
    emit videoSettingsChanged();
}

bool MpvItem::save_video_settings(const QJsonObject& changes) {
    const auto root = niratan::storage::data_root();
    if (!niratan::player::store_video_settings(root, changes)) {
        return false;
    }
    const bool remembered = video_settings_.value("videoRememberPlaybackPosition").toBool();
    video_settings_ = niratan::player::load_video_settings(root);
    apply_video_settings();
    if (!video_settings_.value("videoRememberPlaybackPosition").toBool()) {
        if (remembered) {
            pending_playback_ = {};
        }
        set_resume_position(0.0);
    }
    emit videoSettingsChanged();
    return true;
}

void MpvItem::apply_video_settings() {
    const auto& settings = video_settings_;
    set_property("hwdec",
                 settings.value("videoHardwareDecodingEnabled").toBool()
                     ? QStringLiteral("auto-safe")
                     : QStringLiteral("no"));
    set_property("deinterlace", settings.value("videoDeinterlacingEnabled").toBool());
    set_property("hdr-compute-peak",
                 settings.value("videoHDREnhancementEnabled").toBool() ? QStringLiteral("yes")
                                                                       : QStringLiteral("no"));
    set_property("tone-mapping", QStringLiteral("auto"));
    for (const auto& [option, key] : {std::pair{"brightness", "videoBrightness"},
                                      {"contrast", "videoContrast"},
                                      {"saturation", "videoSaturation"},
                                      {"gamma", "videoGamma"},
                                      {"hue", "videoHue"}}) {
        set_property(option, settings.value(QLatin1StringView(key)).toDouble());
    }
    const auto family = settings.value("videoSubtitleFontFamily").toString();
    set_property("sub-font", family.isEmpty() ? QStringLiteral("sans-serif") : family);
    const double size = settings.value("videoSubtitleFontSize").toDouble();
    set_property("sub-font-size", size);
    set_property("sub-pos",
                 100.0 * settings.value("videoSubtitleVerticalPositionFraction").toDouble());
    const int weight = settings.value("videoSubtitleFontWeight").toInt();
    set_property("sub-bold", weight >= 700);
    set_property("sub-font-weight", weight);
    set_property("sub-color",
                 niratan::player::mpv_color(settings.value("videoSubtitleColor").toString()));
    set_property("sub-ass-override",
                 settings.value("videoRespectASSStyle").toBool() ? QStringLiteral("no")
                                                                 : QStringLiteral("strip"));
    const double opacity = settings.value("videoSubtitleBackgroundDisabled").toBool()
        ? 0.0
        : settings.value("videoSubtitleBackgroundOpacity").toDouble();
    const auto alpha =
        QString::number(std::lround(opacity * 255), 16).rightJustified(2, QLatin1Char('0'));
    set_property("sub-back-color", u'#' + alpha + QStringLiteral("000000"));
    set_property("sub-border-style",
                 opacity > 0 ? QStringLiteral("background-box")
                             : QStringLiteral("outline-and-shadow"));
    const auto edges = niratan::player::subtitle_edges(
        settings.value("videoSubtitleEdgeStyle").toString(),
        settings.value("videoSubtitleEdgeStrength").toDouble(), size);
    set_property("sub-border-size", edges.outline);
    set_property("sub-shadow-offset", edges.shadow);
    apply_secondary_appearance();
    // VideoPlayerScreen's preference handlers apply the gap settings, then
    // reevaluate the current position.
    apply_gap_settings();
}
