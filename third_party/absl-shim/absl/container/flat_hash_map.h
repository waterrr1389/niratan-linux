// SPDX-License-Identifier: GPL-3.0-or-later
//
// material-color-utilities uses three Abseil names. These headers supply them
// from the standard library, because a distribution's Abseil changes its ABI
// with every release and would break the installed binary on an upgrade.

#pragma once

#include <unordered_map>

namespace absl {
template <typename Key, typename Value> using flat_hash_map = std::unordered_map<Key, Value>;
}  // namespace absl
