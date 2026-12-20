// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Sasayaki preferences in the global settings document, following the
// sasayaki properties of Core/UserConfig.swift and the Sasayaki colours of
// NativeMac/NativeReaderView.swift (sasayakiTextColor,
// sasayakiBackgroundColor, effectiveReaderColorScheme).
//
// A colour is stored as the normalized hex string of models/color/color_hex.h.
// Text that does not decode has no normalized value, and the caller applies
// that key's default: #000000 for the text colour, #87CFFA66 for both
// backgrounds and #FFFFFF for the dark text colour.
//
// The reader receives the light or the dark pair for the resolved appearance,
// and both strings pass through unchanged. The values live in the global
// settings document, not in a reader profile.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace niratan::sasayaki {

struct SasayakiSettings {
    bool enable = false;
    bool auto_scroll = true;
    bool auto_pause = true;
    bool skip_controls = false;
    std::string text_color = "#000000";
    std::string background_color = "#87CFFA66";
    std::string dark_text_color = "#FFFFFF";
    std::string dark_background_color = "#87CFFA66";

    bool operator==(const SasayakiSettings&) const = default;
};

// The pair the reader highlights cues with for the resolved appearance.
struct SasayakiColors {
    std::string text;
    std::string background;

    bool operator==(const SasayakiColors&) const = default;
};

// ColorHexCodec.components + hexString: the normalized value, or nullopt when
// the text does not decode.
std::optional<std::string> sasayaki_color_hex(std::string_view value);

// The pair for the resolved appearance.
SasayakiColors sasayaki_colors(const SasayakiSettings& settings, bool dark);

}  // namespace niratan::sasayaki
