// SPDX-License-Identifier: GPL-3.0-or-later
//
// The interface colours derived from one seed colour.
//
// Every colour is a tone (CIE L*, 0 black to 100 white) of a palette that
// shares the seed's hue, so text and accents keep their contrast whatever the
// seed is. The tones follow Material Design 3's roles where one matches.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "models/color/color_hex.h"

namespace niratan::color {

// soft mutes the seed; vivid gives the accent the strongest chroma its tone
// allows and tints the surfaces more.
enum class PaletteStyle { soft, vivid };

struct InterfacePalette {
    Rgba window;
    Rgba sidebar;
    // The second column a section shows next to the sidebar.
    Rgba column;
    Rgba card;
    Rgba inspector;
    Rgba popup;
    Rgba control;
    // The search field and the button groups beside it.
    Rgba toolbar;
    // The raised segment of a segmented control, and the track beneath it.
    Rgba segment;
    Rgba track;
    Rgba text;
    Rgba text_secondary;
    Rgba line;
    Rgba accent;
    Rgba on_accent;

    bool operator==(const InterfacePalette&) const = default;
};

InterfacePalette interface_palette(const Rgba& seed, PaletteStyle style, bool dark);

// `color` at another tone, with its hue and its chroma, or with `vivid` the
// most chroma the tone can show. A grey stays grey.
Rgba with_tone(const Rgba& color, double tone, bool vivid);

// The colour that best represents an image, from its 0xAARRGGBB pixels.
// Pixels that are not opaque are ignored. nullopt for an image without a
// colour, such as a grayscale one. Meant for a thumbnail: the time grows
// with the pixel count.
std::optional<Rgba> representative_color(std::span<const std::uint32_t> pixels);

}  // namespace niratan::color
