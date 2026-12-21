// SPDX-License-Identifier: GPL-3.0-or-later
//
// See flat_hash_map.h.

#pragma once

#include <unordered_set>

namespace absl {
template <typename Key> using flat_hash_set = std::unordered_set<Key>;
}  // namespace absl
