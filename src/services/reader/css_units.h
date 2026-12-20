// SPDX-License-Identifier: GPL-3.0-or-later
//
// CSS numbers and lengths shared by the reader's layout, stylesheet and shell;
// private to services/reader.
//
// Paddings are converted to double before dividing, so halves keep their
// fraction. Numbers print in the shortest round-trip form (std::to_chars), so
// an integral size prints without a decimal part.

#pragma once

#include <array>
#include <charconv>
#include <string>

namespace niratan::reader::css_units {

inline constexpr int kSpreadColumnGap = 32;

inline std::string number(double value) {
    std::array<char, 32> buffer{};
    const std::to_chars_result result =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    return std::string(buffer.data(), result.ptr);
}

inline std::string px(double value) {
    return number(value) + "px";
}

inline std::string vw(double value) {
    return number(value) + "vw";
}

inline std::string vh(double value) {
    return number(value) + "vh";
}

}  // namespace niratan::reader::css_units
