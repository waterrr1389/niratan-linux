// SPDX-License-Identifier: GPL-3.0-or-later
//
// Video preferences, kept in settings.json. The Study width is 340 by default,
// clamped to 320–560 and stored as an integer. Unknown keys are preserved;
// invalid documents are not replaced.
//
// Legacy videoSubtitleShadowRadius supplies softShadow strength (radius / 10,
// clamped to [0, 1]) when the edge style is missing. The old
// videoSubtitleVerticalPosition offset is converted to a fraction when needed.
// Stored colors use #RRGGBB or #RRGGBBAA; mpv expects alpha first.
//
// Linux-only keys: videoSecondarySubtitleVisible (translation subtitles
// shown, default true); videoWindowMaximized (the Video window was maximized
// when it last closed, so the next open restores it; default false); and the
// translation subtitle appearance, clamped like its primary counterparts:
// videoSecondarySubtitleFontSize (default 36, 12...72) and
// videoSecondarySubtitleVerticalPositionFraction (default 0.08, 0...1; 0 the
// top of the picture). Both appearance values are global, not per video, and
// subtitle_appearance_defaults (Restore Defaults) includes them.

#pragma once

#include <QJsonObject>
#include <QString>

#include <filesystem>

namespace niratan::player {

QJsonObject video_settings(const QJsonObject& stored = {});
QJsonObject load_video_settings(const std::filesystem::path& directory);
bool store_video_settings(const std::filesystem::path& directory, const QJsonObject& changes);
// The video library's layout mode and poster width in
// <data root>/settings.json. The view model reads and writes them through
// these so it never names a path.
QJsonObject load_video_library_settings();
bool store_video_library_settings(const QJsonObject& changes);
QJsonObject subtitle_appearance_defaults();
QString mpv_color(const QString& rgba);

struct SubtitleEdges {
    double outline = 0;
    double shadow = 0;
};

SubtitleEdges subtitle_edges(const QString& style, double strength, double size);

}  // namespace niratan::player
