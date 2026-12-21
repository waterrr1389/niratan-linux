// SPDX-License-Identifier: GPL-3.0-or-later
//
// The tinted interface stays readable for every seed, and an image without a
// colour gives none.

#include "models/color/interface_palette.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using niratan::color::interface_palette;
using niratan::color::InterfacePalette;
using niratan::color::PaletteStyle;
using niratan::color::representative_color;
using niratan::color::Rgba;

namespace {

double luminance(const Rgba& color) {
    const auto linear = [](int channel) {
        const double value = channel / 255.0;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.red) + 0.7152 * linear(color.green) + 0.0722 * linear(color.blue);
}

double contrast(const Rgba& first, const Rgba& second) {
    const auto [low, high] = std::minmax(luminance(first), luminance(second));
    return (high + 0.05) / (low + 0.05);
}

}  // namespace

class InterfacePaletteTest : public QObject {
    Q_OBJECT

   private slots:
    // WCAG AA asks 4.5:1 of text.
    void text_is_readable_for_every_seed() {
        for (int red = 0; red <= 255; red += 51) {
            for (int green = 0; green <= 255; green += 51) {
                for (int blue = 0; blue <= 255; blue += 51) {
                    for (const auto style : {PaletteStyle::soft, PaletteStyle::vivid}) {
                        for (const bool dark : {false, true}) {
                            const auto colors = interface_palette({red, green, blue}, style, dark);
                            const QByteArray seed = QStringLiteral("%1 %2 %3 %4 %5")
                                                        .arg(red)
                                                        .arg(green)
                                                        .arg(blue)
                                                        .arg(style == PaletteStyle::vivid)
                                                        .arg(dark)
                                                        .toUtf8();
                            for (const Rgba& surface :
                                 {colors.window, colors.sidebar, colors.column, colors.card,
                                  colors.inspector, colors.popup, colors.control, colors.toolbar}) {
                                QVERIFY2(contrast(colors.text, surface) >= 4.5, seed);
                                QVERIFY2(contrast(colors.text_secondary, surface) >= 4.5, seed);
                                QVERIFY2(contrast(colors.accent, surface) >= 4.5, seed);
                            }
                            QVERIFY2(contrast(colors.text, colors.segment) >= 4.5, seed);
                            QVERIFY2(contrast(colors.text_secondary, colors.track) >= 4.5, seed);
                            QVERIFY2(contrast(colors.on_accent, colors.accent) >= 4.5, seed);
                            QVERIFY2(contrast(colors.on_selection, colors.selection) >= 4.5, seed);
                            QVERIFY2(contrast(colors.text, colors.tinted_selection) >= 4.5, seed);
                            // The chosen segment is raised above its track.
                            QVERIFY2(luminance(colors.segment) > luminance(colors.track), seed);
                        }
                    }
                }
            }
        }
    }

    void image_color_ignores_white_and_transparent_pixels() {
        std::vector<std::uint32_t> pixels(700, 0xFFFFFFFF);
        pixels.insert(pixels.end(), 300, 0xFFD6884F);
        pixels.insert(pixels.end(), 2000, 0x000000FF);
        const auto color = representative_color(pixels);
        QVERIFY(color.has_value());
        QVERIFY(std::abs(color->red - 0xD6) <= 2);
        QVERIFY(std::abs(color->green - 0x88) <= 2);
        QVERIFY(std::abs(color->blue - 0x4F) <= 2);
    }

    void colorless_image_gives_no_color() {
        QVERIFY(!representative_color({}).has_value());
        std::vector<std::uint32_t> gray;
        for (std::uint32_t level = 0; level < 256; ++level) {
            gray.push_back(0xFF000000 | level << 16 | level << 8 | level);
        }
        QVERIFY(!representative_color(gray).has_value());
        QVERIFY(!representative_color(std::vector<std::uint32_t>(10, 0x00FF0000)).has_value());
    }
};

QTEST_APPLESS_MAIN(InterfacePaletteTest)
#include "tst_interface_palette.moc"
