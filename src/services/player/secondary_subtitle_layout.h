// SPDX-License-Identifier: GPL-3.0-or-later
//
// Size and vertical position of the secondary subtitle (a Linux extension
// drawn by mpv, notes/specs/player-secondary-appearance.md D2, D3). The
// settings are videoSecondarySubtitleFontSize and
// videoSecondarySubtitleVerticalPositionFraction (video_settings.h); the
// Japanese line they are matched to is drawn by QML at videoSubtitleFontSize
// logical pixels (Core/UserConfig.swift videoSubtitleFontSize).
//
// Size. mpv shares sub-font-size between the primary and the secondary track,
// and sub-font-size stays the primary's videoSubtitleFontSize so the primary's
// native rendering does not change; the secondary is sized only through
// secondary-sub-scale. With sub-scale-with-window=yes and
// sub-scale-by-window=no (mpv 0.42 sub/sd_ass.c configure_ass), mpv sets the
// libass font scale to k * (H / h) * (720 / H), where k is
// secondary-sub-scale, H the render target height in device pixels and h
// libass's scale height (get_libass_scale_height: the picture height with
// sub-use-margins=no). mp_ass_set_style gives the style FontSize
// sub-font-size * 288 / 720 at PlayResY 288, and libass (ass_render.c
// init_font_scale) multiplies it by h / 288 and the font scale. The window
// and picture heights cancel: the requested libass size is
// sub-font-size * k device pixels, at any window size and letterbox.
// libass requests that size as the font's real height (ass_font.c
// ass_face_set_size, FT_SIZE_REQUEST_TYPE_REAL_DIM, with ascender and
// descender taken from OS/2 usWinAscent and usWinDescent in
// set_font_metrics), so its em is size / font_height_per_em, where
// font_height_per_em is (usWinAscent + usWinDescent) / unitsPerEm of the
// face that draws the secondary line, read from its OS/2 table (bytes 74
// and 76, big-endian) and head unitsPerEm; when the Win sum is 0, libass
// set_font_metrics keeps FreeType's ascender - descender (hhea bytes 4 and
// 6), then sTypoAscender - sTypoDescender (OS/2 bytes 68 and 70), then the
// head bbox. libass sizes every fallback face by its own
// metrics while Qt sizes every face by its em, so the caller resolves one
// face with Qt: videoSubtitleFontFamily (empty: sans-serif) for the CJK
// character U+4E2D, as a translation is usually Chinese. The scale is set
// once per family, not per line; a line drawn by another face can differ
// by a few percent. Qt's font.pixelSize is the em, in logical pixels,
// drawn at device_pixel_ratio device pixels each. Equal ems at the same
// number give
//
//     k = secondary_size * device_pixel_ratio * font_height_per_em
//         / sub_font_size
//
// A device_pixel_ratio or font_height_per_em that is not a positive finite
// number counts as 1 (an unknown font is sized by its em); a sub_font_size
// that is not a positive finite number counts as mpv's lower bound 1.
//
// Position. secondary-sub-pos is 100 * fraction, the fraction clamped to
// 0...1 (0 the top of the picture, 1 its bottom), with sub-use-margins=no so
// the line stays inside the picture like the Japanese line. libass places the
// bottom of the text block at that share of the way from the picture's top to
// the subtitle's bottom margin and never above the top (ass_render.c, line
// position). A fraction that is not finite counts as the default 0.08.

#pragma once

namespace niratan::player {

double secondary_subtitle_scale(double secondary_size, double sub_font_size,
                                double device_pixel_ratio, double font_height_per_em);
double secondary_subtitle_position(double fraction);

}  // namespace niratan::player
