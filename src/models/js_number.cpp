// SPDX-License-Identifier: GPL-3.0-or-later

#include "js_number.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <string>

namespace niratan::models {

QString js_to_fixed(double magnitude, int decimals) {
    // Every finite double has a finite decimal expansion; 1100 digits hold
    // the longest one, so the text below is exact rather than rounded.
    // DBL_MAX has 309 integer digits, so the buffer always fits.
    std::array<char, 1500> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), magnitude,
                                      std::chars_format::fixed, 1100);
    const std::string text(buffer.data(), result.ptr);
    const std::size_t count = static_cast<std::size_t>(decimals);
    const std::size_t point = text.find('.');
    const bool round_up = text[point + 1 + count] >= '5';
    std::string digits = text.substr(0, point) + text.substr(point + 1, count);
    if (round_up) {
        std::size_t index = digits.size();
        while (index > 0) {
            --index;
            if (digits[index] == '9') {
                digits[index] = '0';
            } else {
                ++digits[index];
                break;
            }
        }
        if (index == 0 && digits[0] == '0')
            digits.insert(digits.begin(), '1');
    }
    const std::size_t integer_length = digits.size() - count;
    return QString::fromStdString(digits.substr(0, integer_length) + "." +
                                  digits.substr(integer_length));
}

}  // namespace niratan::models
