// SPDX-License-Identifier: GPL-3.0-or-later
//
// The extension is the last path component's suffix after its final dot,
// lowercased (ASCII only); png, jpg, jpeg, gif, webp, avif, heic and svg map to
// their image types and everything else is application/octet-stream. A name
// without a dot, a dot as the first character or a trailing dot has no
// extension.

#pragma once

#include <string_view>

namespace niratan::dictionary {

std::string_view dictionary_media_mime_type(std::string_view path);

}  // namespace niratan::dictionary
