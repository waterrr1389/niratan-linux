// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jimaku for Find Subtitles Online: Japanese subtitles, with an entry for every
// season of a work.

#pragma once

#include <memory>

#include "services/subtitles/subtitle_site.h"

namespace niratan::jimaku {

std::unique_ptr<subtitles::Site> make_site();

}  // namespace niratan::jimaku
