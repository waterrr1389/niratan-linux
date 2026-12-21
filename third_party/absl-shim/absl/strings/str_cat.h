// SPDX-License-Identifier: GPL-3.0-or-later
//
// See flat_hash_map.h. Only StrCat(Hex(value)) is used.

#pragma once

#include <cstdint>
#include <format>
#include <string>

namespace absl {

struct Hex {
    explicit Hex(std::uint32_t number) : value(number) {}
    std::uint32_t value;
};

inline std::string StrCat(Hex hex) {
    return std::format("{:x}", hex.value);
}

}  // namespace absl
