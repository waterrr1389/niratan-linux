// SPDX-License-Identifier: GPL-3.0-or-later
//
// Core/UserConfig.swift (video preferences, init, resetVideoSubtitleAppearance),
// VideoSubtitlePositionPolicy.swift (legacy placement), VideoSubtitleEdgeStyle.swift
// (edge migration/recipe), and ColorHexCodec.swift (RGB/RGBA order).
// Linux keeps video preferences in settings.json. The Study width follows
// VideoPlayerScreen.studySidebarWidth and VideoMiningHistorySidebar's bounds:
// 340 by default, clamped to 320–560 and stored as an integer. Unknown keys
// are preserved; invalid documents are not replaced. The Linux-only
// videoSecondarySubtitleVisible (translation subtitles shown) defaults to true.
// The Linux-only videoWindowMaximized (the Video window was maximized when it
// last closed, so the next open restores that state) defaults to false.
// The Linux-only secondary (translation) subtitle appearance is clamped like
// its primary counterparts: videoSecondarySubtitleFontSize (default 36,
// 12...72, like videoSubtitleFontSize) and
// videoSecondarySubtitleVerticalPositionFraction (default 0.08, 0...1; 0 the
// top of the picture). They are global, not per video, and
// subtitle_appearance_defaults (Restore Defaults,
// UserConfig.resetVideoSubtitleAppearance) includes both.

#pragma once

#include <QJsonObject>
#include <QString>

#include <filesystem>

namespace niratan::player {

QJsonObject video_settings(const QJsonObject& stored = {});
QJsonObject load_video_settings(const std::filesystem::path& directory);
bool store_video_settings(const std::filesystem::path& directory, const QJsonObject& changes);
// The video library's two @AppStorage values (VideoLibraryView.swift
// videoLibraryLayoutMode and videoLibraryPosterWidth) in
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
