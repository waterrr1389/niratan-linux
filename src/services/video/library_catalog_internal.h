// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video_library.json codec shared by the store's load and save paths,
// private to services/video. Decoding fails as a whole, so a damaged document
// reads as the empty catalog.

#pragma once

#include <QJsonObject>

#include <optional>

#include "services/video/library_catalog.h"

namespace niratan::video::detail {

QJsonObject catalog_to_json(const LibraryCatalog& catalog);
std::optional<LibraryCatalog> catalog_from_json(const QJsonObject& object);

}  // namespace niratan::video::detail
