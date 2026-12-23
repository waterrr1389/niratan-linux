// SPDX-License-Identifier: GPL-3.0-or-later
//
// SubDL for Find Subtitles Online: English subtitles, with one entry for all
// seasons of a series.
//
// A video's work is looked for by its file name and by its title. It is only
// taken without a click when both searches agree and no other work SubDL lists
// has the same name.

#pragma once

#include <memory>

#include "services/subtitles/subtitle_site.h"

namespace niratan::subdl {

std::unique_ptr<subtitles::Site> make_site();

}  // namespace niratan::subdl
