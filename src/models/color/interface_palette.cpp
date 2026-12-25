// SPDX-License-Identifier: GPL-3.0-or-later

#include "interface_palette.h"

#include <algorithm>
#include <iterator>
#include <vector>

#include "cpp/cam/hct.h"
#include "cpp/palettes/tones.h"
#include "cpp/quantize/celebi.h"
#include "cpp/score/score.h"

namespace niratan::color {
namespace {

namespace mcu = material_color_utilities;

constexpr std::uint32_t kOpaque = 0xFF000000;
constexpr int kLineAlpha = 0x66;
constexpr std::uint16_t kQuantizedColors = 128;

struct Chroma {
    double primary;
    double neutral;
    double neutral_variant;
};

// Material Design 3's tonal spot and vibrant variants. 200 is beyond every
// displayable colour, so each tone gets the most chroma it can show.
constexpr Chroma kSoft{36, 6, 8};
constexpr Chroma kVivid{200, 10, 12};
// Below this a colour has no hue worth strengthening.
constexpr double kGreyChroma = 8;

std::uint32_t to_argb(const Rgba& color) {
    return kOpaque | static_cast<std::uint32_t>(color.red) << 16 |
        static_cast<std::uint32_t>(color.green) << 8 | static_cast<std::uint32_t>(color.blue);
}

Rgba from_argb(std::uint32_t argb) {
    return {static_cast<int>(argb >> 16 & 0xFF), static_cast<int>(argb >> 8 & 0xFF),
            static_cast<int>(argb & 0xFF), 255};
}

}  // namespace

InterfacePalette interface_palette(const Rgba& seed, PaletteStyle style, bool dark) {
    const double hue = mcu::Hct(to_argb(seed)).get_hue();
    const Chroma& chroma = style == PaletteStyle::vivid ? kVivid : kSoft;
    const mcu::TonalPalette primary(hue, chroma.primary);
    const mcu::TonalPalette neutral(hue, chroma.neutral);
    const mcu::TonalPalette variant(hue, chroma.neutral_variant);
    const auto pick = [dark](const mcu::TonalPalette& palette, double light_tone,
                             double dark_tone) {
        return from_argb(palette.get(dark ? dark_tone : light_tone));
    };

    InterfacePalette result;
    result.window = pick(neutral, 96, 6);
    result.sidebar = pick(neutral, 92, 12);
    result.column = pick(neutral, 94, 17);
    result.card = pick(neutral, 100, 12);
    result.inspector = pick(neutral, 96, 8);
    result.popup = pick(neutral, 94, 4);
    result.control = pick(neutral, 100, 22);
    result.toolbar = pick(neutral, 92, 17);
    result.segment = pick(variant, 100, 40);
    result.track = pick(variant, 88, 25);
    result.text = pick(neutral, 10, 90);
    result.text_secondary = pick(variant, 30, 80);
    result.line = pick(variant, 70, 50);
    result.line.alpha = kLineAlpha;
    result.accent = pick(primary, 40, 80);
    result.on_accent = pick(primary, 100, 20);
    return result;
}

Rgba with_tone(const Rgba& color, double tone, bool vivid) {
    const mcu::Hct source(to_argb(color));
    const bool grey = source.get_chroma() < kGreyChroma;
    const double chroma = vivid && !grey ? kVivid.primary : source.get_chroma();
    return from_argb(mcu::Hct(source.get_hue(), chroma, tone).ToInt());
}

std::optional<Rgba> representative_color(std::span<const std::uint32_t> pixels) {
    std::vector<mcu::Argb> opaque;
    opaque.reserve(pixels.size());
    std::ranges::copy_if(pixels, std::back_inserter(opaque),
                         [](std::uint32_t pixel) { return (pixel & kOpaque) == kOpaque; });
    if (opaque.empty()) {
        return std::nullopt;
    }
    // A fully transparent fallback marks an image with no usable colour.
    mcu::ScoreOptions options;
    options.desired = 1;
    options.fallback_color_argb = 0;
    const auto quantized = mcu::QuantizeCelebi(opaque, kQuantizedColors);
    const auto ranked = mcu::RankedSuggestions(quantized.color_to_count, options);
    if (ranked.empty() || (ranked.front() & kOpaque) == 0) {
        return std::nullopt;
    }
    return from_argb(ranked.front());
}

}  // namespace niratan::color
