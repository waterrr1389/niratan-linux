// SPDX-License-Identifier: GPL-3.0-or-later
//
// The HoshiProfile builder shared by the profile index and profile ops tests.

#pragma once

#include "models/profiles/profile_index.h"

#include <string>
#include <utility>

namespace niratan::test {

inline niratan::profiles::HoshiProfile profile(std::string id, std::string name,
                                               std::string language, bool is_default = false) {
    return niratan::profiles::HoshiProfile{std::move(id), std::move(name), std::move(language),
                                           is_default};
}

}  // namespace niratan::test
